// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: typed column batches and the shared batch evaluator (columnar lane C2c, CG-1)
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported
//
// See include/cli/expr/typed_batch.hpp for the contract. batch_verdicts lives
// in bound_predicate.cpp, beside zone_verdict, because it walks the same
// private node list.
#include "cli/expr/typed_batch.hpp"
#include "cli/expr/text_round.hpp"

#include "cli/expr/ast.hpp"
#include "cli/expr/bound_predicate.hpp"
#include "xbase.hpp"
#include "xbase_field_getters.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <typeinfo>
#include <vector>

namespace dottalk::expr {

double batch_number(const BatchColumn& c, std::uint32_t row) {
    const unsigned char* p = c.values + static_cast<std::size_t>(row) * c.width;
    double v = 0.0;
    if (c.kind == 'D') {
        for (int d = 0; d < 8; ++d) v = v * 10.0 + static_cast<double>(p[d] - '0');
    } else {
        std::memcpy(&v, p, 8);
    }
    return v;
}

bool select_batch(const BoundPredicate* bp, const TypedBatch& batch,
                  std::vector<std::uint32_t>& selection, std::uint32_t* deferred) {
    selection.clear();
    std::vector<std::uint8_t> verdict;
    if (bp) batch_verdicts(*bp, batch, verdict);
    for (std::uint32_t r = 0; r < batch.rows; ++r) {
        if (batch.deleted && batch.deleted[r]) continue;
        if (bp) {
            if (verdict[r] == 2) {
                if (deferred) *deferred = r;
                return false;
            }
            if (verdict[r] == 0) continue;
        }
        selection.push_back(r);
    }
    return true;
}

namespace {

std::string upper_copy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

// The same shapes as SQLSEL's PreparedNumeric (sqlsel_statement.cpp, speed
// round 5 step 4): a literal, a field, or + - * / of two of those.
struct BatchNumeric::Impl {
    struct Node {
        int kind = 0; double literal = 0.0; int field1 = 0; int lhs = -1, rhs = -1; ArithOp op{};
        ExactDecimal digits;   // DQ-0235: the literal, exactly
        int scale = 0;         // decimals of the node's exact value
    };
    std::vector<Node> nodes;          // kind: 0 literal, 1 field, 2 arith
    std::vector<int> fields;
    int root = -1;
    bool exact = true;                // no F field, no division, every literal plain
    std::string why;

    int add(const Expr* e, const xbase::DbArea& area, const std::vector<std::string>& qualifiers) {
        if (!e) return -1;
        if (typeid(*e) == typeid(LitNumber)) {
            Node n; n.kind = 0; n.literal = static_cast<const LitNumber*>(e)->v;
            const std::string& text = static_cast<const LitNumber*>(e)->text;
            if (!parse_exact_decimal(text, n.digits)) {
                // Past 38 digits the rows refuse the statement themselves.
                if (is_plain_number_text(text)) { why = "a number of more than 38 digits"; return -1; }
                exact = false;
            }
            n.scale = n.digits.scale;
            nodes.push_back(n);
            return static_cast<int>(nodes.size() - 1);
        }
        if (typeid(*e) == typeid(FieldRef)) {
            std::string name = static_cast<const FieldRef*>(e)->name;
            if (const std::size_t dot = name.find('.'); dot != std::string::npos) {
                const std::string q = upper_copy(name.substr(0, dot));
                if (std::find(qualifiers.begin(), qualifiers.end(), q) == qualifiers.end()) {
                    why = "a qualifier the table does not answer to (" + name + ")";
                    return -1;
                }
                name = name.substr(dot + 1);
            }
            for (const char c : name) {
                if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_')) { why = "not a plain field (" + name + ")"; return -1; }
            }
            const std::string up = upper_copy(name);
            if (up.empty() || up == "RECNO" || up == "DELETED" || up == "RECCOUNT") { why = "not a plain field (" + name + ")"; return -1; }
            const int idx0 = xfg::resolve_field_index_std(area, name);
            if (idx0 < 0) { why = "unknown field " + name; return -1; }
            const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(
                area.fields()[static_cast<std::size_t>(idx0)].type)));
            if (t != 'N' && t != 'F') { why = "field " + name + " is not N or F"; return -1; }
            Node n; n.kind = 1; n.field1 = idx0 + 1;
            if (t != 'N') exact = false;
            n.scale = static_cast<int>(area.fields()[static_cast<std::size_t>(idx0)].decimals);
            nodes.push_back(n);
            if (std::find(fields.begin(), fields.end(), n.field1) == fields.end()) fields.push_back(n.field1);
            return static_cast<int>(nodes.size() - 1);
        }
        if (typeid(*e) == typeid(Arith)) {
            const auto* a = static_cast<const Arith*>(e);
            const int l = add(a->lhs.get(), area, qualifiers);
            if (l < 0) return -1;
            const int r = add(a->rhs.get(), area, qualifiers);
            if (r < 0) return -1;
            Node n; n.kind = 2; n.lhs = l; n.rhs = r; n.op = a->op;
            const int ls = nodes[static_cast<std::size_t>(l)].scale, rs = nodes[static_cast<std::size_t>(r)].scale;
            if (a->op == ArithOp::Div) exact = false;
            n.scale = a->op == ArithOp::Mul ? ls + rs : std::max(ls, rs);
            nodes.push_back(n);
            return static_cast<int>(nodes.size() - 1);
        }
        why = "not + - * / over N or F fields and numbers";
        return -1;
    }

    // One row in decimal digits, for a batch whose values may pass 64 bits.
    // `leaf` holds each field node's whole numbers, one per selected row.
    ExactDecimal row_exact(int i, std::size_t k, const std::vector<std::vector<std::int64_t>>& leaf) const {
        const Node& n = nodes[static_cast<std::size_t>(i)];
        if (n.kind == 0) return n.digits;
        if (n.kind == 1) {
            const std::int64_t v = leaf[static_cast<std::size_t>(i)][k];   // under 10^15
            ExactDecimal d;
            d.negative = v < 0;
            d.lo = static_cast<std::uint64_t>(v < 0 ? -v : v);
            d.scale = v ? n.scale : 0;
            return d;
        }
        const ExactDecimal l = row_exact(n.lhs, k, leaf), r = row_exact(n.rhs, k, leaf);
        return n.op == ArithOp::Add ? exact_add(l, r) : n.op == ArithOp::Sub ? exact_sub(l, r) : exact_mul(l, r);
    }

    static double apply(ArithOp op, double L, double R) {
        switch (op) {
            case ArithOp::Add: return L + R;
            case ArithOp::Sub: return L - R;
            case ArithOp::Mul: return L * R;
            case ArithOp::Div: return R == 0.0 ? 0.0 : L / R;
        }
        return 0.0;
    }
};

BatchNumeric::BatchNumeric() : impl_(std::make_unique<Impl>()) {}
BatchNumeric::~BatchNumeric() = default;
BatchNumeric::BatchNumeric(BatchNumeric&&) noexcept = default;
BatchNumeric& BatchNumeric::operator=(BatchNumeric&&) noexcept = default;

bool BatchNumeric::prepare(const Expr* e, const xbase::DbArea& area,
                           const std::vector<std::string>& qualifiers, std::string* why) {
    *impl_ = Impl{};
    // PreparedNumeric takes only an arithmetic node at the top.
    if (!e || typeid(*e) != typeid(Arith)) {
        if (why) *why = "not + - * / over N or F fields and numbers";
        return false;
    }
    std::vector<std::string> up;
    for (const auto& q : qualifiers) if (!q.empty()) up.push_back(upper_copy(q));
    impl_->root = impl_->add(e, area, up);
    if (impl_->root < 0) {
        if (why) *why = impl_->why;
        *impl_ = Impl{};
        return false;
    }
    return true;
}

bool BatchNumeric::exact() const { return impl_->root >= 0 && impl_->exact; }
int BatchNumeric::scale() const { return impl_->root < 0 ? 0 : impl_->nodes[static_cast<std::size_t>(impl_->root)].scale; }

const std::vector<int>& BatchNumeric::fields() const { return impl_->fields; }

bool BatchNumeric::compute(const TypedBatch& batch, const std::vector<std::uint32_t>& selection,
                           const BlankCheck& blank, bool round_as_text,
                           std::vector<double>& out, std::string* why) const {
    const Impl& m = *impl_;
    if (m.root < 0) { if (why) *why = "not prepared"; return false; }
    const std::size_t n = selection.size();
    // Column at a time: one array of values per node, over the selected rows.
    std::vector<std::vector<double>> v(m.nodes.size());
    for (std::size_t i = 0; i < m.nodes.size(); ++i) {
        const Impl::Node& node = m.nodes[i];
        std::vector<double>& dst = v[i];
        if (node.kind == 0) { dst.assign(n, node.literal); continue; }
        if (node.kind == 1) {
            const BatchColumn* c = batch.column(node.field1);
            if (!c || c->kind != 'N') { if (why) *why = "a field the batch does not hold"; return false; }
            dst.resize(n);
            for (std::size_t k = 0; k < n; ++k) {
                const std::uint32_t r = selection[k];
                const unsigned char st = c->status[r];
                if (st == 0) { dst[k] = batch_number(*c, r); continue; }
                const std::uint64_t recno = batch.first + r;
                if (st != 1 && blank && blank(recno, node.field1)) { dst[k] = 0.0; continue; }
                if (why) {
                    *why = std::string(st == 1 ? "a NULL" : "a value the copy does not hold as a number") +
                           " in an aggregate argument (record " + std::to_string(recno) + ")";
                }
                return false;
            }
            continue;
        }
        // Children come before their parent in `nodes` (add() pushes them first).
        const std::vector<double>& L = v[static_cast<std::size_t>(node.lhs)];
        const std::vector<double>& R = v[static_cast<std::size_t>(node.rhs)];
        dst.resize(n);
        // AIF-117: the rows say whether a 0 is a zero (refuse) or a blank (NULL).
        if (node.op == ArithOp::Div && !div0_gives_zero()) {
            const auto zero = std::find(R.begin(), R.end(), 0.0);
            if (zero != R.end()) {
                if (why) *why = "a division by 0 or a blank (record " +
                                std::to_string(batch.first + selection[static_cast<std::size_t>(zero - R.begin())]) + ")";
                return false;
            }
        }
        for (std::size_t k = 0; k < n; ++k) dst[k] = Impl::apply(node.op, L[k], R[k]);
    }
    const std::vector<double>& result = v[static_cast<std::size_t>(m.root)];
    out.reserve(out.size() + n);
    for (std::size_t k = 0; k < n; ++k) {
        // Ruling CG-c: the row path stores std::to_string(value) and the
        // aggregate reads it back with std::stod; the same round trip here.
        out.push_back(round_as_text ? round_like_to_string(result[k]) : result[k]);
    }
    return true;
}

bool BatchNumeric::compute_exact(const TypedBatch& batch, const std::vector<std::uint32_t>& selection,
                                 const BlankCheck& blank, std::vector<std::int64_t>& digits,
                                 std::vector<ExactDecimal>& wide, std::string* why) const {
    const Impl& m = *impl_;
    digits.clear();
    wide.clear();
    if (!exact()) { if (why) *why = "not an exact expression"; return false; }
    const std::size_t n = selection.size();
    std::vector<std::vector<std::int64_t>> v(m.nodes.size());
    // The fields first: a batch that is worked out row by row needs them all.
    for (std::size_t i = 0; i < m.nodes.size(); ++i) {
        const Impl::Node& node = m.nodes[i];
        if (node.kind != 1) continue;
        const BatchColumn* c = batch.column(node.field1);
        if (!c || c->kind != 'N') { if (why) *why = "a field the batch does not hold"; return false; }
        v[i].resize(n);
        const double power = scale_power(node.scale);
        for (std::size_t k = 0; k < n; ++k) {
            const std::uint32_t r = selection[k];
            const unsigned char st = c->status[r];
            if (st == 0 && whole_at_scale(batch_number(*c, r), power, v[i][k])) continue;
            const std::uint64_t recno = batch.first + r;
            if (st != 0 && st != 1 && blank && blank(recno, node.field1)) { v[i][k] = 0; continue; }
            if (why) {
                *why = std::string(st == 0 ? "a value of more than 15 digits, which the copy holds rounded,"
                                 : st == 1 ? "a NULL" : "a value the copy does not hold as a number") +
                       " in an aggregate argument (record " + std::to_string(recno) + ")";
            }
            return false;
        }
    }
    // Column at a time in 64-bit whole numbers, while the largest magnitude
    // of each node says every value fits; else the batch goes row by row.
    constexpr double kFits = 9.0e18;
    std::vector<double> most(m.nodes.size(), 0.0);
    bool fits = true;
    for (std::size_t i = 0; fits && i < m.nodes.size(); ++i) {
        const Impl::Node& node = m.nodes[i];
        std::vector<std::int64_t>& dst = v[i];
        if (node.kind == 1) {
            std::int64_t top = 0;
            for (const std::int64_t x : dst) top = std::max(top, x < 0 ? -x : x);
            most[i] = static_cast<double>(top);
            continue;
        }
        if (node.kind == 0) {
            most[i] = node.digits.hi ? 1e30 : static_cast<double>(node.digits.lo);
            fits = most[i] < kFits;
            if (fits) {
                const std::int64_t x = static_cast<std::int64_t>(node.digits.lo);
                dst.assign(n, node.digits.negative ? -x : x);
            }
            continue;
        }
        const std::size_t li = static_cast<std::size_t>(node.lhs), ri = static_cast<std::size_t>(node.rhs);
        const std::vector<std::int64_t>& L = v[li];
        const std::vector<std::int64_t>& R = v[ri];
        if (node.op == ArithOp::Mul) {
            most[i] = most[li] * most[ri];
            fits = most[i] < kFits;
            if (!fits) break;
            dst.resize(n);
            for (std::size_t k = 0; k < n; ++k) dst[k] = L[k] * R[k];
            continue;
        }
        const int lift_l = node.scale - m.nodes[li].scale, lift_r = node.scale - m.nodes[ri].scale;
        fits = lift_l <= 18 && lift_r <= 18;
        if (!fits) break;
        const std::int64_t pl = static_cast<std::int64_t>(exact_detail::kPow10[lift_l]);
        const std::int64_t pr = static_cast<std::int64_t>(exact_detail::kPow10[lift_r]);
        most[i] = most[li] * static_cast<double>(pl) + most[ri] * static_cast<double>(pr);
        fits = most[i] < kFits;
        if (!fits) break;
        dst.resize(n);
        if (node.op == ArithOp::Add) for (std::size_t k = 0; k < n; ++k) dst[k] = L[k] * pl + R[k] * pr;
        else for (std::size_t k = 0; k < n; ++k) dst[k] = L[k] * pl - R[k] * pr;
    }
    if (fits) {
        digits = std::move(v[static_cast<std::size_t>(m.root)]);
        return true;
    }
    wide.reserve(n);
    for (std::size_t k = 0; k < n; ++k) wide.push_back(m.row_exact(m.root, k, v));
    return true;
}

} // namespace dottalk::expr
