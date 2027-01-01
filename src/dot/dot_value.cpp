// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: the values of a Dot program, their arithmetic and comparison
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_value.hpp"

#include "cli/command_output.hpp"

#include <cmath>
#include <cstdio>
#include <set>
#include <utility>

namespace dottalk::dot {

using namespace dottalk::expr;

std::string message(Message id, const Vars& vars) { return cli::cmdout::message_text(id, vars); }

Error make_error(Message id, const Vars& vars, int line)
{
    return Error{dottalk::helpdata::message_key(id), message(id, vars), line};
}

void raise(Message id, const Vars& vars, int line) { throw make_error(id, vars, line); }

void let_go(std::vector<Value> rest)
{
    while (!rest.empty()) {
        Value v = std::move(rest.back());
        rest.pop_back();
        if (auto* a = std::get_if<ArrayRef>(&v); a && a->use_count() == 1) {
            for (Value& item : (*a)->items) rest.push_back(std::move(item));
            (*a)->items.clear();
        } else if (auto* o = std::get_if<ObjectRef>(&v); o && o->use_count() == 1) {
            (*o)->hand_over(rest);
        }
    }
}

Array::~Array() { let_go(std::move(items)); }

Value Object::get(const std::string& name) const { raise(Message::DotMember, {{"kind", title()}, {"name", name}}); }
Value Object::call(const std::string& name, const std::vector<Value>&)
{
    raise(Message::DotMember, {{"kind", title()}, {"name", name}});
}
void Object::put(const std::string& name)
{
    get(name);
    raise(Message::DotReadOnly, {{"name", name}});
}

Value number(long long v)
{
    Exact d;
    d.negative = v < 0;
    d.lo = v < 0 ? 0ull - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
    return d;
}

// ---- dates -------------------------------------------------------------------

namespace {

constexpr std::int64_t kDay = 86400000;

// Days since 1970-01-01 in the Gregorian calendar, and back (Howard Hinnant's
// published method).
std::int32_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int era = y / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

void civil_from_days(std::int32_t z, int& y, int& m, int& d)
{
    z += 719468;
    const int era = z / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y = yoe + era * 400 + (m <= 2);
}

bool civil(int y, int m, int d, Date& out)
{
    static const int length[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (y < 1 || y > 9999 || m < 1 || m > 12 || d < 1) return false;
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if (d > length[m - 1] + (m == 2 && leap ? 1 : 0)) return false;
    out.days = days_from_civil(y, m, d);
    return true;
}

std::string date_text(Date date, const char* format)
{
    int y = 0, m = 0, d = 0;
    civil_from_days(date.days, y, m, d);
    char text[40];
    std::snprintf(text, sizeof text, format, y, m, d);
    return text;
}

bool clock(int h, int m, int s, int ms, Date day, Value& out)
{
    if (h > 23 || m > 59 || s > 59) return false;
    out = DateTime{day.days * kDay + ((h * 60LL + m) * 60 + s) * 1000 + ms};
    return true;
}

// `text` matches `shape`, where 9 stands for a digit.
bool shaped(const std::string& text, const char* shape)
{
    std::size_t i = 0;
    for (; shape[i]; ++i)
        if (i >= text.size() || (shape[i] == '9' ? text[i] < '0' || text[i] > '9' : text[i] != shape[i])) return false;
    return i == text.size();
}

int digits_at(const std::string& text, std::size_t from, std::size_t count)
{
    int v = 0;
    for (std::size_t i = from; i < from + count; ++i) v = v * 10 + (text[i] - '0');
    return v;
}

} // namespace

bool parse_date(const std::string& text, Value& out)
{
    const bool day_only = shaped(text, "9999-99-99"), minutes = shaped(text, "9999-99-99 99:99"),
               seconds = shaped(text, "9999-99-99 99:99:99");
    Date day;
    if (!(day_only || minutes || seconds) ||
        !civil(digits_at(text, 0, 4), digits_at(text, 5, 2), digits_at(text, 8, 2), day)) return false;
    if (day_only) { out = day; return true; }
    return clock(digits_at(text, 11, 2), digits_at(text, 14, 2), seconds ? digits_at(text, 17, 2) : 0, 0, day, out);
}

std::string date8(Date d) { return date_text(d, "%04d%02d%02d"); }

bool from_date8(const std::string& text, Value& out)
{
    if (text.size() != 8 && text.size() < 14) return false;
    for (char c : text) if (c < '0' || c > '9') return false;
    Date day;
    if (!civil(digits_at(text, 0, 4), digits_at(text, 4, 2), digits_at(text, 6, 2), day)) return false;
    if (text.size() == 8) { out = day; return true; }
    const int ms = text.size() >= 17 ? digits_at(text, 14, 3) : 0;
    return clock(digits_at(text, 8, 2), digits_at(text, 10, 2), digits_at(text, 12, 2), ms, day, out);
}

// ---- kinds and printing --------------------------------------------------------

std::string kind_of(const Value& v)
{
    switch (v.index()) {
    case 0: return "NULL";
    case 1: return message(Message::DotKindLogical);
    case 2: case 3: return message(Message::DotKindNumber);
    case 4: return message(Message::DotKindText);
    case 5: return message(Message::DotKindDate);
    case 6: return message(Message::DotKindDateTime);
    case 7: return message(Message::DotKindArray);
    default: return std::get<ObjectRef>(v)->title();
    }
}

std::string show(const Value& v)
{
    switch (v.index()) {
    case 0: return ".NULL.";
    case 1: return std::get<bool>(v) ? ".T." : ".F.";
    case 2: return exact_to_text(std::get<Exact>(v));
    case 3: {
        char text[400];
        std::snprintf(text, sizeof text, "%.10f", std::get<double>(v));
        std::string s = text;
        s.erase(s.find_last_not_of('0') + 1);
        if (s.back() == '.') s.pop_back();
        return s == "-0" ? "0" : s;
    }
    case 4: return std::get<std::string>(v);
    case 5: return date_text(std::get<Date>(v), "%04d-%02d-%02d");
    case 6: {
        const std::int64_t at = std::get<DateTime>(v).milliseconds;
        std::int64_t day = at / kDay, rest = at % kDay;
        if (rest < 0) { rest += kDay; --day; }
        char text[24];
        const int s = static_cast<int>(rest / 1000), ms = static_cast<int>(rest % 1000);
        std::snprintf(text, sizeof text, " %02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
        std::string out = date_text(Date{static_cast<std::int32_t>(day)}, "%04d-%02d-%02d") + text;
        if (ms) { std::snprintf(text, sizeof text, ".%03d", ms); out += text; }
        return out;
    }
    case 7: return "{array:" + std::to_string(std::get<ArrayRef>(v)->items.size()) + "}";
    default: return "{" + std::get<ObjectRef>(v)->title() + "}";
    }
}

void wrong_kind(const std::string& operation, const Value& v)
{
    raise(Message::DotType, {{"operation", operation}, {"kinds", kind_of(v)}});
}

void wrong_kind(const std::string& operation, const Value& a, const Value& b)
{
    raise(Message::DotType, {{"operation", operation},
                             {"kinds", message(Message::DotKindPair, {{"left", kind_of(a)}, {"right", kind_of(b)}})}});
}

// ---- arithmetic and comparison ---------------------------------------------------

double to_double(const Value& v)
{
    return std::holds_alternative<double>(v) ? std::get<double>(v) : exact_to_double(std::get<Exact>(v));
}

namespace {

// A date moved by a whole number of days.
Value moved(const Value& date, const Value& days, int direction, const char* sign)
{
    const double by = to_double(days) * direction;
    const double to = std::get<Date>(date).days + by;
    if (by != std::floor(by) || to < days_from_civil(1, 1, 1) || to > days_from_civil(9999, 12, 31))
        raise(Message::DotRange, {{"value", show(days)}, {"operation", sign}});
    return Date{static_cast<std::int32_t>(to)};
}

} // namespace

Value arithmetic(char sign, const Value& a, const Value& b)
{
    if (is_null(a) || is_null(b)) return {};
    const char name[] = {sign, 0};
    if (is_number(a) && is_number(b)) {
        const bool exact = std::holds_alternative<Exact>(a) && std::holds_alternative<Exact>(b);
        if (exact && sign != '/') {
            const Exact &x = std::get<Exact>(a), &y = std::get<Exact>(b);
            try {
                return sign == '+' ? exact_add(x, y) : sign == '-' ? exact_sub(x, y) : exact_mul(x, y);
            } catch (const ExactOverflow&) {
                raise(Message::DotNumberRange);
            }
        }
        const double x = to_double(a), y = to_double(b);
        if (sign == '/' && y == 0.0) raise(Message::DotDivideZero);
        const double r = sign == '+' ? x + y : sign == '-' ? x - y : sign == '*' ? x * y : x / y;
        if (!std::isfinite(r)) raise(Message::DotRange, {{"value", show(a)}, {"operation", name}});
        return r;
    }
    const bool da = std::holds_alternative<Date>(a), db = std::holds_alternative<Date>(b);
    if (sign == '+' && std::holds_alternative<std::string>(a) && std::holds_alternative<std::string>(b))
        return std::get<std::string>(a) + std::get<std::string>(b);
    if (da && is_number(b) && (sign == '+' || sign == '-')) return moved(a, b, sign == '+' ? 1 : -1, name);
    if (db && is_number(a) && sign == '+') return moved(b, a, 1, name);
    if (da && db && sign == '-') return number(static_cast<long long>(std::get<Date>(a).days) - std::get<Date>(b).days);
    wrong_kind(name, a, b);
}

Value negate(const Value& v)
{
    if (is_null(v)) return {};
    if (std::holds_alternative<double>(v)) return -std::get<double>(v);
    if (!is_number(v)) wrong_kind("-", v);
    return exact_negate(std::get<Exact>(v));
}

int compare_numbers(const Value& a, const Value& b)
{
    if (std::holds_alternative<Exact>(a) && std::holds_alternative<Exact>(b)) {
        try {
            const Exact d = exact_sub(std::get<Exact>(a), std::get<Exact>(b));
            return d.is_zero() ? 0 : d.negative ? -1 : 1;
        } catch (const ExactOverflow&) {   // too far apart for 38 digits, so doubles can tell
            const double x = to_double(a), y = to_double(b);
            return x < y ? -1 : x > y ? 1 : 0;
        }
    }
    const double x = to_double(a), y = to_double(b);
    return std::fabs(x - y) < 1e-9 ? 0 : x < y ? -1 : 1;
}

namespace {

bool same_kind(const Value& a, const Value& b)
{
    return a.index() == b.index() || (is_number(a) && is_number(b));
}

bool same_plain(const Value& a, const Value& b)   // one kind, not arrays
{
    switch (a.index()) {
    case 0: return true;
    case 1: return std::get<bool>(a) == std::get<bool>(b);
    case 2: case 3: return compare_numbers(a, b) == 0;
    case 4: return std::get<std::string>(a) == std::get<std::string>(b);
    case 5: return std::get<Date>(a).days == std::get<Date>(b).days;
    case 6: return std::get<DateTime>(a).milliseconds == std::get<DateTime>(b).milliseconds;
    default: return std::get<ObjectRef>(a) == std::get<ObjectRef>(b);
    }
}

bool same(const Value& left, const Value& right)
{
    if (!std::holds_alternative<ArrayRef>(left)) return same_plain(left, right);
    std::vector<std::pair<const Array*, const Array*>> todo{{std::get<ArrayRef>(left).get(), std::get<ArrayRef>(right).get()}};
    std::set<std::pair<const Array*, const Array*>> seen;
    while (!todo.empty()) {
        const auto pair = todo.back();
        todo.pop_back();
        if (pair.first == pair.second || !seen.insert(pair).second) continue;
        const auto &x = pair.first->items, &y = pair.second->items;
        if (x.size() != y.size()) return false;
        for (std::size_t i = 0; i < x.size(); ++i) {
            if (!same_kind(x[i], y[i])) return false;
            if (auto* inner = std::get_if<ArrayRef>(&x[i])) todo.emplace_back(inner->get(), std::get<ArrayRef>(y[i]).get());
            else if (!same_plain(x[i], y[i])) return false;
        }
    }
    return true;
}

} // namespace

Value compare(const std::string& sign, const Value& a, const Value& b)
{
    if (is_null(a) || is_null(b)) return {};
    if (!same_kind(a, b)) wrong_kind(sign, a, b);
    if (sign == "=") return same(a, b);
    if (sign == "<>" || sign == "!=") return !same(a, b);
    int order = 0;
    if (is_number(a)) order = compare_numbers(a, b);
    else if (auto* text = std::get_if<std::string>(&a)) order = text->compare(std::get<std::string>(b));
    else if (auto* day = std::get_if<Date>(&a)) order = day->days - std::get<Date>(b).days;
    else if (auto* at = std::get_if<DateTime>(&a)) {
        const auto other = std::get<DateTime>(b).milliseconds;
        order = at->milliseconds < other ? -1 : at->milliseconds > other ? 1 : 0;
    } else wrong_kind(sign, a, b);
    return sign == "<" ? order < 0 : sign == "<=" ? order <= 0 : sign == ">" ? order > 0 : order >= 0;
}

Value logical(const std::string& word, const Value& v)
{
    if (!is_null(v) && !std::holds_alternative<bool>(v)) wrong_kind(word, v);
    return v;
}

// ---- arrays ------------------------------------------------------------------------

std::size_t position(const Value& index, std::size_t size)
{
    const double at = is_number(index) ? to_double(index) : 0.5;
    if (at != std::floor(at)) raise(Message::ArrayIndexType, {{"index", show(index)}});
    if (at < 1 || at > static_cast<double>(size))
        raise(Message::ArrayIndexRange, {{"index", show(index)}, {"length", std::to_string(size)}});
    return static_cast<std::size_t>(at) - 1;
}

Value& element(const Value& array, const Value& index)
{
    auto* a = std::get_if<ArrayRef>(&array);
    if (!a) raise(Message::ArrayExpected, {{"target", kind_of(array)}});
    return (*a)->items[position(index, (*a)->items.size())];
}

void store(const Value& array, const Value& index, Value v)
{
    Value& place = element(array, index);
    if (auto* inner = std::get_if<ArrayRef>(&v)) {
        const Array* owner = std::get<ArrayRef>(array).get();
        std::vector<const Array*> todo{inner->get()};
        std::set<const Array*> seen;
        while (!todo.empty()) {
            const Array* a = todo.back();
            todo.pop_back();
            if (a == owner) raise(Message::ArrayCycle, {{"target", show(array)}});
            if (!seen.insert(a).second) continue;
            for (const Value& item : a->items)
                if (auto* next = std::get_if<ArrayRef>(&item)) todo.push_back(next->get());
        }
    }
    place = std::move(v);
}

} // namespace dottalk::dot
