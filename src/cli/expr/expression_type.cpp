// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: what an expression returns, worked out without reading a row
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// src/cli/expr/expression_type.cpp
#include "cli/expr/expression_type.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "cli/expr/fn_custom.hpp"   // find_custom_fn
#include "cli/expr/function_signature.hpp"

namespace dottalk::expr {
namespace {

std::string upcopy(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool is_number(char t) { return t == 'N' || t == 'F' || t == 'I' || t == 'B' || t == 'Y'; }
bool is_text(char t)   { return t == 'C' || t == 'M' || t == 'V'; }

const char* word(char t)
{
    if (is_text(t))   return "text";
    if (is_number(t)) return "a number";
    switch (t) {
        case 'D': return "a date";
        case 'T': return "a date-time";
        case 'L': return "logical";
        case 'W': return "bytes";
        default:  return "a value of unknown type";
    }
}

struct Refused : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Walker {
    const ExprFieldLookup& lookup;
    RecordView             types;   // answers field TYPES only; no row is read
    ExprType&              whole;

    Walker(const ExprFieldLookup& f, ExprType& w) : lookup(f), whole(w)
    {
        types.get_field_type = [this](std::string_view n) -> std::optional<char> {
            const auto d = lookup(std::string(n));
            return d ? std::optional<char>(d->type) : std::nullopt;
        };
        types.get_field_str = [](std::string_view) { return std::string(); };
        types.get_field_num = [](std::string_view) { return std::optional<double>(); };
    }

    static ExprType make(char type, std::optional<int> width, const char* prov, bool nullable = false)
    {
        ExprType t;
        t.type = type;
        t.width = width;
        t.width_prov = width ? prov : "none";
        t.nullable = nullable;
        return t;
    }

    // Digits before the point, sign included, as the evaluator prints them:
    // a field may store ".5" or "-.5", which print as 0.5 and -0.5.
    static std::optional<int> whole_part(const ExprType& t)
    {
        if (!is_number(t.type) || t.type == 'B' || !t.width || !t.decimals) return std::nullopt;
        const int w = *t.width - (*t.decimals > 0 ? *t.decimals + 1 : 0);
        return std::max(w, *t.decimals > 0 ? 2 : 1);
    }

    static ExprType number(std::optional<int> before, int decimals, bool nullable)
    {
        // Past 15 digits a double prints in its own form, so claim only the cap.
        if (before && *before + decimals <= 15) {
            ExprType t = make('N', *before + (decimals > 0 ? decimals + 1 : 0), "derived:arithmetic", nullable);
            t.decimals = decimals;
            return t;
        }
        return make('N', kNumberWidth, "derived:computed_number", nullable);
    }

    ExprType function(const std::string& raw, const std::vector<std::unique_ptr<Expr>>& args)
    {
        const std::string name = upcopy(raw);
        const FunctionSignature* sig = find_function_signature(name);
#ifndef SQLSEL_CORE_ONLY   // the core build has no DEFFN registry (as in eval.cpp)
        if (!sig && find_custom_fn(name))
            throw Refused("function " + name + "() was made with DEFFN, which declares no result type");
        if (!sig && any_user_fn() && find_user_fn(name))   // AIF-218 FQ3
            throw Refused(refuse_user_call(name, "this expression"));
#endif
        if (!function_is_callable(name))
            throw Refused(sig ? "function " + name + "() is documented but no expression can run it yet"
                              : "no function named '" + name + "'");
        int lo = 0, hi = 0;
        if (function_arg_counts(name, lo, hi)) {
            const int n = static_cast<int>(args.size());
            if (n < lo || (hi >= 0 && n > hi)) {
                const std::string takes = hi < 0 ? std::to_string(lo) + " or more" : lo == hi ? std::to_string(lo)
                                        : std::to_string(lo) + " to " + std::to_string(hi);
                throw Refused("function " + name + "() takes " + takes + " argument(s), not " + std::to_string(n));
            }
        }
        if (!sig) return ExprType{};
        // These answer from the row itself, so the same row gives the same answer.
        const bool of_the_row = name == "RECNO" || name == "DELETED" || name == "ISNULL";
        if (!sig->deterministic && !of_the_row) whole.deterministic = false;

        std::vector<ExprType> at;
        std::vector<ArgFacts> facts;
        bool any_null = false, all_null = !args.empty();
        for (const auto& a : args) {
            at.push_back(walk(a.get()));
            ArgFacts f;
            f.width = at.back().width;
            if (const auto* n = dynamic_cast<const LitNumber*>(a.get()))
                if (std::floor(n->v) == n->v && std::fabs(n->v) < 1e6) f.value = static_cast<int>(n->v);
            facts.push_back(f);
            any_null = any_null || at.back().nullable;
            all_null = all_null && at.back().nullable;
        }
        const bool picks = sig->result == 'A';   // COALESCE, NVL, IFNULL
        ExprType t = make(picks ? at.front().type : sig->result, result_width(*sig, facts), width_rule_provenance(*sig),
                          picks ? all_null : any_null && name != "ISNULL");
        if (picks) {
            for (const auto& a : at) if (a.type && t.type && !same_kind(a.type, t.type)) mixed(name, t.type, a.type);
            t.decimals = common_decimals(at);
        }
        return t;
    }

    static bool same_kind(char a, char b)
    {
        return a == b || (is_number(a) && is_number(b)) || (is_text(a) && is_text(b));
    }
    void mixed(const std::string& what, char first, char other)
    {
        whole.warnings.push_back(what + " can return " + word(first) + " or " + word(other) +
                                 "; the first one decides the reported type");
    }
    static std::optional<int> common_decimals(const std::vector<ExprType>& v)
    {
        std::optional<int> d;
        for (const auto& t : v) {
            if (!t.type) continue;            // a NULL literal
            if (!t.decimals) return std::nullopt;
            d = std::max(d.value_or(0), *t.decimals);
        }
        return d;
    }

    ExprType logical(std::initializer_list<const Expr*> parts)
    {
        bool nullable = false;
        for (const Expr* p : parts) if (p) nullable = walk(p).nullable || nullable;
        return make('L', 3, "derived:logical", nullable);
    }

    ExprType field(const std::string& name)
    {
        if (const auto f = lookup(name)) {
            const std::string up = upcopy(name);
            if (std::find(whole.fields.begin(), whole.fields.end(), up) == whole.fields.end()) whole.fields.push_back(up);
            // A memo or BLOB field stores a number that points at its value, so
            // the stored width says nothing about the text.
            const bool pointer = f->type == 'M' || f->type == 'G' || f->type == 'P' || f->type == 'W';
            ExprType t = make(f->type, pointer ? std::nullopt : std::optional<int>(f->width), "derived:field_width", f->nullable);
            if (is_number(f->type) && f->type != 'B') t.decimals = f->decimals;
            return t;
        }
        // RECNO, DELETED, EOF ... also read without parentheses.
        for (const char* n : {"RECNO", "DELETED", "EOF", "BOF", "FOUND"})
            if (upcopy(name) == n) return function(name, {});
        throw Refused("no field named '" + name + "'");
    }

    ExprType arithmetic(const Arith& a)
    {
        const ExprType l = walk(a.lhs.get()), r = walk(a.rhs.get());
        const bool nullable = l.nullable || r.nullable;
        if (interval_yields_datetime(types, &a)) return make('T', 18, "derived:date_arithmetic", nullable);
        switch (a.date_kind(types)) {
            case Arith::DateArith::Date:  return make('D', 8, "derived:date_arithmetic", nullable);
            case Arith::DateArith::Days:  return make('N', 8, "derived:date_arithmetic", nullable);
            case Arith::DateArith::Stamp: return make('T', 18, "derived:date_arithmetic", nullable);
            case Arith::DateArith::None:  break;
        }
        if (a.is_character(types)) {
            std::optional<int> w;
            // A logical joins as .T. or .F., three cells whatever the field stores.
            const auto cells = [](const ExprType& t) { return t.type == 'L' ? std::optional<int>(3) : t.width; };
            if (cells(l) && cells(r)) w = *cells(l) + *cells(r);
            return make('C', w, "derived:sum_of_widths", nullable);
        }
        const bool plus_minus = a.op == ArithOp::Add || a.op == ArithOp::Sub;
        if (plus_minus && l.type && r.type && is_text(l.type) != is_text(r.type))
            throw Refused(std::string("operator/operand type mismatch: ") + word(l.type) +
                          (a.op == ArithOp::Add ? " + " : " - ") + word(r.type));

        const auto li = whole_part(l), ri = whole_part(r);
        std::optional<int> before;
        int decimals = 0;
        if (li && ri && a.op != ArithOp::Div) {
            decimals = a.op == ArithOp::Mul ? *l.decimals + *r.decimals : std::max(*l.decimals, *r.decimals);
            // One carry digit; a difference may also gain a sign.
            before = a.op == ArithOp::Mul ? *li + *ri : std::max(*li, *ri) + (a.op == ArithOp::Sub ? 2 : 1);
        }
        return number(before, decimals, nullable);
    }

    ExprType case_of(const CaseExpr& c)
    {
        if (c.subject) (void)walk(c.subject.get());
        std::vector<ExprType> v;
        for (const auto& arm : c.arms) {
            (void)walk(arm.first.get());
            v.push_back(walk(arm.second.get()));
        }
        if (c.otherwise) v.push_back(walk(c.otherwise.get()));
        if (v.empty()) return ExprType{};
        ExprType t;
        t.type = v.front().type;
        t.nullable = !c.otherwise;
        std::optional<int> w = 0;
        for (const auto& b : v) {
            t.nullable = t.nullable || b.nullable;
            if (b.type && t.type && !same_kind(b.type, t.type)) mixed("CASE", t.type, b.type);
            if (!b.type && b.nullable) continue;   // a NULL literal has no width of its own
            w = w && b.width ? std::optional<int>(std::max(*w, *b.width)) : std::nullopt;
        }
        t.width = w;
        t.width_prov = w ? "derived:widest_branch" : "none";
        if (is_number(t.type)) t.decimals = common_decimals(v);
        return t;
    }

    ExprType walk(const Expr* e)
    {
        if (!e) return ExprType{};
        if (const auto* n = dynamic_cast<const LitNumber*>(e)) {
            std::string s = n->text;
            if (s.empty()) {   // a constant the parser worked out, 1 + 2
                char buf[40];
                std::snprintf(buf, sizeof buf, "%.15g", n->v);
                s = buf;
            }
            if (s.find_first_not_of("0123456789.-") != std::string::npos)
                return make('N', kNumberWidth, "derived:computed_number");
            ExprType t = make('N', static_cast<int>(s.size()), "derived:literal");
            const auto dot = s.find('.');
            t.decimals = dot == std::string::npos ? 0 : static_cast<int>(s.size() - dot - 1);
            return t;
        }
        if (dynamic_cast<const LitDate*>(e)) return make('D', 8, "derived:literal");
        if (const auto* s = dynamic_cast<const LitDateTime*>(e))
            return make('T', static_cast<int>(s->v.size()), "derived:literal");
        if (const auto* s = dynamic_cast<const LitString*>(e))
            return make('C', static_cast<int>(s->v.size()), "derived:literal");
        if (dynamic_cast<const LitBool*>(e)) return make('L', 3, "derived:literal");
        if (dynamic_cast<const LitNull*>(e)) { ExprType t; t.nullable = true; return t; }
        if (const auto* f = dynamic_cast<const FieldRef*>(e)) return field(f->name);
        if (const auto* c = dynamic_cast<const FunctionCall*>(e)) {
            ExprType t = function(c->name, c->args);
            if (c->from_interval && interval_yields_datetime(types, e))
                return make('T', 18, "derived:date_arithmetic", t.nullable);
            return t;
        }
        if (const auto* a = dynamic_cast<const Arith*>(e)) return arithmetic(*a);
        if (const auto* c = dynamic_cast<const CaseExpr*>(e)) return case_of(*c);
        if (const auto* c = dynamic_cast<const Cmp*>(e)) return logical({c->lhs.get(), c->rhs.get()});
        if (const auto* b = dynamic_cast<const BoolBin*>(e)) return logical({b->lhs.get(), b->rhs.get()});
        if (const auto* n = dynamic_cast<const Not*>(e)) return logical({n->inner.get()});
        if (const auto* b = dynamic_cast<const Between*>(e))
            return logical({b->operand.get(), b->low.get(), b->high.get()});
        if (const auto* l = dynamic_cast<const Like*>(e)) return logical({l->operand.get(), l->pattern.get()});
        if (const auto* l = dynamic_cast<const InList*>(e)) {
            ExprType t = logical({l->operand.get()});
            for (const auto& i : l->items) t.nullable = walk(i.get()).nullable || t.nullable;
            return t;
        }
        if (const auto* n = dynamic_cast<const IsNullTest*>(e)) {
            ExprType t = logical({n->operand.get()});
            t.nullable = false;   // IS NULL always answers
            return t;
        }
        if (dynamic_cast<const IntervalLit*>(e))
            throw Refused("INTERVAL needs a date or date-time in front of it");
        return ExprType{};
    }
};

} // namespace

bool describe_expression(const Expr* program, const ExprFieldLookup& field, ExprType& out, std::string& err)
{
    out = ExprType{};
    if (!program) { err = "the expression is empty"; return false; }
    try {
        Walker w(field, out);
        ExprType t = w.walk(program);
        t.deterministic = out.deterministic;
        t.fields = std::move(out.fields);
        t.warnings = std::move(out.warnings);
        out = std::move(t);
        return true;
    } catch (const std::exception& ex) {
        out = ExprType{};
        err = ex.what();
        return false;
    }
}

} // namespace dottalk::expr
