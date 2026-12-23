// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: DESCRIBE COMMAND (the forms a command accepts, from its usage contract)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// src/cli/describe_command.cpp
#include "cli/describe_command.hpp"

#include <vector>

#include "cli/command_output.hpp"
#include "cli/field_display.hpp"
#include "cli/help_contract_rows.hpp"
#include "cli/usage_line.hpp"

using nlohmann::ordered_json;

namespace cli::describecmd {
namespace {

ordered_json parts_json(const std::vector<usageline::Part>& parts)
{
    using Kind = usageline::Part::Kind;
    ordered_json out = ordered_json::array();
    for (const auto& p : parts) {
        if (p.kind == Kind::Word)
            out.push_back(ordered_json{{"word", p.word}});
        else if (p.kind == Kind::Argument)
            out.push_back(ordered_json{{"argument", p.argument + 1}});
        else
            out.push_back(ordered_json{{"optional", parts_json(p.parts)}, {"repeats", p.repeats}});
    }
    return out;
}

ordered_json form_json(int ordinal, const usageline::Form& f)
{
    ordered_json args = ordered_json::array();
    int n = 0;
    for (const auto& a : f.arguments) {
        // DESCRIBE FUNCTION's argument keys, plus the allowed values. A contract
        // does not declare types, so the type is null rather than a guess.
        args.push_back(ordered_json{{"ordinal", ++n}, {"name", a.name}, {"type", nullptr},
                                    {"required", a.required}, {"repeats", a.repeats},
                                    {"choices", a.choices}});
    }
    ordered_json out{{"ordinal", ordinal}, {"line", f.line}, {"readable", f.readable}};
    out["why_not"]   = f.readable ? ordered_json(nullptr) : ordered_json(f.why);
    out["parts"]     = parts_json(f.parts);
    out["arguments"] = std::move(args);
    return out;
}

} // namespace

bool describe_command(const std::string& asked, ordered_json& doc, std::string& err, std::string* store_built)
{
    cmdhelp::Contract contract;
    if (!cmdhelp::read_contract(asked, contract, err)) return false;

    if (store_built) *store_built = contract.store_built;

    std::vector<std::string> names{contract.command};
    ordered_json aliases = ordered_json::array();
    for (const auto& r : contract.rows) {
        if (r.role != "USAGE_CONTRACT_ALIAS") continue;
        names.push_back(r.text);
        aliases.push_back(r.text);
    }

    ordered_json effect = nullptr, mutates = nullptr, state_report = nullptr;
    ordered_json syntax = ordered_json::array(), forms = ordered_json::array(),
                 examples = ordered_json::array(), notes = ordered_json::array(),
                 related = ordered_json::array(), warnings = ordered_json::array();
    std::string summary;
    int ordinal = 0, unreadable = 0;
    for (const auto& r : contract.rows) {
        if (r.role == "USAGE_CONTRACT") {
            const auto f = usageline::read_usage_line(r.text, names);
            if (!f.readable) ++unreadable;
            forms.push_back(form_json(++ordinal, f));
        }
        else if (r.role == "USAGE_CONTRACT_SUMMARY") summary += (summary.empty() ? "" : " ") + r.text;
        else if (r.role == "USAGE_CONTRACT_EFFECT")  effect = r.text;
        else if (r.role == "USAGE_CONTRACT_MUTATES") mutates = r.text;
        else if (r.role == "USAGE_CONTRACT_STATE_REPORT") state_report = r.text;
        else if (r.role == "USAGE_CONTRACT_SYNTAX")  syntax.push_back(r.text);
        else if (r.role == "USAGE_CONTRACT_EXAMPLE") examples.push_back(r.text);
        else if (r.role == "USAGE_CONTRACT_NOTE")    notes.push_back(r.text);
        else if (r.role == "USAGE_CONTRACT_RELATED") related.push_back(r.text);
    }
    if (effect.is_null() && mutates.is_null())
        warnings.push_back("what this command changes is not in the HELP store; run CMDHELP BUILD if its contract says");

    doc = ordered_json::object();
    doc["describe"] = cli::fielddisp::kContract;
    ordered_json object = {{"kind", "command"}, {"name", contract.command}, {"catalog", contract.catalog}};
    if (!aliases.empty()) object["aliases"] = std::move(aliases);
    doc["object"]     = std::move(object);
    doc["effect"]     = std::move(effect);
    doc["mutates"]    = std::move(mutates);
    doc["state_report"] = std::move(state_report);
    doc["form_count"] = ordered_json{{"all", ordinal}, {"readable", ordinal - unreadable}};
    doc["forms"]      = std::move(forms);
    doc["summary"]    = std::move(summary);
    doc["syntax"]     = std::move(syntax);
    doc["examples"]   = std::move(examples);
    doc["notes"]      = std::move(notes);
    doc["related"]    = std::move(related);
    doc["warnings"]   = std::move(warnings);
    return true;
}

void print_command_text(const ordered_json& doc)
{
    const auto line = [](const std::string& s) { cli::cmdout::print_line(s); };
    const auto text = [](const ordered_json& v) {
        return v.is_null() ? std::string("not known") : v.get<std::string>();
    };
    const auto& o = doc["object"];
    const auto& n = doc["form_count"];

    line("DESCRIBE COMMAND " + o["name"].get<std::string>() + "  (" + doc["describe"].get<std::string>() + ")");
    line("  kind: command  catalog: " + o["catalog"].get<std::string>() + "  forms: " +
         std::to_string(n["all"].get<int>()) + "  readable: " + std::to_string(n["readable"].get<int>()));
    if (o.contains("aliases")) {
        std::string l = "  other names:";
        for (const auto& a : o["aliases"]) l += " " + a.get<std::string>();
        line(l);
    }
    line("  effect: " + text(doc["effect"]) + "  changes: " + text(doc["mutates"]));
    if (!doc["state_report"].is_null()) line("  state report: " + text(doc["state_report"]));
    if (!doc["forms"].empty()) line("     #  FORM");
    for (const auto& f : doc["forms"]) {
        const std::string num = std::to_string(f["ordinal"].get<int>());
        line("  " + std::string(num.size() < 4 ? 4 - num.size() : 0, ' ') + num + "  " + f["line"].get<std::string>());
        if (!f["readable"].get<bool>()) {
            line("        not read as a form: " + f["why_not"].get<std::string>());
            continue;
        }
        std::string blanks;
        for (const auto& a : f["arguments"]) {
            blanks += (blanks.empty() ? "" : ", ") + a["name"].get<std::string>();
            std::string about;
            if (!a["choices"].empty())     about = "pick one";
            if (!a["required"].get<bool>()) about += (about.empty() ? "" : ", ") + std::string("optional");
            if (a["repeats"].get<bool>())   about += (about.empty() ? "" : ", ") + std::string("may repeat");
            if (!about.empty()) blanks += " (" + about + ")";
        }
        if (!blanks.empty()) line("        blanks: " + blanks);
    }
    if (!doc["summary"].get<std::string>().empty()) line("  summary: " + doc["summary"].get<std::string>());
    for (const auto& [key, label] : std::vector<std::pair<const char*, const char*>>{
             {"syntax", "syntax: "}, {"examples", "example: "}, {"notes", "note: "},
             {"related", "related: "}, {"warnings", "warning: "}})
        for (const auto& v : doc[key]) line("  " + std::string(label) + v.get<std::string>());
}

} // namespace cli::describecmd
