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
    struct Node { int kind = 0; double literal = 0.0; int field1 = 0; int lhs = -1, rhs = -1; ArithOp op{}; };
    std::vector<Node> nodes;          // kind: 0 literal, 1 field, 2 arith
    std::vector<int> fields;
    int root = -1;
    std::string why;

    int add(const Expr* e, const xbase::DbArea& area, const std::vector<std::string>& qualifiers) {
        if (!e) return -1;
        if (typeid(*e) == typeid(LitNumber)) {
            Node n; n.kind = 0; n.literal = static_cast<const LitNumber*>(e)->v;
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
            nodes.push_back(n);
            return static_cast<int>(nodes.size() - 1);
        }
        why = "not + - * / over N or F fields and numbers";
        return -1;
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

} // namespace dottalk::expr
