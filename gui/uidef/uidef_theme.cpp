// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what a row of HOUSE_Themes means to a desktop app
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental
#include "uidef_theme.hpp"

#include <algorithm>
#include <cctype>

#include "uidef_rows.hpp"

namespace uidef::theme {
namespace {

const char* const kParts[] = {"Paper", "Header", "Stripe", "Tab", "Selected", "Selected_Text", "Background",
                              "Text", "Soft_Text", "Border", "Grid_Line", "Button", "Button_Text"};

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool is_color(const std::string& s) {
    return s.size() == 7 && s[0] == '#' &&
           std::all_of(s.begin() + 1, s.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}

} // namespace

Theme read(const std::string& path, const std::string& id) {
    Theme out;
    if (id.empty()) return out;
    const auto found = uidef::rows::read(path, "table of themes", {"theme_id"});
    if (!found.error.empty()) { out.problems.push_back(found.error); return out; }
    const auto at = std::find_if(found.rows.begin(), found.rows.end(),
                                 [&](const auto& r) { return lower(r.at("theme_id")) == lower(id); });
    if (at == found.rows.end()) { out.problems.push_back("There is no theme \"" + id + "\" in " + path + "."); return out; }
    const auto text = [&](const std::string& column) {
        const auto it = at->find(lower(column));
        return it == at->end() ? std::string() : it->second;
    };
    const std::string name = text("Theme_ID");
    for (const char* part : kParts) for (const char* end : {"_Light", "_Dark"}) {
        const std::string column = std::string(part) + end, value = text(column);
        if (is_color(value)) out.colors[column] = value;
        else out.problems.push_back("Theme " + name + ": " + column + " must be a color such as #1d5c3a, not \"" + value + "\".");
    }
    const std::string stripe = text("Stripe_Rows");
    if (stripe.size() == 1 && stripe[0] >= '0' && stripe[0] <= '3') out.stripe = stripe[0] - '0';
    else out.problems.push_back("Theme " + name + ": Stripe_Rows must be 0, 1, 2 or 3, not \"" + stripe + "\".");
    if (!out.problems.empty()) return out;
    out.id = name;
    out.title = text("Title").empty() ? name : text("Title");
    return out;
}

std::vector<std::pair<std::string, std::string>> all(const std::string& path) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& r : uidef::rows::read(path, "table of themes", {"theme_id", "title"}).rows)
        if (!r.at("theme_id").empty()) out.emplace_back(r.at("theme_id"), r.at("title").empty() ? r.at("theme_id") : r.at("title"));
    return out;
}

} // namespace uidef::theme
