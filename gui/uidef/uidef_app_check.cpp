// @dottalk.file v1
// subsystem: gui
// layer: tool
// owns: reading an app's row for its launcher, and checking the row and its menu before the app starts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_app_check.cpp -- GUI app harness steps 2 and 3 (owner "yes"
// 2026-12-24 PT, twice). Says what is wrong with an app's row and its menu
// table, by the rules the app itself uses (uidef_app.cpp, uidef_menu_rules.cpp).
// It opens no window, starts no engine and changes nothing. The Cascade and
// pseudo-SAP apps' screens are compiled in, from the UIDEF documents their
// windows are made from (uidef_screens.py). An app whose row names a table of
// Screens has that table read here, by the code that draws it.
//
//   house_app_check <HOUSE_Apps.dbf>                          the apps, one a line
//   house_app_check <HOUSE_Apps.dbf> <App_ID> --row           its row, Column=value
//   house_app_check <HOUSE_Apps.dbf> <App_ID> --data <root>   check it as it ships
//       [--copy <folder>]   check the app's own data copy instead (its dbf folder)
//
// Exit 0: nothing to fix (advice may be printed); 1: something to fix; 2: no
// such app, a table that cannot be read, or a wrong command line.
#include "uidef_app.hpp"
#include "uidef_document.hpp"
#include "uidef_dot.hpp"
#include "uidef_menu_rules.hpp"
#include "uidef_prefs.hpp"
#include "uidef_region.hpp"
#include "uidef_work.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

#include <nlohmann/json.hpp>

#include "help/helpdata_messages.hpp"

const std::vector<uidef::menu::Screen>& uidef_screens();       // generated, the Cascade app's
const std::vector<uidef::menu::Screen>& uidef_sap_screens();   // generated, the pseudo-SAP app's

namespace {

namespace fs = std::filesystem;

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::set<std::string> tables_in(const fs::path& folder) {
    std::set<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
        if (lower(it->path().extension().string()) == ".dbf") out.insert(lower(it->path().stem().string()));
    return out;
}

// The tables an app builds itself, by the names of its definitions
// (tables/<TABLE>.schema.json in its folder); empty when it builds none.
std::set<std::string> tables_built(const fs::path& folder) {
    static const std::string kEnd = ".schema.json";
    std::set<std::string> out;
    bool script = false;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = lower(it->path().filename().string());
        script = script || it->path().extension() == ".dts";
        if (name.size() > kEnd.size() && name.compare(name.size() - kEnd.size(), kEnd.size(), kEnd) == 0)
            out.insert(name.substr(0, name.size() - kEnd.size()));
    }
    return script ? out : std::set<std::string>();
}

// What the captions' files say about the fields of these tables: caption and help.
std::vector<std::string> field_words(const fs::path& folder, const std::set<std::string>& tables) {
    static const std::string kEnd = ".display.json";
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = lower(it->path().filename().string());
        if (name.size() <= kEnd.size() || name.compare(name.size() - kEnd.size(), kEnd.size(), kEnd) != 0 || !tables.count(name.substr(0, name.size() - kEnd.size()))) continue;
        std::ifstream in(it->path());
        const auto j = nlohmann::json::parse(in, nullptr, false);
        if (!j.is_object() || !j.contains("fields")) continue;
        for (const auto& f : j["fields"])
            if (f.contains("display"))
                for (const char* key : {"caption", "help"}) out.push_back(f["display"].value(key, std::string()));
    }
    return out;
}

} // namespace

int main(int argc, char** argv) {
    using namespace uidef::menu;
    std::string path, id, root, copy;
    bool usage = false, row_only = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) root = argv[++i];
        else if (a == "--copy" && i + 1 < argc) copy = argv[++i];
        else if (a == "--row") row_only = true;
        else if (a.rfind("--", 0) == 0) usage = true;
        else if (path.empty()) path = a;
        else if (id.empty()) id = a;
        else usage = true;
    }
    if (usage || path.empty() || (!id.empty() && !row_only && root.empty())) {
        std::printf("Usage: house_app_check <HOUSE_Apps.dbf> [<App_ID> --row | <App_ID> --data <data root> [--copy <folder>]]\n");
        return 2;
    }

    const auto apps = uidef::app::read(path);
    if (!apps.error.empty()) { std::printf("%s\n", apps.error.c_str()); return 2; }
    const uidef::app::App* app = uidef::app::find(apps, id);
    if (!app) {
        if (!id.empty()) std::printf("There is no app \"%s\" in %s. ", id.c_str(), path.c_str());
        std::printf("The apps are:\n");
        for (const auto& a : apps.all) std::printf("  %-12s %s\n", a.id.c_str(), a.title.c_str());
        return id.empty() ? 0 : 2;
    }
    if (row_only) {
        for (const auto& [name, value] : uidef::app::columns(*app)) std::printf("%s=%s\n", name.c_str(), value.c_str());
        return 0;
    }

    // The app's tables: its copy, or what a copy would get.
    const fs::path data(root), menu_shipped = data / app->folder / "menu" / (app->menu + ".dbf");
    const fs::path menu = copy.empty() ? menu_shipped : fs::path(copy) / (app->menu + ".dbf");
    auto there = copy.empty() ? tables_built(data / app->folder / "tables") : tables_in(copy);
    if (copy.empty() && there.empty()) there = tables_in(data / app->tables);
    const auto listed = uidef::app::table_list(*app);
    std::vector<std::string> fix;
    std::set<std::string> tables = there;
    if (!listed.empty()) {
        for (const auto& t : listed)
            if (!there.count(lower(t))) fix.push_back("Table_List: there is no table \"" + t + "\".");
        if (copy.empty()) {
            tables.clear();
            for (const auto& t : listed) if (there.count(lower(t))) tables.insert(lower(t));
        }
    }
    if (there.empty()) fix.push_back("Tables: no tables were found in " + (copy.empty() ? app->tables : copy) + ".");
    for (const auto& [name, folder] : {std::pair("Indexes", app->indexes), std::pair("Captions", app->captions)})
        if (std::error_code ec; !folder.empty() && !fs::is_directory(data / folder, ec))
            fix.push_back(std::string(name) + ": there is no folder " + folder + ".");
    if (const auto why = uidef::app::theme_problem(*app, (fs::path(path).parent_path() / "HOUSE_Themes.dbf").string()); !why.empty()) fix.push_back(why);
    tables.insert(lower(app->menu));

    std::vector<std::string> says;         // the texts of its screens and work forms
    const auto hear = [&](const std::string& s) { says.push_back(s); return s; };
    uidef::work::Forms forms;
    std::vector<std::pair<std::string, uidef::document::Object>> buttons;   // each button's id
    std::vector<Screen> screens = app->program == "cascade_app" ? uidef_screens() : app->program == "sap_app" ? uidef_sap_screens() : std::vector<Screen>();
    if (const std::string at = uidef::app::screens_path(*app, root); !at.empty()) {
        auto drawn = uidef::document::read(at);
        drawn.say(hear);
        if (!drawn.error.empty()) fix.push_back("Screens: " + drawn.error);
        for (const auto& s : drawn.problems) fix.push_back("Screens: " + s);
        for (const auto& t : drawn.tables)
            if (!tables.count(lower(fs::path(t).stem().string()))) fix.push_back("Screens: there is no table \"" + t + "\".");
        for (const auto& [parent, kids] : drawn.children)
            for (const auto& k : kids)
                if (const auto& o = drawn.objects.at(k); o.kind == "button") buttons.emplace_back(k, o);
        if (const std::string work = uidef::app::work_path(*app, root); !work.empty()) {
            forms = uidef::work::read(work, [&](const std::string& v) { return drawn.views.count(lower(v)) > 0; });
            forms.say(hear);
            if (!forms.error.empty()) fix.push_back("Work: " + forms.error);
            for (const auto& s : forms.problems) fix.push_back("Work: " + s);
            if (std::error_code ec; !fs::is_regular_file(fs::path(work).parent_path() / "work.py", ec))
                fix.push_back("Work: there is no program work.py beside " + work + ".");
        }
        // A program with its screens compiled in: the web page draws these rows, so
        // a menu row must open the same screen in both.
        const auto same = [](const Screen& a, const Screen& b) { return a.id == b.id && a.path == b.path; };
        const auto rows = drawn.screens();
        if (drawn.error.empty() && !screens.empty() && !std::equal(rows.begin(), rows.end(), screens.begin(), screens.end(), same))
            fix.push_back("Screens: the tabs in " + app->screens + " are not the ones compiled into " + app->program + ". Make the table again, or build the program again.");
        if (screens.empty()) screens = rows;
    }
    Known known;
    for (const auto& [name, takes] : actions()) {
        auto& refuse = known[name];
        if (takes == Takes::Screen)
            refuse = [&](const std::string& t) {
                return find_screen(screens, t) >= 0 ? std::string() : "there is no screen \"" + t + "\".";
            };
        if (takes == Takes::Table)
            refuse = [&](const std::string& t) {
                if (t.empty()) return std::string("its target names no table.");
                return tables.count(lower(t)) ? std::string() : "there is no table \"" + t + "\".";
            };
        if (takes == Takes::Work)
            refuse = [&](const std::string& t) {
                return app->work.empty() ? std::string("this app has no work forms.") : uidef::work::refuse(forms, t);
            };
        if (takes == Takes::Dot)
            refuse = [&](const std::string& t) {
                return app->program != "house_app" ? std::string("only a house_app can run a Dot program.")
                                                   : uidef::dot::find((data / app->folder).string(), t).error;
            };
    }

    // The lines of the Preferences window, when the menu asks for it.
    const auto prefs = uidef::prefs::read((fs::path(path).parent_path() / "HOUSE_Prefs.dbf").string());
    known["edit.preferences"] = [&](const std::string&) { return prefs.error; };

    for (const auto& s : uidef::app::problems(*app, known)) fix.push_back(s);
    if (!app->region.empty()) {
        const auto regions = uidef::region::read((fs::path(path).parent_path() / "HOUSE_Regions.dbf").string());
        if (!regions.error.empty()) fix.push_back(regions.error);
        fix.insert(fix.end(), regions.problems.begin(), regions.problems.end());
        if (regions.error.empty() && lower(app->region) != "auto" && !uidef::region::find(regions, app->region))
            fix.push_back("Region: the table of regions has none like \"" + app->region + "\".");
    }
    for (const auto& [name, b] : buttons)
        if (const auto& refuse = known.at(lower(b.prop("action"))); refuse)
            if (const std::string why = refuse(b.prop("target")); !why.empty()) fix.push_back("Button " + name + ": " + why);
    std::printf("App %s: %s\n", app->id.c_str(), path.c_str());
    for (const auto& s : fix) std::printf("FIX   %s\n", s.c_str());

    const Table table = read(menu.string());
    if (!table.error.empty()) { std::printf("%s\n", table.error.c_str()); return 2; }
    const Plan p = plan(table.rows, known);
    if (std::any_of(table.rows.begin(), table.rows.end(), [](const Row& r) { return lower(r.action) == "edit.preferences"; }))
        for (const auto& s : prefs.problems) { fix.push_back(s); std::printf("FIX   %s\n", s.c_str()); }
    std::printf("Menu table: %s, %zu rows\n", menu.string().c_str(), table.rows.size());
    for (const auto& s : p.problems) std::printf("FIX   %s\n", s.c_str());
    for (const auto& s : advice(table.rows, screens)) std::printf("NOTE  %s\n", s.c_str());
    // The app's own words. A text without a row shows in English, so a new screen can come
    // before its translations: that is a note, and so are two items of a translated menu
    // that share a letter.
    if (const std::string shipped = uidef::app::words_path(*app, root); !shipped.empty()) {
        const fs::path mine = copy.empty() ? fs::path() : fs::path(copy) / (app->words + ".dbf");
        std::error_code ec;
        const auto words = uidef::app::read_words(!mine.empty() && fs::is_regular_file(mine, ec) ? mine.string() : shipped);
        auto texts = field_words(data / app->captions, tables);
        texts.insert(texts.end(), {app->title, app->about});
        texts.insert(texts.end(), says.begin(), says.end());
        for (const Row& r : table.rows) if (r.caption != "-") texts.insert(texts.end(), {r.caption, r.message});
        auto wrong = words.problems;
        if (!words.error.empty()) wrong.push_back("Words: " + words.error);
        else for (const auto& s : uidef::app::words_missing(words, texts)) std::printf("NOTE  %s It shows in English.\n", s.c_str());
        // A tab's caption is another word in another language, so a menu row names a screen by its id.
        for (const Row& r : table.rows)
            if (lower(r.action) == "open.screen" && find_screen(screens, r.target) >= 0 &&
                std::none_of(screens.begin(), screens.end(), [&](const Screen& s) { return lower(s.id) == lower(r.target); }))
                wrong.push_back("Menu " + std::to_string(r.id) + ": \"" + r.target + "\" finds its screen only in English. Use the screen's id, " +
                                screens[static_cast<std::size_t>(find_screen(screens, r.target))].id + ".");
        for (const auto& s : wrong) { fix.push_back(s); std::printf("FIX   %s\n", s.c_str()); }
        // Two apps of one folder can share the table: then a row can be the other one's.
        const bool shared = std::any_of(apps.all.begin(), apps.all.end(), [&](const uidef::app::App& a) { return a.id != app->id && a.folder == app->folder && a.words == app->words; });
        if (!shared) for (const auto& s : uidef::app::words_unused(words, texts)) std::printf("NOTE  %s\n", s.c_str());
        for (const auto& l : dottalk::helpdata::available_locales()) {
            auto rows = table.rows;
            for (Row& r : rows) for (const auto& w : words.all) if (w.language == l && w.english == r.caption) { r.caption = w.text; break; }
            for (const auto& s : advice(rows, {})) if (s.find("underlined letter") != std::string::npos && l != "en-US") std::printf("NOTE  In %s: %s\n", l.c_str(), s.c_str());
        }
    } else if (!app->language.empty()) {
        std::printf("NOTE  This app has a Language and no Words, so its menu and its fields stay English.\n");
    }
    fix.insert(fix.end(), p.problems.begin(), p.problems.end());
    if (!screens.empty() && std::any_of(fix.begin(), fix.end(),
                    [](const std::string& s) { return s.find("there is no screen") != std::string::npos; })) {
        std::printf("The screens are:\n");
        for (const auto& s : screens) std::printf("  %-12s %s\n", s.id.c_str(), s.path.c_str());
    }
    if (fix.empty()) std::printf("Nothing to fix.\n");
    else std::printf("%zu to fix. A menu item that is wrong is greyed or left out; the rest works.\n", fix.size());
    return fix.empty() ? 0 : 1;
}
