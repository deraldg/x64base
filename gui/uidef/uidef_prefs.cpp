// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what a row of HOUSE_Prefs means to a desktop app
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental
#include "uidef_prefs.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>

namespace uidef::prefs {
namespace {

// What the program can set, and the values each one can have. gui/web/lib/prefs.js has the same list.
const std::map<std::string, std::set<std::string>>& known() {
    static const std::map<std::string, std::set<std::string>> all = {
        {"TEXT_SIZE", {}}, {"THEME", {}}, {"LIGHT", {"light", "dark"}}, {"GRID_LINES", {"on"}},
        {"ROW_SELECTOR", {"left", "right", "both", "none"}}, {"REGION", {}}, {"TIME_ZONE", {}}, {"LANGUAGE", {}},
        {"DATE_FORMAT", {"AMERICAN", "ANSI", "BRITISH", "FRENCH", "GERMAN", "ITALIAN", "JAPAN", "TAIWAN", "USA", "MDY", "DMY", "YMD"}},
    };
    return all;
}

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t");
    return b == std::string::npos ? std::string() : s.substr(b, s.find_last_not_of(" \t") - b + 1);
}

std::string cased(std::string s, int (*to)(int)) {
    for (char& c : s) c = static_cast<char>(to(static_cast<unsigned char>(c)));
    return s;
}

// "light=Light; dark=Dark" to its pairs; the first value that is not in `values`, or a part with no "=", goes to `wrong`.
std::vector<std::pair<std::string, std::string>> pairs(const std::string& text, const std::set<std::string>& values, std::string& wrong) {
    std::vector<std::pair<std::string, std::string>> out;
    for (std::size_t at = 0; at <= text.size();) {
        const auto end = std::min(text.find(';', at), text.size());
        const std::string part = trim(text.substr(at, end - at));
        at = end + 1;
        if (part.empty()) continue;
        const auto is = part.find('=');
        const std::string value = trim(part.substr(0, is)), words = is == std::string::npos ? "" : trim(part.substr(is + 1));
        if (words.empty() || !values.count(value)) { if (wrong.empty()) wrong = part; }
        else out.emplace_back(value, words);
    }
    return out;
}

} // namespace

Table read(const std::string& path, const std::vector<std::string>& pieces) {
    auto found = uidef::rows::read(path, "table of preferences", {"pref_id", "ordinal", "caption", "unset", "choices", "piece", "message"});
    if (found.error.empty()) return plan(std::move(found.rows), pieces);
    Table out;
    out.error = found.error;
    return out;
}

Table plan(std::vector<uidef::rows::Row> rows, const std::vector<std::string>& pieces) {
    Table out;
    std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {
        return std::atoi(a.at("ordinal").c_str()) < std::atoi(b.at("ordinal").c_str());
    });
    std::set<std::string> seen;
    for (const auto& r : rows) {
        const std::string piece = cased(r.at("piece"), std::tolower);
        if (!piece.empty() && std::none_of(pieces.begin(), pieces.end(), [&](const auto& p) { return cased(p, std::tolower) == piece; })) continue;
        Pref p{cased(r.at("pref_id"), std::toupper), r.at("caption"), r.at("unset"), r.at("message"), {}};
        const auto say = [&](const std::string& what) { out.problems.push_back("Preference " + p.id + ": " + what); };
        const auto can = known().find(p.id);
        if (can == known().end()) { say("this app has no such setting, so it is left out."); continue; }
        if (p.caption.empty() || p.unset.empty()) { say("it needs a Caption and an Unset, so it is left out."); continue; }
        if (!seen.insert(p.id).second) { say("another row has the same Pref_ID, so it is left out."); continue; }
        if (!can->second.empty()) {
            std::string wrong;
            p.choices = pairs(r.at("choices"), can->second, wrong);
            if (!wrong.empty() || p.choices.empty()) {
                std::string all;
                for (const auto& v : can->second) all += (all.empty() ? "" : ", ") + v;
                say("Choices must be value=words, with a semicolon between two, and the values are " + all + "; not \"" +
                    (wrong.empty() ? r.at("choices") : wrong) + "\". It is left out.");
                seen.erase(p.id);
                continue;
            }
        }
        out.rows.push_back(std::move(p));
    }
    if (out.rows.empty()) out.error = "The table of preferences has no row this app can use.";
    return out;
}

} // namespace uidef::prefs
