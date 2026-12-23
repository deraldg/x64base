// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: the TupTalk page's model: a command's forms from DESCRIBE COMMAND, the line they build, the state report as a grid
// project: project.x64base.gui
// lane: self-describing-objects
// owner: member.derald
// status: candidate
#include "workbench_command_panel.hpp"
#include "cli/cli_comment.hpp"
#include "cli/null_display.hpp"
#include <algorithm>
#include <cctype>

namespace dottalk::workbench {
namespace {
using nlohmann::ordered_json;

std::string text_of(const ordered_json& object, const char* key) {
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}
bool blank(const std::string& s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isspace(c) != 0; });
}
// Words and nested options only: the group is switched on or off as a whole.
bool words_only(const ordered_json& parts) {
    return std::none_of(parts.begin(), parts.end(), [](const auto& p) { return p.contains("argument"); });
}
std::string own_words(const ordered_json& parts) {
    std::string out;
    for (const auto& p : parts)
        if (p.contains("word")) out += (out.empty() ? "" : " ") + p["word"].get<std::string>();
    return out;
}
void collect_inputs(const ordered_json& parts, const ordered_json& arguments, std::vector<PanelInput>& out) {
    for (const auto& p : parts) {
        if (p.contains("argument")) {
            const auto& a = arguments.at(p["argument"].get<std::size_t>() - 1);
            PanelInput in;
            in.label = a["name"].get<std::string>();
            in.choices = a["choices"].get<std::vector<std::string>>();
            in.required = a["required"].get<bool>();
            in.repeats = a["repeats"].get<bool>();
            out.push_back(std::move(in));
        } else if (p.contains("optional")) {
            const auto& inner = p["optional"];
            if (words_only(inner)) {
                PanelInput in;
                in.label = own_words(inner);
                in.is_switch = true;
                out.push_back(std::move(in));
            }
            collect_inputs(inner, arguments, out);
        }
    }
}
struct Builder {
    const PanelForm& form;
    const std::vector<std::string>& values;
    std::size_t next{};     // the input the next blank or switch reads
    std::string why;

    static std::size_t count(const ordered_json& parts) {
        std::size_t n = 0;
        for (const auto& p : parts) {
            if (p.contains("argument")) ++n;
            else if (p.contains("optional")) n += (words_only(p["optional"]) ? 1 : 0) + count(p["optional"]);
        }
        return n;
    }
    void add(std::string& line, const std::string& text) const { line += (line.empty() ? "" : " ") + text; }
    std::string group(const ordered_json& parts) {
        std::string line;
        for (const auto& p : parts) {
            if (p.contains("word")) { add(line, p["word"].get<std::string>()); continue; }
            if (p.contains("argument")) {
                const auto& in = form.inputs[next];
                const auto& value = values[next++];
                if (blank(value)) {
                    if (why.empty()) why = (in.choices.empty() ? "Fill in " : "Pick ") + in.label + ".";
                } else if (!in.choices.empty() && std::find(in.choices.begin(), in.choices.end(), value) == in.choices.end()) {
                    if (why.empty()) why = in.label + " takes one of its listed values.";
                } else if (value.find_first_of("\r\n") != std::string::npos || value.find('\0') != std::string::npos) {
                    if (why.empty()) why = in.label + " takes one line.";
                } else add(line, value);
                continue;
            }
            // An option is in the line when anything inside it is filled in.
            const auto& inner = p["optional"];
            const auto used = count(inner) + (words_only(inner) ? 1 : 0);
            const bool on = std::any_of(values.begin() + static_cast<std::ptrdiff_t>(next),
                                        values.begin() + static_cast<std::ptrdiff_t>(next + used),
                                        [](const auto& v) { return !blank(v); });
            if (!on) { next += used; continue; }
            if (words_only(inner)) ++next;
            add(line, group(inner));
        }
        return line;
    }
};
}

const std::vector<std::string>& panel_commands() {
    static const std::vector<std::string> commands{"TUPTALK", "TUPVALIDATE", "TUPEXPORT"};
    return commands;
}

PanelCommand read_panel_command(const ordered_json& described, const std::string& store_built) {
    PanelCommand out;
    out.store_built = store_built;
    try {
        out.name = described.at("object").at("name").get<std::string>();
        out.summary = text_of(described, "summary");
        out.notes = described.at("notes").get<std::vector<std::string>>();
        const auto changes = text_of(described, "mutates");
        out.changes = changes.empty() ? "The HELP store does not say what this command changes." :
            changes == "none" ? "This command changes nothing." : "Can change: " + changes;
        for (const auto& f : described.at("forms")) {
            PanelForm form;
            form.line = f.at("line").get<std::string>();
            form.readable = f.at("readable").get<bool>();
            form.why_not = text_of(f, "why_not");
            form.parts = f.at("parts");
            collect_inputs(form.parts, f.at("arguments"), form.inputs);
            out.forms.push_back(std::move(form));
        }
        // The page runs the report without being asked, so it has to be one of
        // the command's own lines, with nothing to fill in.
        const auto report = text_of(described, "state_report");
        if (!report.empty()) {
            const auto own = std::find_if(out.forms.begin(), out.forms.end(), [&](const PanelForm& f) {
                return f.readable && f.inputs.empty() && f.line == report; });
            if (own != out.forms.end()) out.state_report = report;
            else out.warning = "Its state report is not one of its own usage lines, so it is not run: " + report;
        }
    } catch (const std::exception& e) { out.error = std::string("The command's description could not be read: ") + e.what(); }
    return out;
}

bool build_command_line(const PanelForm& form, const std::vector<std::string>& values, std::string& line, std::string& why) {
    line.clear(); why.clear();
    if (!form.readable) { why = "Not read as a form: " + form.why_not + "."; return false; }
    if (values.size() != form.inputs.size()) { why = "The blanks do not match this form."; return false; }
    Builder builder{form, values, 0, {}};
    line = builder.group(form.parts);
    why = builder.why;
    if (why.empty()) {
        // && and // outside quotes start a comment, so the engine would drop the
        // rest of a line that is shown whole.
        std::string whole = line;
        while (!whole.empty() && std::isspace(static_cast<unsigned char>(whole.back()))) whole.pop_back();
        if (cliutil::strip_inline_comments(line) != whole)
            why = "&& or // starts a comment; put that value in quotes.";
    }
    return why.empty();
}

PanelReport read_panel_report(const std::string& text) {
    PanelReport out;
    const auto doc = ordered_json::parse(text, nullptr, false);
    if (!doc.is_object() || !doc.contains("entries") || !doc["entries"].is_array()) {
        out.error = "The state report is not a list this page can read.";
        return out;
    }
    for (const auto& entry : doc["entries"])
        for (const auto& [key, value] : entry.items())
            if (std::find(out.columns.begin(), out.columns.end(), key) == out.columns.end()) out.columns.push_back(key);
    for (const auto& entry : doc["entries"]) {
        std::vector<std::string> row;
        for (const auto& key : out.columns) {
            const auto it = entry.find(key);
            if (it == entry.end()) row.emplace_back();
            else if (it->is_string()) row.push_back(it->get<std::string>());
            // `raw` is the value itself, so a null there is a NULL. Any other
            // null says there is nothing to report.
            else if (it->is_null()) row.push_back(key == "raw" ? cli::nulldisp::kMarker : "");
            else row.push_back(it->dump());
        }
        out.rows.push_back(std::move(row));
    }
    out.note = std::to_string(out.rows.size()) + (out.rows.size() == 1 ? " entry" : " entries");
    std::string counts;
    if (const auto it = doc.find("entry_count"); it != doc.end() && it->is_object())
        for (const auto& [key, value] : it->items())
            if (key != "all" && value != 0) counts += (counts.empty() ? "" : ", ") + value.dump() + " " + key;
    if (!counts.empty()) out.note += ": " + counts;
    return out;
}
}
