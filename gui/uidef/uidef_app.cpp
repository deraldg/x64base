// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what a row of the table of apps means and what is wrong with one
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_app.cpp -- see uidef_app.hpp.
#include "uidef_app.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <exception>
#include <iterator>
#include <set>
#include <sstream>
#include <utility>

#include "help/helpdata_messages.hpp"
#include "uidef_rows.hpp"

namespace uidef::app {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct Column { const char* name; std::string App::*value; bool optional = false; };   // optional: an older table has not got it
const Column kColumns[] = {
    {"App_ID", &App::id}, {"Title", &App::title}, {"About", &App::about}, {"Program", &App::program},
    {"Folder", &App::folder}, {"Tables", &App::tables}, {"Table_List", &App::table_list},
    {"Keys", &App::keys}, {"Indexes", &App::indexes}, {"Captions", &App::captions}, {"Menu", &App::menu}, {"Screens", &App::screens},
    {"Work", &App::work},
    {"First_Action", &App::first_action}, {"First_Target", &App::first_target},
    {"Theme", &App::theme},
    {"Language", &App::language, true}, {"Region", &App::region, true}, {"Time_Zone", &App::time_zone, true},
    {"Words", &App::words, true},
};

// A folder in the row is inside the data root: no drive, no way out of it.
bool inside(const std::string& folder) {
    if (folder.find_first_of(":\\") != std::string::npos || folder.rfind("/", 0) == 0) return false;
    std::istringstream parts(folder);
    for (std::string part; std::getline(parts, part, '/');) if (part == "..") return false;
    return true;
}

// de-DE or zh-Hant-TW: a language, maybe a script, and a country.
bool is_region(const std::string& s) {
    std::vector<std::string> parts;
    std::istringstream in(s);
    for (std::string part; std::getline(in, part, '-');) parts.push_back(part);
    const auto all = [](const std::string& p, std::size_t from, char a, char z) {
        return std::all_of(p.begin() + static_cast<std::ptrdiff_t>(from), p.end(), [&](char c) { return c >= a && c <= z; });
    };
    if (s.empty() || s.back() == '-' || parts.size() < 2 || parts.size() > 3) return false;
    const std::string &language = parts.front(), &country = parts.back();
    if (language.size() < 2 || language.size() > 3 || !all(language, 0, 'a', 'z')) return false;
    if (country.size() != 2 || !all(country, 0, 'A', 'Z')) return false;
    return parts.size() == 2 || (parts[1].size() == 4 && parts[1][0] >= 'A' && parts[1][0] <= 'Z' && all(parts[1], 1, 'a', 'z'));
}

// Is this a zone's IANA name, by the system's own list? A compiler or a system without
// the list can't say: then only how it is written counts.
bool is_zone(const std::string& s) {
#if defined(_MSC_VER) || (defined(_GLIBCXX_RELEASE) && _GLIBCXX_RELEASE >= 13)
    bool listed = false;
    try {
        listed = !std::chrono::get_tzdb().zones.empty();
        if (listed) return std::chrono::locate_zone(s) != nullptr;
    } catch (const std::exception&) {
        if (listed) return false;
    }
#endif
    return s == "UTC" || (s.find('/') != std::string::npos && s.front() != '/' && s.back() != '/' &&
                          std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '/' || c == '_' || c == '-' || c == '+'; }));
}

} // namespace

Apps read(const std::string& path) {
    Apps out;
    std::vector<std::string> need;
    for (const auto& c : kColumns) if (!c.optional) need.push_back(lower(c.name));
    const auto found = uidef::rows::read(path, "table of apps", need);
    out.error = found.error;
    for (const auto& r : found.rows) {
        App a;
        for (const auto& c : kColumns) if (const auto v = r.find(lower(c.name)); v != r.end()) a.*(c.value) = v->second;
        if (!a.id.empty()) out.all.push_back(std::move(a));
    }
    if (out.error.empty() && out.all.empty()) out.error = "The table of apps " + path + " has no app in it.";
    return out;
}

const App* find(const Apps& apps, const std::string& id) {
    for (const App& a : apps.all) if (lower(a.id) == lower(id)) return &a;
    return nullptr;
}

std::vector<std::pair<std::string, std::string>> columns(const App& app) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& c : kColumns) out.emplace_back(c.name, app.*(c.value));
    return out;
}

static bool compiled(const App& app) { return app.program == "cascade_app" || app.program == "sap_app"; }
bool has_screens(const App& app) { return compiled(app) || !app.screens.empty(); }
std::string screens_path(const App& app, const std::string& data_root) {
    return app.screens.empty() ? std::string() : data_root + "/" + app.folder + "/screens/" + app.screens + ".dbf";
}

std::string theme_problem(const App& app, const std::string& path) {
    if (app.theme.empty()) return {};
    const auto themes = uidef::rows::read(path, "table of themes", {"theme_id"});
    if (!themes.error.empty()) return "Theme: " + themes.error;
    std::string all;
    for (const auto& r : themes.rows) {
        if (lower(r.at("theme_id")) == lower(app.theme)) return {};
        all += (all.empty() ? "" : ", ") + r.at("theme_id");
    }
    return "Theme: there is no theme \"" + app.theme + "\". The themes are: " + all + ".";
}

std::vector<std::string> piece_problems(const App& app) {
    namespace help = dottalk::helpdata;
    std::vector<std::string> out;
    const auto set = [](const std::string& s) { return !s.empty() && s != "auto"; };
    if (set(app.language)) {
        const std::string code = help::normalize_locale(app.language);
        if (help::is_reserved_locale(code)) {
            out.push_back("Language: there are no texts in \"" + app.language + "\" yet.");
        } else if (!help::is_supported_locale(code)) {
            std::string all;
            for (const auto& l : help::available_locales()) all += ", " + l;
            out.push_back("Language: there is no language \"" + app.language + "\". It can be auto" + all + ".");
        } else if (code != app.language) {
            out.push_back("Language: write \"" + code + "\", not \"" + app.language + "\".");
        }
    }
    if (set(app.region) && !is_region(app.region))
        out.push_back("Region must be auto, or a language and a country such as de-DE, not \"" + app.region + "\".");
    if (set(app.time_zone) && !is_zone(app.time_zone))
        out.push_back("Time_Zone must be auto, UTC or a zone's name such as America/Los_Angeles, not \"" + app.time_zone + "\".");
    return out;
}

std::string work_path(const App& app, const std::string& data_root) {
    return app.work.empty() ? std::string() : data_root + "/" + app.folder + "/work/" + app.work + ".dbf";
}

std::string words_path(const App& app, const std::string& data_root) {
    return app.words.empty() ? std::string() : data_root + "/" + app.folder + "/words/" + app.words + ".dbf";
}

Words read_words(const std::string& path) {
    const auto found = uidef::rows::read(path, "table of the app's words", {"english", "language", "translation"});
    std::vector<Word> rows;
    for (const auto& r : found.rows) rows.push_back({r.at("english"), r.at("language"), r.at("translation")});
    Words out = plan_words(std::move(rows));
    out.error = found.error;
    return out;
}

Words plan_words(std::vector<Word> rows) {
    namespace help = dottalk::helpdata;
    Words out;
    std::set<std::pair<std::string, std::string>> seen;
    for (auto& w : rows) {
        const auto say = [&](const std::string& what) { out.problems.push_back("Words: \"" + w.english + "\" in \"" + w.language + "\": " + what + " It is left out."); };
        if (w.english.empty() || w.text.empty()) { say("English or Translation is empty."); continue; }
        if (!help::is_supported_locale(w.language) || help::normalize_locale(w.language) != w.language || w.language == "en-US") { say("there is no such language to translate to."); continue; }
        if (!seen.emplace(w.english, w.language).second) { say("another row has the same text and language."); continue; }
        out.all.push_back(std::move(w));
    }
    return out;
}

std::vector<std::string> words_missing(const Words& words, const std::vector<std::string>& texts) {
    std::set<std::pair<std::string, std::string>> have;
    for (const auto& w : words.all) have.emplace(w.english, w.language);
    std::vector<std::string> out;
    for (const auto& t : std::set<std::string>(texts.begin(), texts.end())) {
        std::string no;
        for (const auto& l : dottalk::helpdata::available_locales())
            if (l != "en-US" && !t.empty() && !have.count({t, l})) no += (no.empty() ? "" : ", ") + l;
        if (!no.empty()) out.push_back("Words: \"" + t + "\" is not translated to " + no + ".");
    }
    return out;
}

std::vector<std::string> words_unused(const Words& words, const std::vector<std::string>& texts) {
    std::set<std::string> left;
    for (const auto& w : words.all) left.insert(w.english);
    for (const auto& t : texts) left.erase(t);
    std::vector<std::string> out;
    for (const auto& t : left) out.push_back("Words: nothing in the app says \"" + t + "\".");
    return out;
}

std::vector<std::string> table_list(const App& app) {
    std::istringstream in(app.table_list);
    return {std::istream_iterator<std::string>(in), {}};
}

std::vector<std::string> problems(const App& app, const uidef::menu::Known& known) {
    std::vector<std::string> out;
    const auto need = [&](const char* name, const std::string& value) {
        if (value.empty()) out.push_back(std::string(name) + " is empty.");
    };
    need("Title", app.title);
    need("Folder", app.folder);
    need("Tables", app.tables);
    need("Menu", app.menu);
    if (!compiled(app) && app.program != "house_app")
        out.push_back("Program must be house_app, cascade_app or sap_app, not \"" + app.program + "\".");
    for (const auto& [name, value] : {std::pair("Folder", app.folder), std::pair("Tables", app.tables),
                                      std::pair("Indexes", app.indexes), std::pair("Captions", app.captions)})
        if (!inside(value)) out.push_back(std::string(name) + " must be a folder inside the data folder, with / between names, not \"" + value + "\".");
    std::istringstream keys(app.keys);
    for (std::string key; keys >> key;)
        if (const auto dot = key.find('.'); dot == 0 || dot == std::string::npos || dot + 1 == key.size() || key.find('.', dot + 1) != std::string::npos)
            out.push_back("Keys: \"" + key + "\" must be a table and a field, such as STUDENTS.SID.");
    for (const auto& [name, value] : {std::pair("Menu", app.menu), std::pair("Screens", app.screens), std::pair("Work", app.work), std::pair("Words", app.words)})
        if (value.find_first_of("/\\:.") != std::string::npos)
            out.push_back(std::string(name) + " is a table's name, without a folder or .dbf, not \"" + value + "\".");

    if (!app.work.empty() && (compiled(app) || app.screens.empty()))
        out.push_back("Work: only a house_app with a table of Screens can have work forms.");
    for (const auto& s : piece_problems(app)) out.push_back(s);
    if (!app.words.empty() && app.language.empty()) out.push_back("Words: only an app with a Language uses it.");

    const std::string action = lower(app.first_action);
    if (action.empty() && has_screens(app)) return out;   // it starts on its form, or first page
    if (action != "open.table" && action != "open.screen") {
        out.push_back("First_Action must be open.table or open.screen, not \"" + app.first_action + "\".");
    } else if (!has_screens(app) && action != "open.table") {
        out.push_back("First_Action must be open.table, because this app has no designed screens.");
    } else if (const auto k = known.find(action); k != known.end() && k->second) {
        const std::string why = k->second(app.first_target);
        if (!why.empty()) out.push_back("First_Target: " + why);
    }
    return out;
}

} // namespace uidef::app
