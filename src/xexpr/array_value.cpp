// @dottalk.file v1
// subsystem: xexpr
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/xexpr/array_value.cpp
// DotScript array runtime core. See array_value.hpp. Single source of truth for
// array graph mechanics (DOTSCRIPT-ARRAYS lane, AIF-038, M1a). Unit-proven.

#include "xexpr/array_value.hpp"

#include <atomic>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace dottalk::array {

namespace {

std::uint64_t next_object_id() noexcept
{
    static std::atomic<std::uint64_t> counter{0};
    return ++counter;
}

ArrayRef make_array()
{
    auto a = std::make_shared<ArrayValue>();
    a->object_id = next_object_id();
    return a;
}

const ArrayRef* as_array(const Value& v) noexcept
{
    return std::get_if<ArrayRef>(&v);
}

// Depth-first reachability over the array graph: can `from` reach `target`?
bool reaches(const ArrayValue* from, const ArrayValue* target,
             std::unordered_set<const ArrayValue*>& visited) noexcept
{
    if (from == nullptr) return false;
    if (from == target) return true;
    if (!visited.insert(from).second) return false;   // already explored
    for (const Value& e : from->elements) {
        if (const ArrayRef* child = as_array(e)) {
            if (reaches(child->get(), target, visited)) return true;
        }
    }
    return false;
}

ArrayRef clone_rec(const ArrayRef& src,
                   std::unordered_map<const ArrayValue*, ArrayRef>& clones)
{
    if (!src) return nullptr;
    auto it = clones.find(src.get());
    if (it != clones.end()) return it->second;        // shared child cloned once (§37)

    ArrayRef dst = make_array();
    clones.emplace(src.get(), dst);                   // register BEFORE recursing
    dst->elements.reserve(src->elements.size());
    for (const Value& e : src->elements) {
        if (const ArrayRef* child = as_array(e)) {
            dst->elements.push_back(clone_rec(*child, clones));
        } else {
            dst->elements.push_back(e);               // scalar: plain copy
        }
    }
    return dst;
}

bool equal_rec(const Value& l, const Value& r,
               std::unordered_set<std::uint64_t>& comparing)
{
    const ArrayRef* la = as_array(l);
    const ArrayRef* ra = as_array(r);
    if ((la != nullptr) != (ra != nullptr)) return false;   // one array, one scalar

    if (la && ra) {
        const ArrayValue* lp = la->get();
        const ArrayValue* rp = ra->get();
        if (lp == rp) return true;                          // same object
        if (!lp || !rp) return false;
        if (lp->elements.size() != rp->elements.size()) return false;
        // visited-pair guard (cycle safety, §12.3): pack the two ids into a key.
        const std::uint64_t key = (lp->object_id << 32) ^ rp->object_id;
        if (!comparing.insert(key).second) return true;     // already comparing this pair
        for (std::size_t i = 0; i < lp->elements.size(); ++i) {
            if (!equal_rec(lp->elements[i], rp->elements[i], comparing)) return false;
        }
        return true;
    }
    // Both scalars: variant equality (NilValue/bool/int64/double/string).
    return l == r;
}

} // namespace

// ---- construction -----------------------------------------------------------

ArrayRef create_empty() { return make_array(); }

ArrayRef create_sized(std::size_t count)
{
    ArrayRef a = make_array();
    a->elements.assign(count, Value{NilValue{}});
    return a;
}

ArrayRef create_nested(const std::vector<std::size_t>& dims, ArrayError& err)
{
    err = ArrayError::None;
    if (dims.empty()) return create_empty();

    // Build depth-first so each child is an INDEPENDENT array (§33), never a
    // repeated reference to one shared child.
    const std::size_t count = dims.front();
    ArrayRef a = create_sized(count);
    if (dims.size() > 1) {
        std::vector<std::size_t> rest(dims.begin() + 1, dims.end());
        for (std::size_t i = 0; i < count; ++i) {
            a->elements[i] = create_nested(rest, err);
            if (err != ArrayError::None) return nullptr;
        }
    }
    return a;
}

// ---- inspection -------------------------------------------------------------

std::size_t length(const ArrayRef& a) noexcept
{
    return a ? a->elements.size() : 0;
}

bool is_array(const Value& v) noexcept { return as_array(v) != nullptr; }

// ---- indexing ---------------------------------------------------------------

bool checked_offset(const ArrayValue& a, std::int64_t one_based,
                    std::size_t& out, ArrayError& err) noexcept
{
    if (one_based < 1) { err = ArrayError::IndexRange; return false; }
    const std::size_t idx = static_cast<std::size_t>(one_based);
    if (idx > a.elements.size()) { err = ArrayError::IndexRange; return false; }
    out = idx - 1;                                        // the ONE place we subtract 1
    err = ArrayError::None;
    return true;
}

bool get(const ArrayRef& a, std::int64_t one_based, Value& out, ArrayError& err)
{
    if (!a) { err = ArrayError::IndexRange; return false; }
    std::size_t off = 0;
    if (!checked_offset(*a, one_based, off, err)) return false;
    out = a->elements[off];
    return true;
}

bool set(const ArrayRef& a, std::int64_t one_based, Value v, ArrayError& err)
{
    if (!a) { err = ArrayError::IndexRange; return false; }
    std::size_t off = 0;
    if (!checked_offset(*a, one_based, off, err)) return false;   // no implicit resize (§9)
    if (would_create_cycle(a, v)) { err = ArrayError::Cycle; return false; }
    a->elements[off] = std::move(v);
    ++a->mutation_sequence;
    err = ArrayError::None;
    return true;
}

// ---- mutation ---------------------------------------------------------------

bool add(const ArrayRef& a, Value v, Value& appended, ArrayError& err)
{
    if (!a) { err = ArrayError::IndexRange; return false; }
    if (would_create_cycle(a, v)) { err = ArrayError::Cycle; return false; }
    a->elements.push_back(std::move(v));
    appended = a->elements.back();
    ++a->mutation_sequence;
    ++a->structure_sequence;
    err = ArrayError::None;
    return true;
}

bool resize(const ArrayRef& a, std::size_t new_len, ArrayError& err)
{
    if (!a) { err = ArrayError::IndexRange; return false; }
    if (new_len > a->elements.size()) {
        a->elements.resize(new_len, Value{NilValue{}});           // grow with NIL
    } else {
        a->elements.resize(new_len);                              // shrink, discard tail
    }
    ++a->mutation_sequence;
    ++a->structure_sequence;
    err = ArrayError::None;
    return true;
}

// ---- identity / clone / equality --------------------------------------------

ArrayRef clone_deep(const ArrayRef& src)
{
    std::unordered_map<const ArrayValue*, ArrayRef> clones;
    return clone_rec(src, clones);
}

bool same_object(const ArrayRef& l, const ArrayRef& r) noexcept
{
    return l.get() == r.get() && l.get() != nullptr;
}

bool equal_structural(const Value& l, const Value& r)
{
    std::unordered_set<std::uint64_t> comparing;
    return equal_rec(l, r, comparing);
}

// ---- cycle policy -----------------------------------------------------------

bool would_create_cycle(const ArrayRef& container, const Value& candidate) noexcept
{
    const ArrayRef* ca = as_array(candidate);
    if (!ca || !*ca || !container) return false;
    // Inserting `candidate` into `container` cycles iff candidate can already
    // reach container (or is container).
    std::unordered_set<const ArrayValue*> visited;
    return reaches(ca->get(), container.get(), visited);
}

// ---- indexed assignment -----------------------------------------------------

bool checked_script_index(const ArrayRef& a, const Value& index,
                          std::int64_t& one_based, ArrayError& err) noexcept
{
    const double* d = std::get_if<double>(&index);
    if (!d || !std::isfinite(*d) || std::floor(*d) != *d) { err = ArrayError::IndexType; return false; }
    if (!a) { err = ArrayError::NotArray; return false; }
    // Past 2^53 no array reaches, and the cast below stays defined.
    if (*d > 9007199254740992.0 || *d < -9007199254740992.0) { err = ArrayError::IndexRange; return false; }
    const std::int64_t i = static_cast<std::int64_t>(*d);
    std::size_t off = 0;
    if (!checked_offset(*a, i, off, err)) return false;
    one_based = i;
    return true;
}

bool ElementLValue::read(Value& out, ArrayError& err) const { return get(owner_, index_, out, err); }
bool ElementLValue::write(Value v, ArrayError& err) { return set(owner_, index_, std::move(v), err); }

bool resolve_element(const Value& root, const std::vector<Value>& indexes,
                     ElementLValue& out, ResolveFailure& failure)
{
    failure = ResolveFailure{};
    const ArrayRef* top = as_array(root);
    if (!top || !*top) { failure.err = ArrayError::NotArray; return false; }
    if (indexes.empty()) { failure.err = ArrayError::IndexType; return false; }
    ArrayRef at = *top;
    for (std::size_t k = 0; k < indexes.size(); ++k) {
        std::int64_t i = 0;
        failure.level = k;
        failure.length = length(at);
        if (!checked_script_index(at, indexes[k], i, failure.err)) return false;
        if (k + 1 == indexes.size()) {
            out.owner_ = std::move(at);
            out.index_ = i;
            return true;
        }
        Value next;
        if (!get(at, i, next, failure.err)) return false;
        const ArrayRef* child = as_array(next);
        if (!child || !*child) { failure.err = ArrayError::Intermediate; return false; }
        at = *child;
    }
    return false;
}

namespace {
std::string trim_copy(const std::string& s) {
    std::size_t b = 0, e = s.size();
    while (b < e && static_cast<unsigned char>(s[b]) <= ' ') ++b;
    while (e > b && static_cast<unsigned char>(s[e - 1]) <= ' ') --e;
    return s.substr(b, e - b);
}
bool name_start(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
bool name_char(char c) { return name_start(c) || (c >= '0' && c <= '9'); }
} // namespace

bool split_indexed_assignment(const std::string& text, std::string& name,
                              std::vector<std::string>& indexes, std::string& expr) {
    indexes.clear();
    std::size_t i = text.find('[');
    if (i == std::string::npos) return false;
    name = trim_copy(text.substr(0, i));
    const auto skip = [&]() { while (i < text.size() && static_cast<unsigned char>(text[i]) <= ' ') ++i; };
    while (i < text.size() && text[i] == '[') {
        std::size_t start = ++i;
        int depth = 0;
        char quote = 0;
        bool closed = false;
        for (; i < text.size(); ++i) {
            const char c = text[i];
            if (quote) { if (c == quote) quote = 0; continue; }   // a doubled quote reopens
            if (c == '"' || c == '\'') { quote = c; continue; }
            if (c == '(' || c == '[' || c == '{') { ++depth; continue; }
            if (depth > 0) { if (c == ')' || c == ']' || c == '}') --depth; continue; }
            if (c == ',' || c == ']') {
                indexes.push_back(trim_copy(text.substr(start, i - start)));
                if (indexes.back().empty()) return false;
                start = i + 1;
                if (c == ']') { closed = true; ++i; break; }
                continue;
            }
            if (c == ')' || c == '}') return false;
        }
        if (!closed) return false;
        skip();
    }
    if (i >= text.size() || text[i] != '=' || (i + 1 < text.size() && text[i + 1] == '=')) return false;
    expr = trim_copy(text.substr(i + 1));
    return !expr.empty();
}

bool bare_indexed_assignment(const std::string& line, std::string& rest) {
    const std::string t = trim_copy(line);
    if (t.size() < 2 || t[0] != '$' || !name_start(t[1])) return false;
    std::size_t i = 2;
    while (i < t.size() && name_char(t[i])) ++i;
    while (i < t.size() && static_cast<unsigned char>(t[i]) <= ' ') ++i;
    if (i >= t.size() || t[i] != '[') return false;
    std::string name, expr;
    std::vector<std::string> indexes;
    const std::string body = t.substr(1);
    if (!split_indexed_assignment(body, name, indexes, expr)) return false;
    rest = body;
    return true;
}

} // namespace dottalk::array
