// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: DESCRIBE FUNCTION (an expression function's arguments and result)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// src/cli/describe_function.cpp
#include "cli/describe_function.hpp"

#include <algorithm>
#include <cctype>
#include <vector>

#include "cli/command_output.hpp"
#include "cli/expr/fn_custom.hpp"
#include "cli/expr/function_catalog.hpp"
#include "cli/expr/function_signature.hpp"
#include "cli/field_display.hpp"

using nlohmann::ordered_json;

namespace cli::describefn {
namespace {

std::string upcopy(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

const char* type_word(char t)
{
    switch (t) {
        case 'C': return "text";
        case 'N': return "number";
        case 'D': return "date";
        case 'T': return "date-time";
        case 'L': return "logical";
        case 'W': return "bytes";
        case 'X': return "any";
        case 'A': return "the first argument's type";
        default:  return "not known";
    }
}

std::string pad(std::string s, std::size_t w)
{
    if (s.size() < w) s.append(w - s.size(), ' ');
    return s;
}

} // namespace

bool describe_function(const std::string& asked, ordered_json& doc, std::string& err)
{
    using namespace dottalk::expr;
    std::string name = upcopy(asked);
    if (name.size() > 2 && name.compare(name.size() - 2, 2, "()") == 0) name.resize(name.size() - 2);

    const FunctionDoc* fd = get_function_doc(name);
    const FunctionSignature* sig = find_function_signature(name);
    const CustomFnEntry* custom = (!fd && !sig) ? find_custom_fn(name) : nullptr;
    if (!fd && !sig && !custom) {
        err = "no function named '" + asked + "'.";
        return false;
    }

    int lo = 0, hi = 0;
    if (custom) { lo = custom->minArgs; hi = custom->maxArgs; }
    else        { (void)function_arg_counts(name, lo, hi); }

    doc = ordered_json::object();
    doc["describe"] = cli::fielddisp::kContract;
    ordered_json object = {{"kind", "function"}, {"name", name}};
    object["category"] = fd ? ordered_json(to_string(fd->category)) : ordered_json(nullptr);
    object["source"]   = custom ? "deffn" : function_is_callable(name) ? "builtin" : "catalog";
    object["callable"] = custom || function_is_callable(name);
    if (fd && fd->name != name) object["alias_of"] = fd->name;
    if (fd && fd->name == name && !fd->aliases.empty()) object["aliases"] = fd->aliases;
    doc["object"] = std::move(object);

    ordered_json args = ordered_json::array();
    if (sig) {
        int n = 0;
        for (const auto& a : sig->args) {
            args.push_back(ordered_json{{"ordinal", ++n}, {"name", a.name}, {"type", std::string(1, a.type)},
                                        {"required", a.required}, {"repeats", a.repeats},
                                        {"field_name_only", a.field_only}});
        }
    }
    doc["arg_count"] = ordered_json{{"min", lo}, {"max", hi < 0 ? ordered_json(nullptr) : ordered_json(hi)}};
    doc["arguments"] = std::move(args);

    ordered_json result;
    if (sig) {
        result["type"] = std::string(1, sig->result);
        // A fixed width is the answer; any other rule needs the arguments.
        result["display_width"] = ordered_json{
            {"value", sig->rule == WidthRule::Fixed || sig->rule == WidthRule::Number
                          ? ordered_json(*result_width(*sig, {})) : ordered_json(nullptr)},
            {"rule", width_rule_text(*sig)},
            {"prov", width_rule_provenance(*sig)}};
        doc["result"] = std::move(result);
        doc["deterministic"] = sig->deterministic;
    } else {
        result["type"] = nullptr;
        result["display_width"] = ordered_json{{"value", nullptr}, {"rule", "not declared"}, {"prov", "none"}};
        doc["result"] = std::move(result);
        doc["deterministic"] = nullptr;
    }

    doc["summary"]  = fd ? fd->summary : std::string();
    doc["syntax"]   = fd ? ordered_json(fd->syntax)   : ordered_json::array();
    doc["examples"] = fd ? ordered_json(fd->examples) : ordered_json::array();
    doc["notes"]    = fd ? ordered_json(fd->notes)    : ordered_json::array();
    doc["warnings"] = fd ? ordered_json(fd->warnings) : ordered_json::array();
    // The counts above are the engine's. Where the catalog's text promises a
    // different number, say so instead of letting its syntax lines mislead.
    if (fd && function_is_callable(name) &&
        (static_cast<int>(fd->min_args) != lo || static_cast<int>(fd->max_args) != hi))
        doc["warnings"].push_back("the catalog documents " + std::to_string(fd->min_args) + " to " +
                                  std::to_string(fd->max_args) + " arguments; the engine accepts " +
                                  (lo == hi ? std::to_string(lo) : std::to_string(lo) + " to " + std::to_string(hi)));
    return true;
}

void print_function_text(const ordered_json& doc)
{
    const auto& o = doc["object"];
    const auto line = [](const std::string& s) { cli::cmdout::print_line(s); };

    line("DESCRIBE FUNCTION " + o["name"].get<std::string>() + "  (" + doc["describe"].get<std::string>() + ")");
    std::string counts = std::to_string(doc["arg_count"]["min"].get<int>());
    if (doc["arg_count"]["max"].is_null()) counts += " or more";
    else if (doc["arg_count"]["max"] != doc["arg_count"]["min"])
        counts += " to " + std::to_string(doc["arg_count"]["max"].get<int>());
    line("  kind: function  category: " + (o["category"].is_null() ? std::string("-") : o["category"].get<std::string>()) +
         "  source: " + o["source"].get<std::string>() + "  arguments: " + counts);
    if (o.contains("alias_of")) line("  another name for: " + o["alias_of"].get<std::string>());
    if (!o["callable"].get<bool>()) line("  not callable: the catalog documents it, but no expression can run it yet");

    const auto& args = doc["arguments"];
    if (!args.empty()) {
        std::size_t w = 8;   // "ARGUMENT"
        for (const auto& a : args) w = std::max(w, a["name"].get<std::string>().size());
        line("     #  " + pad("ARGUMENT", w) + "  TYPE       REQUIRED");
        for (const auto& a : args) {
            const std::string n = std::to_string(a["ordinal"].get<int>());
            const char t = a["type"].get<std::string>()[0];
            std::string l = "  " + std::string(n.size() < 4 ? 4 - n.size() : 0, ' ') + n + "  " +
                            pad(a["name"].get<std::string>(), w) + "  " + pad(type_word(t), 9) + "  " +
                            (a["required"].get<bool>() ? "yes" : "no");
            if (a["repeats"].get<bool>())         l += "  [may repeat]";
            if (a["field_name_only"].get<bool>()) l += "  [a field name, not evaluated]";
            line(l);
        }
    } else if (o["source"] == "deffn") {
        line("  defined in this session with DEFFN; its types are not declared");
    }

    const auto& r = doc["result"];
    line("  result: " + std::string(r["type"].is_null() ? "not declared" : type_word(r["type"].get<std::string>()[0])) +
         "  width: " + r["display_width"]["rule"].get<std::string>() + "  (" +
         r["display_width"]["prov"].get<std::string>() + ")");
    if (doc["deterministic"].is_boolean() && !doc["deterministic"].get<bool>())
        line("  the answer can change between calls with the same arguments");
    if (!doc["summary"].get<std::string>().empty()) line("  summary: " + doc["summary"].get<std::string>());
    for (const auto& [key, label] : std::vector<std::pair<const char*, const char*>>{
             {"syntax", "syntax: "}, {"examples", "example: "}, {"notes", "note: "}, {"warnings", "warning: "}})
        for (const auto& v : doc[key]) line("  " + std::string(label) + v.get<std::string>());
}

} // namespace cli::describefn
