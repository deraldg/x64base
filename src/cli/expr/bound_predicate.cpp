// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: bound FOR/WHERE predicate fast path (columnar lane C0b)
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported
//
// See include/cli/expr/bound_predicate.hpp for the contract. Every decided
// answer here must equal what compare_exprs() / BoolBin::eval / Not::eval in
// eval.cpp return for the same row on the raw record view
// (glue::make_record_view_raw). When in doubt a leaf answers Defer, which runs
// that very evaluator for the row.

#include "cli/expr/bound_predicate.hpp"
#include "cli/expr/typed_batch.hpp"
#include "cli/expr/glue_xbase.hpp"   // conditions_carry_null (R5)

#include "cli/expr/ast.hpp"
#include "cli/expr/eval.hpp"
#include "cli/expr/exact_number.hpp"
#include "cli/expr/fn_custom.hpp"   // find_custom_fn (DQ-0248)
#include "cli/expr/value_eval.hpp"
#include "predicate_eval.hpp"
#include "xbase.hpp"
#include "xbase_field_getters.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstdlib>
#include <string>
#include <string_view>
#include <typeinfo>
#include <vector>

namespace dottalk::expr {

namespace {

enum class NodeKind : std::uint8_t { Opaque, And, Or, Not, NumLeaf, TextLeaf, DateLeaf };

struct Node {
    NodeKind kind = NodeKind::Opaque;
    int lhs = -1, rhs = -1;        // child node indexes (And/Or: both; Not: lhs)
    int field1 = 0;                // 1-based field index (leaves)
    CmpOp op = CmpOp::EQ;          // normalised: field <op> literal
    double num = 0.0;              // NumLeaf literal; DateLeaf YYYYMMDD as a number
    bool long_digits = false;      // NumLeaf: the field or the literal can hold more than
                                   // 15 digits, so equal doubles decide nothing (DQ-0250)
    std::string text_exact;        // TextLeaf literal, trimmed
    std::string text_fold;         // TextLeaf literal, trimmed + upper
};

// Names the raw view answers itself before any field lookup (glue_xbase.cpp,
// make_record_view_raw): a field so named is never read, so never bind it.
bool is_view_special(const std::string& up) {
    return up == "DELETED" || up == "EOF" || up == "BOF" || up == "FOUND" ||
           up == "RECNO" || up == "RECCOUNT";
}

std::string upper_copy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Same trimming as text_compare.cpp's trim_both_copy (std::isspace both ends).
std::string_view trim_view(std::string_view s) {
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

// eval.cpp's iso_date_text: 'YYYY-MM-DD' (digits checked, not the calendar).
bool iso_date_text(const std::string& v, std::string& d8) {
    if (v.size() != 10 || v[4] != '-' || v[7] != '-') return false;
    for (std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u}) {
        if (!std::isdigit(static_cast<unsigned char>(v[i]))) return false;
    }
    d8 = v.substr(0, 4) + v.substr(5, 2) + v.substr(8, 2);
    return true;
}

// DQ-0248: a date worked out from constants alone -- CTOD('1998-09-02'), DATE
// '..', either moved by days or by GOMONTH / DATEADD (what INTERVAL n MONTH
// parses to). A user-defined function of the same name is never constant.
bool is_constant_date(const Expr* e) {
    if (!e) return false;
    if (typeid(*e) == typeid(LitDate)) return true;
    if (typeid(*e) == typeid(FunctionCall)) {
        const auto* fn = static_cast<const FunctionCall*>(e);
        const std::string name = upper_copy(fn->name);
        if (name != "CTOD" && name != "GOMONTH" && name != "DATEADD") return false;
        if (fn->args.empty() || find_custom_fn(name)) return false;
        for (const auto& arg : fn->args) {
            if (!arg) return false;
            if (typeid(*arg) != typeid(LitString) && typeid(*arg) != typeid(LitNumber) &&
                !is_constant_date(arg.get())) return false;
        }
        return true;
    }
    if (typeid(*e) == typeid(Arith)) {
        const auto* a = static_cast<const Arith*>(e);
        if (a->op != ArithOp::Add && a->op != ArithOp::Sub) return false;
        return is_constant_date(a->lhs.get()) && a->rhs && typeid(*a->rhs) == typeid(LitNumber);
    }
    return false;
}

// The YYYYMMDD value of a constant date, from the evaluator the rows would
// use. False when it refuses or gives anything but eight digits (CTOD of
// text that is no date): the leaf then stays with the rows, which report it.
bool constant_date8(const Expr* e, std::string& d8) {
    if (!is_constant_date(e)) return false;
    try { d8 = e->evalString(RecordView{}); }
    catch (...) { return false; }
    return d8.size() == 8 && std::all_of(d8.begin(), d8.end(), [](char c) { return c >= '0' && c <= '9'; });
}

CmpOp mirror(CmpOp op) {
    switch (op) {
        case CmpOp::LT: return CmpOp::GT;
        case CmpOp::LE: return CmpOp::GE;
        case CmpOp::GT: return CmpOp::LT;
        case CmpOp::GE: return CmpOp::LE;
        default:        return op;
    }
}

template <class T>
bool apply(CmpOp op, const T& a, const T& b) {
    switch (op) {
        case CmpOp::EQ: return a == b;
        case CmpOp::NE: return a != b;
        case CmpOp::LT: return a <  b;
        case CmpOp::LE: return a <= b;
        case CmpOp::GT: return a >  b;
        case CmpOp::GE: return a >= b;
    }
    return false;
}

} // namespace

struct BoundPredicate {
    std::vector<Node> nodes;
    int root = -1;
    int leaves = 0;
    bool case_on = false;
};

namespace {

struct Binder {
    const xbase::DbArea& area;
    BoundPredicate& bp;
    // C2b-1: upper-case qualifiers an alias.field reference may carry (SQLSEL).
    const std::vector<std::string>* qualifiers = nullptr;

    int push(Node n) {
        bp.nodes.push_back(std::move(n));
        return static_cast<int>(bp.nodes.size()) - 1;
    }

    int opaque() { return push(Node{}); }

    // 1-based index and upper-case type of a plain field reference, or 0.
    int field_of(const Expr* e, char& type) const {
        if (!e || typeid(*e) != typeid(FieldRef)) return 0;
        std::string name = static_cast<const FieldRef*>(e)->name;
        if (qualifiers) {
            const std::size_t dot = name.find('.');
            if (dot != std::string::npos) {
                const std::string q = upper_copy(name.substr(0, dot));
                bool known = false;
                for (const auto& k : *qualifiers) known = known || (k == q);
                if (!known) return 0;
                name = name.substr(dot + 1);
            }
        }
        if (name.empty() || is_view_special(upper_copy(name))) return 0;
        for (char c : name) {
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_')) return 0;
        }
        const int idx0 = xfg::resolve_field_index_std(area, name);
        if (idx0 < 0) return 0;
        const auto& f = area.fields()[static_cast<std::size_t>(idx0)];
        type = static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
        return idx0 + 1;
    }

    int leaf(const Cmp* c) { return leaf3(c->lhs.get(), c->op, c->rhs.get()); }

    int leaf3(const Expr* L, CmpOp cop, const Expr* R) {
        char lt = 0, rt = 0;
        const int lf = field_of(L, lt);
        const int rf = field_of(R, rt);
        int field1 = 0; char type = 0; const Expr* lit = nullptr; CmpOp op = cop;
        if (lf && !rf)      { field1 = lf; type = lt; lit = R; }
        else if (rf && !lf) { field1 = rf; type = rt; lit = L; op = mirror(op); }
        else return opaque();
        if (!lit) return opaque();

        Node n;
        n.field1 = field1;
        n.op = op;
        if ((type == 'N' || type == 'F') && typeid(*lit) == typeid(LitNumber)) {
            n.kind = NodeKind::NumLeaf;
            const auto* number = static_cast<const LitNumber*>(lit);
            n.num = number->v;
            // A short literal can only tie a longer field value when it is so
            // large that the field's scale adds digits past the 15th. Below
            // that (24 against N(17,2)) equal doubles are equal numbers.
            const auto& fd = area.fields()[static_cast<std::size_t>(field1 - 1)];
            n.long_digits = !number->text.empty() &&
                (plain_number_exceeds_double(number->text) ||
                 (static_cast<std::size_t>(fd.length) > kExactDoubleDigits &&
                  std::fabs(n.num) >= std::pow(10.0, static_cast<int>(kExactDoubleDigits) - static_cast<int>(fd.decimals))));
        } else if (type == 'C' && typeid(*lit) == typeid(LitString)) {
            const std::string& v = static_cast<const LitString*>(lit)->v;
            // A literal that reads as a number would let compare_exprs compare
            // a numeric-looking C value as a number: leave that to it.
            if (to_number(v).has_value()) return opaque();
            n.kind = NodeKind::TextLeaf;
            n.text_exact = std::string(trim_view(v));
            n.text_fold = upper_copy(n.text_exact);
        } else if (type == 'D' && typeid(*lit) == typeid(LitNumber)) {
            // C0d: a constant call such as CTOD("1995-01-01") is expanded once
            // to the number 19950101. compare_exprs has no date rule for a D
            // field facing a number, so both sides read through value_as_number
            // -- the same numbers the LitDate case below compares.
            n.kind = NodeKind::DateLeaf;
            n.num = static_cast<const LitNumber*>(lit)->v;
        } else if (std::string date8; type == 'D' && qualifiers && typeid(*lit) != typeid(LitDate) &&
                                      constant_date8(lit, date8)) {
            // DQ-0248, SQLSEL binding only (FOR expands the call in its text,
            // C0d): the call is worked out once, then compared as a LitDate.
            const auto num = to_number(date8);
            if (!num) return opaque();
            n.kind = NodeKind::DateLeaf;
            n.num = *num;
        } else if (type == 'D' && (typeid(*lit) == typeid(LitString) ||
                                   typeid(*lit) == typeid(LitDate))) {
            // compare_exprs: an ISO 'YYYY-MM-DD' text facing a date operand
            // becomes LitDate(YYYYMMDD); both sides then read as numbers
            // (value_as_number: the D field via normalize_for_compare, the
            // LitDate via to_number of its text). Any other text is left to it.
            const std::string& v = static_cast<const LitString*>(lit)->v;
            std::string d8;
            if (typeid(*lit) == typeid(LitString)) {
                if (!iso_date_text(v, d8)) return opaque();
            } else {
                d8 = v;
            }
            const auto num = to_number(d8);
            if (!num) return opaque();
            n.kind = NodeKind::DateLeaf;
            n.num = *num;
        } else {
            return opaque();
        }
        ++bp.leaves;
        return push(std::move(n));
    }

    int bind(const Expr* e) {
        if (!e) return opaque();
        if (typeid(*e) == typeid(Cmp)) return leaf(static_cast<const Cmp*>(e));
        if (typeid(*e) == typeid(BoolBin)) {
            const auto* b = static_cast<const BoolBin*>(e);
            const int l = bind(b->lhs.get());
            const int r = bind(b->rhs.get());
            Node n;
            n.kind = (b->op == BoolOp::AND) ? NodeKind::And : NodeKind::Or;
            n.lhs = l; n.rhs = r;
            return push(std::move(n));
        }
        // C2b-1, zone binding only (SQLSEL): BETWEEN is the AND of its two
        // comparisons (Between::eval: >= low first, then <= high, as AND
        // short-circuits) and NOT BETWEEN its negation; IN over constants is
        // the OR of '=' leaves (InList::eval) and NOT IN its negation. FOR's
        // row path keeps them opaque.
        if (qualifiers && typeid(*e) == typeid(Between)) {
            const auto* bt = static_cast<const Between*>(e);
            Node n;
            n.kind = NodeKind::And;
            n.lhs = leaf3(bt->operand.get(), CmpOp::GE, bt->low.get());
            n.rhs = leaf3(bt->operand.get(), CmpOp::LE, bt->high.get());
            const int a = push(std::move(n));
            if (!bt->negated) return a;
            Node x; x.kind = NodeKind::Not; x.lhs = a;
            return push(std::move(x));
        }
        if (qualifiers && typeid(*e) == typeid(InList)) {
            const auto* in = static_cast<const InList*>(e);
            if (in->items.empty()) return opaque();
            int acc = -1;
            for (const auto& item : in->items) {
                const int l = leaf3(in->operand.get(), CmpOp::EQ, item.get());
                if (acc < 0) { acc = l; continue; }
                Node o; o.kind = NodeKind::Or; o.lhs = acc; o.rhs = l;
                acc = push(std::move(o));
            }
            if (!in->negated) return acc;
            Node x; x.kind = NodeKind::Not; x.lhs = acc;
            return push(std::move(x));
        }
        if (typeid(*e) == typeid(Not)) {
            const int i = bind(static_cast<const Not*>(e)->inner.get());
            Node n;
            n.kind = NodeKind::Not;
            n.lhs = i;
            return push(std::move(n));
        }
        return opaque();
    }
};

BoundVerdict eval_node(const BoundPredicate& bp, int i, const xbase::DbArea& area) {
    const Node& n = bp.nodes[static_cast<std::size_t>(i)];
    switch (n.kind) {
        case NodeKind::Opaque:
            return BoundVerdict::Defer;

        case NodeKind::And: {
            const BoundVerdict l = eval_node(bp, n.lhs, area);
            if (l != BoundVerdict::True) return l;          // False settles; Defer defers
            return eval_node(bp, n.rhs, area);
        }
        case NodeKind::Or: {
            const BoundVerdict l = eval_node(bp, n.lhs, area);
            if (l != BoundVerdict::False) return l;         // True settles; Defer defers
            return eval_node(bp, n.rhs, area);
        }
        case NodeKind::Not: {
            const BoundVerdict v = eval_node(bp, n.lhs, area);
            if (v == BoundVerdict::Defer) return v;
            return v == BoundVerdict::True ? BoundVerdict::False : BoundVerdict::True;
        }

        default:
            break;
    }
    // R5 (2026-12-19 PT): a leaf over a stored NULL is NULL, not its blank.
    // Defer, so the evaluator carries the NULL through AND / OR / NOT.
    if (area.fieldIsNullable(n.field1) && area.fieldIsNullFromBuffer(n.field1) &&
        dottalk::expr::glue::conditions_carry_null())
        return BoundVerdict::Defer;
    switch (n.kind) {
        case NodeKind::NumLeaf: {
            // The raw view's get_field_num fast path; anything it cannot parse
            // (blank, junk) takes compare_exprs' other branches -> Defer.
            double v = 0.0;
            if (!area.fieldNumFromBuffer(n.field1, v)) return BoundVerdict::Defer;
            if (n.long_digits && v == n.num) return BoundVerdict::Defer;
            return apply(n.op, v, n.num) ? BoundVerdict::True : BoundVerdict::False;
        }

        case NodeKind::DateLeaf: {
            // Decided only when the stored value is exactly eight digits: then
            // normalize_for_compare('D') returns it unchanged and std::stod reads
            // it exactly. Blank, padded or anything else -> Defer.
            std::string raw;
            try { raw = area.decodeFieldFromBuffer(n.field1); }
            catch (...) { return BoundVerdict::Defer; }
            if (raw.size() != 8) return BoundVerdict::Defer;
            double v = 0.0;
            for (char c : raw) {
                if (c < '0' || c > '9') return BoundVerdict::Defer;
                v = v * 10.0 + static_cast<double>(c - '0');
            }
            return apply(n.op, v, n.num) ? BoundVerdict::True : BoundVerdict::False;
        }

        case NodeKind::TextLeaf: {
            std::string raw;
            try { raw = area.decodeFieldFromBuffer(n.field1); }
            catch (...) { return BoundVerdict::Defer; }   // the view reads "" then
            const std::string_view a = trim_view(raw);
            const std::string_view b = n.text_exact;
            if (n.op == CmpOp::EQ || n.op == CmpOp::NE) {
                // compare_text_values + text_match_is_true.
                bool match = (a == b);
                if (!match && !bp.case_on && a.size() == b.size()) {
                    match = true;
                    for (std::size_t k = 0; k < a.size(); ++k) {
                        if (std::toupper(static_cast<unsigned char>(a[k])) !=
                            static_cast<unsigned char>(n.text_fold[k])) { match = false; break; }
                    }
                }
                const bool r = (n.op == CmpOp::EQ) ? match : !match;
                return r ? BoundVerdict::True : BoundVerdict::False;
            }
            if (bp.case_on) {
                return apply(n.op, a, b) ? BoundVerdict::True : BoundVerdict::False;
            }
            const std::string af = upper_copy(std::string(a));
            return apply(n.op, std::string_view(af), std::string_view(n.text_fold))
                       ? BoundVerdict::True : BoundVerdict::False;
        }
        default:
            break;
    }
    return BoundVerdict::Defer;
}

bool bound_eval_disabled() {
    const char* v = std::getenv("DOTTALK_BOUND_EVAL");
    return v && v[0] == '0' && v[1] == '\0';
}

} // namespace

std::shared_ptr<BoundPredicate> bind_predicate(const CompiledPredicate& cp,
                                               const xbase::DbArea& area) {
    if (bound_eval_disabled()) return nullptr;
    const Expr* prog = compiled_predicate_raw_program(cp);
    if (!prog) return nullptr;
    // Only a boolean program reaches prog->eval() in eval_compiled_program;
    // number/string/arithmetic tops take other branches there.
    const std::type_info& t = typeid(*prog);
    if (t != typeid(Cmp) && t != typeid(BoolBin) && t != typeid(Not)) return nullptr;

    auto bp = std::make_shared<BoundPredicate>();
    bp->case_on = predx::get_case_sensitive();
    Binder b{area, *bp};
    bp->root = b.bind(prog);
    if (bp->leaves == 0) return nullptr;
    return bp;
}

std::shared_ptr<BoundPredicate> bind_expr_for_zones(const Expr* prog,
                                                    const xbase::DbArea& area,
                                                    const std::vector<std::string>& qualifiers) {
    if (!prog) return nullptr;
    const std::type_info& t = typeid(*prog);
    if (t != typeid(Cmp) && t != typeid(BoolBin) && t != typeid(Not) &&
        t != typeid(Between) && t != typeid(InList)) return nullptr;
    std::vector<std::string> up;
    for (const auto& q : qualifiers) if (!q.empty()) up.push_back(upper_copy(q));
    auto bp = std::make_shared<BoundPredicate>();
    bp->case_on = predx::get_case_sensitive();
    Binder b{area, *bp, &up};
    bp->root = b.bind(prog);
    if (bp->leaves == 0) return nullptr;
    return bp;
}

BoundVerdict eval_bound(const BoundPredicate& bp, const xbase::DbArea& area) {
    return eval_node(bp, bp.root, area);
}

int bound_leaf_count(const BoundPredicate& bp) { return bp.leaves; }


namespace {

// One leaf over [mn, mx], every row valued: True / False only when every
// value in the range gives that answer under apply().
BoundVerdict zone_leaf(CmpOp op, double mn, double mx, double lit) {
    switch (op) {
        case CmpOp::EQ:
            if (lit < mn || lit > mx) return BoundVerdict::False;
            if (mn == lit && mx == lit) return BoundVerdict::True;
            return BoundVerdict::Defer;
        case CmpOp::NE:
            if (lit < mn || lit > mx) return BoundVerdict::True;
            if (mn == lit && mx == lit) return BoundVerdict::False;
            return BoundVerdict::Defer;
        case CmpOp::LT:
            if (mx < lit) return BoundVerdict::True;
            if (mn >= lit) return BoundVerdict::False;
            return BoundVerdict::Defer;
        case CmpOp::LE:
            if (mx <= lit) return BoundVerdict::True;
            if (mn > lit) return BoundVerdict::False;
            return BoundVerdict::Defer;
        case CmpOp::GT:
            if (mn > lit) return BoundVerdict::True;
            if (mx <= lit) return BoundVerdict::False;
            return BoundVerdict::Defer;
        case CmpOp::GE:
            if (mn >= lit) return BoundVerdict::True;
            if (mx < lit) return BoundVerdict::False;
            return BoundVerdict::Defer;
    }
    return BoundVerdict::Defer;
}

BoundVerdict zone_node(const BoundPredicate& bp, int i, const ZoneLookup& lookup) {
    const Node& n = bp.nodes[static_cast<std::size_t>(i)];
    switch (n.kind) {
        case NodeKind::Opaque:
        case NodeKind::TextLeaf:          // text zones wait for a later step
            return BoundVerdict::Defer;
        case NodeKind::And: {
            const BoundVerdict l = zone_node(bp, n.lhs, lookup);
            if (l != BoundVerdict::True) return l;
            return zone_node(bp, n.rhs, lookup);
        }
        case NodeKind::Or: {
            const BoundVerdict l = zone_node(bp, n.lhs, lookup);
            if (l != BoundVerdict::False) return l;
            return zone_node(bp, n.rhs, lookup);
        }
        case NodeKind::Not: {
            const BoundVerdict v = zone_node(bp, n.lhs, lookup);
            if (v == BoundVerdict::Defer) return v;
            return v == BoundVerdict::True ? BoundVerdict::False : BoundVerdict::True;
        }
        case NodeKind::NumLeaf:
        case NodeKind::DateLeaf: {
            double mn = 0.0, mx = 0.0;
            if (!lookup || !lookup(n.field1, mn, mx)) return BoundVerdict::Defer;
            if (n.long_digits && (mn == n.num || mx == n.num)) return BoundVerdict::Defer;
            return zone_leaf(n.op, mn, mx, n.num);
        }
    }
    return BoundVerdict::Defer;
}

} // namespace

BoundVerdict zone_verdict(const BoundPredicate& bp, const ZoneLookup& lookup) {
    return zone_node(bp, bp.root, lookup);
}

// Columnar CG-1 (DQ-0245): zone_node over a whole batch, one node at a time
// (column at a time). Each row's answer is what zone_node gives with
// lookup(field1) = that row's own value when its status is 0 (mn == mx), and
// "no value" (Defer) otherwise -- so AND / OR / NOT combine per row exactly as
// zone_node does: AND keeps a left answer that is not True, OR one that is
// not False, NOT swaps True and False and keeps Defer.
namespace {

constexpr std::uint8_t kF = 0, kT = 1, kD = 2;

void batch_node(const BoundPredicate& bp, int i, const TypedBatch& b, std::vector<std::uint8_t>& out) {
    const Node& n = bp.nodes[static_cast<std::size_t>(i)];
    const std::uint32_t rows = b.rows;
    out.assign(rows, kD);
    switch (n.kind) {
        case NodeKind::Opaque:
        case NodeKind::TextLeaf:
            return;
        case NodeKind::And:
        case NodeKind::Or: {
            batch_node(bp, n.lhs, b, out);
            std::vector<std::uint8_t> right;
            batch_node(bp, n.rhs, b, right);
            const std::uint8_t pass = n.kind == NodeKind::And ? kT : kF;
            for (std::uint32_t r = 0; r < rows; ++r)
                if (out[r] == pass) out[r] = right[r];
            return;
        }
        case NodeKind::Not:
            batch_node(bp, n.lhs, b, out);
            for (std::uint32_t r = 0; r < rows; ++r)
                if (out[r] != kD) out[r] = out[r] == kT ? kF : kT;
            return;
        case NodeKind::NumLeaf:
        case NodeKind::DateLeaf: {
            const BatchColumn* c = b.column(n.field1);
            if (!c || (c->kind != 'N' && c->kind != 'D')) return;
            for (std::uint32_t r = 0; r < rows; ++r) {
                if (c->status[r] != 0) continue;
                const double v = batch_number(*c, r);
                if (n.long_digits && v == n.num) continue;   // stays Defer
                const BoundVerdict verdict = zone_leaf(n.op, v, v, n.num);
                out[r] = verdict == BoundVerdict::True ? kT : verdict == BoundVerdict::False ? kF : kD;
            }
            return;
        }
    }
}

} // namespace

void batch_verdicts(const BoundPredicate& bp, const TypedBatch& batch, std::vector<std::uint8_t>& out) {
    if (bp.root < 0) { out.assign(batch.rows, kD); return; }
    batch_node(bp, bp.root, batch, out);
}

std::vector<int> zone_fields(const BoundPredicate& bp) {
    std::vector<int> out;
    for (const Node& n : bp.nodes) {
        if (n.kind != NodeKind::NumLeaf && n.kind != NodeKind::DateLeaf) continue;
        if (std::find(out.begin(), out.end(), n.field1) == out.end()) out.push_back(n.field1);
    }
    return out;
}

namespace {

void collect_index_terms(const BoundPredicate& bp, int i, std::vector<IndexTerm>& out) {
    if (i < 0) return;
    const Node& n = bp.nodes[static_cast<std::size_t>(i)];
    if (n.kind == NodeKind::And) {
        collect_index_terms(bp, n.lhs, out);
        collect_index_terms(bp, n.rhs, out);
        return;
    }
    if (n.kind != NodeKind::NumLeaf && n.kind != NodeKind::DateLeaf) return;
    if (n.op == CmpOp::NE) return;
    const char kind = n.kind == NodeKind::NumLeaf ? 'N' : 'D';
    IndexTerm* t = nullptr;
    for (auto& x : out) if (x.field1 == n.field1) { t = &x; break; }
    if (!t) { out.push_back(IndexTerm{}); t = &out.back(); t->field1 = n.field1; t->kind = kind; }
    const double v = n.num;
    switch (n.op) {
        case CmpOp::EQ:
            if (!t->has_eq) { t->has_eq = true; t->eq = v; }
            break;
        case CmpOp::GT: case CmpOp::GE:
            if (!t->has_lo || v > t->lo || (v == t->lo && n.op == CmpOp::GT)) {
                t->has_lo = true; t->lo = v; t->lo_strict = (n.op == CmpOp::GT);
            }
            break;
        case CmpOp::LT: case CmpOp::LE:
            if (!t->has_hi || v < t->hi || (v == t->hi && n.op == CmpOp::LT)) {
                t->has_hi = true; t->hi = v; t->hi_strict = (n.op == CmpOp::LT);
            }
            break;
        default:
            break;
    }
}

void plan_and(const BoundPredicate& bp, int i, IndexPlan& p);

void plan_node(const BoundPredicate& bp, int i, IndexPlan& p) {
    p = IndexPlan{};
    if (i < 0) return;
    const Node& n = bp.nodes[static_cast<std::size_t>(i)];
    if (n.kind == NodeKind::Or) {
        p.kind = IndexPlan::Kind::Or;
        // Flatten the OR chain, left to right (the order the line names them).
        std::vector<int> stack{n.rhs, n.lhs};
        std::vector<int> alts;
        while (!stack.empty()) {
            const int j = stack.back(); stack.pop_back();
            if (j >= 0 && bp.nodes[static_cast<std::size_t>(j)].kind == NodeKind::Or) {
                stack.push_back(bp.nodes[static_cast<std::size_t>(j)].rhs);
                stack.push_back(bp.nodes[static_cast<std::size_t>(j)].lhs);
            } else {
                alts.push_back(j);
            }
        }
        for (int j : alts) {
            IndexPlan k;
            plan_node(bp, j, k);
            if (k.kind == IndexPlan::Kind::None) { p = IndexPlan{}; return; }
            p.kids.push_back(std::move(k));
        }
        return;
    }
    plan_and(bp, i, p);
    if (p.terms.empty() && p.kids.empty()) p = IndexPlan{};
}

void plan_and(const BoundPredicate& bp, int i, IndexPlan& p) {
    p.kind = IndexPlan::Kind::And;
    std::vector<int> stack{i};
    while (!stack.empty()) {
        const int j = stack.back(); stack.pop_back();
        if (j < 0) continue;
        const Node& n = bp.nodes[static_cast<std::size_t>(j)];
        if (n.kind == NodeKind::And) { stack.push_back(n.rhs); stack.push_back(n.lhs); continue; }
        if (n.kind == NodeKind::NumLeaf || n.kind == NodeKind::DateLeaf) {
            if (n.op == CmpOp::NE) {
                IndexTerm t; t.field1 = n.field1; t.kind = n.kind == NodeKind::NumLeaf ? 'N' : 'D';
                t.has_eq = true; t.eq = n.num;
                p.minus.push_back(t);
            } else {
                collect_index_terms(bp, j, p.terms);
            }
            continue;
        }
        if (n.kind == NodeKind::Not && n.lhs >= 0) {
            const Node& c = bp.nodes[static_cast<std::size_t>(n.lhs)];
            if ((c.kind == NodeKind::NumLeaf || c.kind == NodeKind::DateLeaf) && c.op == CmpOp::EQ) {
                IndexTerm t; t.field1 = c.field1; t.kind = c.kind == NodeKind::NumLeaf ? 'N' : 'D';
                t.has_eq = true; t.eq = c.num;
                p.minus.push_back(t);
            }
            continue;
        }
        if (n.kind == NodeKind::Or) {
            IndexPlan k;
            plan_node(bp, j, k);
            if (k.kind != IndexPlan::Kind::None) p.kids.push_back(std::move(k));
            continue;
        }
        // Opaque, text and anything else: left for the full test.
    }
}

} // namespace

IndexPlan index_plan(const BoundPredicate& bp) {
    IndexPlan p;
    plan_node(bp, bp.root, p);
    return p;
}

std::vector<IndexTerm> and_index_terms(const BoundPredicate& bp) {
    std::vector<IndexTerm> out;
    collect_index_terms(bp, bp.root, out);
    return out;
}

} // namespace dottalk::expr
