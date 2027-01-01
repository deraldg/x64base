// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: the values of a Dot program, their arithmetic and comparison
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Rules DL14 to DL32 of docs/maintenance/lanes/dot_language/DOT_LANGUAGE_REFERENCE_V1.md
#pragma once

#include "cli/expr/exact_decimal.hpp"
#include "help/helpdata_messages.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace dottalk::dot {

using Message = dottalk::helpdata::MessageId;
using Vars = std::unordered_map<std::string, std::string>;

// One error of a Dot program. `line` is 0 until the line is known.
struct Error {
    std::string code;
    std::string text;
    int line = 0;
    std::string file = {};   // empty until the file is known
};

Error make_error(Message id, const Vars& vars = {}, int line = 0);
[[noreturn]] void raise(Message id, const Vars& vars = {}, int line = 0);
std::string message(Message id, const Vars& vars = {});

struct Date { std::int32_t days = 0; };            // since 1970-01-01
struct DateTime { std::int64_t milliseconds = 0; };   // since 1970-01-01 00:00

struct Array;
class Object;
using ArrayRef = std::shared_ptr<Array>;
using ObjectRef = std::shared_ptr<Object>;
using Exact = dottalk::expr::ExactDecimal;

// The first alternative is NULL.
using Value = std::variant<std::monostate, bool, Exact, double, std::string, Date, DateTime, ArrayRef, ObjectRef>;

struct Array {
    std::vector<Value> items;
    Array() = default;
    explicit Array(std::vector<Value> v) : items(std::move(v)) {}
    Array(const Array&) = delete;
    Array& operator=(const Array&) = delete;
    ~Array();
};

class Object {
public:
    virtual ~Object() = default;
    virtual std::string title() const = 0;
    virtual Value get(const std::string& name) const;
    virtual Value call(const std::string& name, const std::vector<Value>& args);
    void put(const std::string& name);   // refuses: nothing in this build can be changed
    // What FOR EACH goes through. item() is false after the last one.
    virtual bool is_list() const { return false; }
    virtual bool item(std::size_t, Value&) const { return false; }
    // Moves the values it holds to `out`, when it goes away.
    virtual void hand_over(std::vector<Value>&) {}
};

// Lets go of values without recursion, however deep arrays and objects are nested.
void let_go(std::vector<Value> values);

inline bool is_null(const Value& v) { return v.index() == 0; }
inline bool is_number(const Value& v) { return std::holds_alternative<Exact>(v) || std::holds_alternative<double>(v); }
Value number(long long v);

std::string kind_of(const Value& v);               // in the user's language
std::string show(const Value& v);                  // what ? prints
[[noreturn]] void wrong_kind(const std::string& operation, const Value& v);
[[noreturn]] void wrong_kind(const std::string& operation, const Value& a, const Value& b);

double to_double(const Value& number);
bool parse_date(const std::string& text, Value& out);     // "2027-01-31" or "2027-01-31 14:30[:00]"
std::string date8(Date d);
bool from_date8(const std::string& digits, Value& out);   // 8 digits, or 14 and more for a date-time

Value arithmetic(char sign, const Value& a, const Value& b);
Value negate(const Value& v);
Value compare(const std::string& sign, const Value& a, const Value& b);
int compare_numbers(const Value& a, const Value& b);      // -1, 0, 1 (DL16)
// The logical in v, or NULL. Any other kind is an error.
Value logical(const std::string& word, const Value& v);
inline bool is_true(const Value& v) { return std::holds_alternative<bool>(v) && std::get<bool>(v); }

std::size_t position(const Value& index, std::size_t size);   // from 0; `index` counts from 1
Value& element(const Value& array, const Value& index);
void store(const Value& array, const Value& index, Value v);

} // namespace dottalk::dot
