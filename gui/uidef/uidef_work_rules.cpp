// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what a table of work forms means and what is wrong with one, with no toolkit in it
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_work_rules.cpp -- see uidef_work.hpp.
#include "uidef_work.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>

#include "uidef_rows.hpp"
#include "uidef_words.hpp"

namespace uidef::work {
namespace {

std::string in_case(std::string s, int (*to)(int)) {
    for (char& c : s) c = static_cast<char>(to(static_cast<unsigned char>(c)));
    return s;
}
std::string upper(const std::string& s) { return in_case(s, std::toupper); }
std::string lower(const std::string& s) { return in_case(s, std::tolower); }

} // namespace

Forms read(const std::string& path, const std::function<bool(const std::string&)>& has_view) {
    Forms out;
    auto found = uidef::rows::read(path, "table of work forms",
        {"form_id", "ordinal", "field", "caption", "kind", "choices", "take", "preset", "needed", "help"});
    out.error = found.error;
    if (!out.error.empty()) return out;
    std::stable_sort(found.rows.begin(), found.rows.end(), [](const auto& a, const auto& b) {
        return std::strtol(a.at("ordinal").c_str(), nullptr, 10) < std::strtol(b.at("ordinal").c_str(), nullptr, 10); });
    for (const auto& r : found.rows)
        if (r.at("field").empty()) {
            const std::string id = upper(r.at("form_id"));
            if (id.empty()) { out.problems.push_back("A row has no Form_ID, so it is left out."); continue; }
            Form f{id, r.at("caption"), r.at("help"), r.at("preset"), {}};
            if (f.title.empty()) f.title = id;
            if (f.button.empty()) f.button = uidef::words::tr("Do it");
            if (!out.all.emplace(id, std::move(f)).second) out.problems.push_back("There are two forms " + id + "; the second is left out.");
        }
    static const std::set<std::string> kKinds = {"choice", "text", "number", "date", "check", "secret"};
    for (const auto& r : found.rows) {
        if (r.at("field").empty()) continue;
        const std::string id = upper(r.at("form_id")), named = id + ", " + r.at("field") + ": ";
        const auto form = out.all.find(id);
        if (form == out.all.end()) { out.problems.push_back(named + "there is no row for the form itself, with Field empty."); continue; }
        Field f{upper(r.at("field")), r.at("caption"), lower(r.at("kind")), r.at("choices"), upper(r.at("take")), r.at("preset"), r.at("help"),
                upper(r.at("needed")) == "Y"};
        if (f.caption.empty()) f.caption = f.name;
        if (f.name.find_first_of("= \t") != std::string::npos) { out.problems.push_back(named + "a field's name has no blank or = in it."); continue; }
        if (f.name == "FORM" || f.name == "TRY" || f.name == "DBF" || f.name == "LMDB") { out.problems.push_back(named + "the app uses that name itself."); continue; }
        if (!kKinds.count(f.kind)) { out.problems.push_back(named + "Kind must be choice, text, number, date, check or secret, not \"" + f.kind + "\"."); continue; }
        if (f.kind == "choice" && (f.choices.empty() || (has_view && !has_view(f.choices)))) {
            out.problems.push_back(named + (f.choices.empty() ? "a choice needs a View in Choices." : "the screens have no View " + f.choices + "."));
            continue;
        }
        form->second.fields.push_back(std::move(f));
    }
    return out;
}

void Forms::say(const std::function<std::string(const std::string&)>& say) {
    const auto one = [&](std::string& s) { if (!s.empty()) s = say(s); };
    for (auto& [id, f] : all) {
        if (f.title != id) one(f.title);
        if (f.button != uidef::words::tr("Do it")) one(f.button);
        one(f.about);
        for (Field& b : f.fields) { if (b.caption != b.name) one(b.caption); one(b.help); }
    }
}

std::string refuse(const Forms& forms, const std::string& target) {
    if (!forms.error.empty()) return forms.error;
    return forms.all.count(upper(target)) ? std::string() : "there is no work form \"" + target + "\".";
}

} // namespace uidef::work
