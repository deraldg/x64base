// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that an app is a row: the shipped rows, a wrong row, no table
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_app_test.cpp -- uidef::app over the committed table of apps.
// Draws nothing. The checker's two CTest runs check each shipped app's folders
// and menu; this checks what is said about a row that is wrong.
#include "uidef_app.hpp"
#include "uidef_prefs.hpp"
#include "uidef_region.hpp"
#include "uidef_zone.hpp"
#include "uidef_theme.hpp"

#include <cstdio>
#include <fstream>
#include <string>
#include <tuple>

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

} // namespace

int main() {
    using uidef::app::App;
    const auto apps = uidef::app::read(HOUSE_APPS_DBF);
    check(apps.error.empty(), "the shipped table of apps is read " + apps.error);
    const App* cascade = uidef::app::find(apps, "CASCADE");
    const App* students = uidef::app::find(apps, "students");
    check(cascade && cascade->program == "cascade_app" && cascade->menu == "CASCADE_App_Menu" && cascade->screens == "CASCADE_App_Screens", "Cascade is a row");
    check(students && students->program == "house_app" && uidef::app::table_list(*students).size() == 12, "the student app is a row, with twelve tables");
    check(!uidef::app::find(apps, "nobody"), "an app that is not there is not found");
    if (!cascade || !students) return 1;
    const auto columns = uidef::app::columns(*students);
    check(columns.size() == 20 && columns[0].second == "students" && columns[15].first == "Theme" && columns[18].first == "Time_Zone" && columns[19].second == "STUDENT_App_Words",
          "a launcher gets every column by name");

    const App* foxpro = uidef::app::find(apps, "foxpro");
    check(foxpro && foxpro->program == "house_app" && uidef::app::has_screens(*foxpro) && foxpro->folder == students->folder && foxpro->first_action.empty(),
          "the FoxPro form is a row and a table of screens, over the student app's records");

    const App* sap = uidef::app::find(apps, "sap");
    check(sap && uidef::app::has_screens(*sap) && sap->first_action == "open.screen", "the pseudo-SAP app is a row, with designed screens");

    const App* boats = uidef::app::find(apps, "boats");
    check(boats && boats->program == "house_app" && uidef::app::has_screens(*boats) && boats->work == "ORF_App_Work" && students->work.empty(),
          "the boat company is a row, with designed screens and work forms");

    const App* chinook = uidef::app::find(apps, "chinook");
    check(chinook && chinook->program == "house_app" && uidef::app::has_screens(*chinook) && chinook->about.find("Luis Rocha") != std::string::npos,
          "the Chinook store is a row, with designed screens and its credit");

    const uidef::menu::Known known{{"open.table", [](const std::string& t) {
        return t == "STUDENTS" ? std::string() : "there is no table \"" + t + "\".";
    }}, {"open.screen", {}}};
    check(uidef::app::problems(*students, known).empty() && uidef::app::problems(*cascade, known).empty() &&
          sap && uidef::app::problems(*sap, known).empty() && foxpro && uidef::app::problems(*foxpro, known).empty() &&
          boats && uidef::app::problems(*boats, known).empty() &&
          chinook && uidef::app::problems(*chinook, known).empty(), "nothing is wrong with any of them");
    const auto said = [&](auto change) {
        App a = *students;
        change(a);
        std::string all;
        for (const auto& s : uidef::app::problems(a, known)) all += s + " ";
        std::printf("  %s\n", all.c_str());
        return all;
    };
    check(said([](App& a) { a.first_target = "STUDENT"; }).find("no table \"STUDENT\"") != std::string::npos, "a first table that is not there");
    check(said([](App& a) { a.first_action = "open.screen"; }).find("no designed screens") != std::string::npos, "a designed screen in an app that has none");
    check(said([](App& a) { a.first_action.clear(); }).find("First_Action") != std::string::npos, "house_app with nothing to open first");
    check(said([](App& a) { a.first_action = "file.exit"; }).find("must be open.table or open.screen") != std::string::npos, "an action that opens nothing");
    check(said([](App& a) { a.program = "calc"; }).find("Program must be") != std::string::npos, "a program that is not one of ours");
    for (const char* out : {"../elsewhere", "/etc", "C:/data", "a\\b"})
        check(said([&](App& a) { a.tables = out; }).find("inside the data folder") != std::string::npos, std::string("a folder outside the data root: ") + out);
    check(said([](App& a) { a.menu = "../menu"; }).find("Menu is a table's name") != std::string::npos, "a menu that is a path");
    check(said([](App& a) { a.screens = "screens/A"; }).find("Screens is a table's name") != std::string::npos, "a table of screens that is a path");
    check(uidef::app::screens_path(*students, "d").empty() && foxpro && uidef::app::screens_path(*foxpro, "d") == "d/systems/student_app/screens/STUDENTS_Form.dbf", "where the table of screens is");
    check(said([](App& a) { a.keys = "STUDENTS.SID TEACHERS"; }).find("\"TEACHERS\" must be a table and a field") != std::string::npos, "a key without its field");
    for (const App& a : apps.all) check((a.words.empty() ? a.language.empty() && a.region.empty() : a.language == "auto" && a.region == "auto") && a.time_zone == (a.id == "cascade2" ? "auto" : ""), a.id + ": an app with words of its own takes its language and region from the computer, and the one that logs moments the time zone");
    for (const auto& [l, r, z] : {std::tuple("auto", "auto", "auto"), std::tuple("it", "de-DE", "America/Los_Angeles"), std::tuple("pt-BR", "zh-Hant-TW", "UTC")})
        check(said([&](App& a) { a.language = l; a.region = r; a.time_zone = z; }).empty(), std::string("right pieces: ") + l + " " + r + " " + z);
    check(said([](App& a) { a.language = "xx"; }).find("no language \"xx\". It can be auto, de, en-US, es") != std::string::npos, "a language that is not there");
    check(said([](App& a) { a.language = "de-AT"; }).find("write \"de\", not \"de-AT\"") != std::string::npos, "a language spelled another way");
    check(said([](App& a) { a.language = "ja"; }).find("no texts in \"ja\" yet") != std::string::npos, "a reserved language");
    for (const char* wrong : {"de", "de-de", "DE", "Germany", "de_DE", "de-DE-"})
        check(said([&](App& a) { a.region = wrong; }).find("Region must be") != std::string::npos, std::string("a wrong region: ") + wrong);
    for (const char* wrong : {"Pacific", "America/Los Angeles", "/UTC", "+8"})
        check(said([&](App& a) { a.time_zone = wrong; }).find("Time_Zone must be") != std::string::npos, std::string("a wrong time zone: ") + wrong);
    check(students->words == "STUDENT_App_Words" && uidef::app::words_path(*students, "d") == "d/systems/student_app/words/STUDENT_App_Words.dbf" && foxpro->words == students->words && uidef::app::words_path(*cascade, "d") == "d/systems/cascade_erp/app/words/CASCADE_App_Words.dbf" && uidef::app::words_path(App{}, "d").empty(), "where the app's own words are");
    check(said([](App& a) { a.words = "words/A"; }).find("Words is a table's name") != std::string::npos, "a table of words that is a path");
    check(said([](App& a) { a.language.clear(); }).find("Words: only an app with a Language") != std::string::npos, "words without a language");
    {
        const auto w = uidef::app::plan_words({{"Room", "de", "Raum"}, {"Room", "de", "Zimmer"}, {"Room", "xx", "?"}, {"Room", "de-AT", "Raum"}, {"Room", "fr", ""}, {"Gone", "es", "Ido"}});
        check(w.all.size() == 2 && w.problems.size() == 4 && w.problems[0].find("another row has the same") != std::string::npos, "wrong rows of words are named and left out");
        const auto missing = uidef::app::words_missing(w, {"Room", "", "Room"}), unused = uidef::app::words_unused(w, {"Room"});
        check(missing.size() == 1 && missing[0] == "Words: \"Room\" is not translated to es, fr, it, nl, pt-BR.", "a text without a translation is named: " + (missing.empty() ? std::string() : missing[0]));
        check(unused.size() == 1 && unused[0].find("\"Gone\"") != std::string::npos, "a translation that nothing says is named");
    }
    check(said([](App& a) { a.title.clear(); }).find("Title is empty") != std::string::npos, "no title");

    const std::string themes = std::string(HOUSE_APPS_DBF).replace(std::string(HOUSE_APPS_DBF).rfind("HOUSE_Apps"), 10, "HOUSE_Themes");
    for (const App& a : apps.all) check(!a.theme.empty() && uidef::app::theme_problem(a, themes).empty(), a.id + " names a theme that is there");
    for (const char* id : {"GREENBAR", "FOXPRO", "DBASE", "CLIPPER"}) {
        const auto t = uidef::theme::read(themes, id);
        check(t.id == id && t.colors.size() == 26 && t.problems.empty(), std::string(id) + " is a whole theme for the desktop apps");
    }
    check(uidef::theme::read(themes, "greenbar").stripe == 3, "a theme says how wide its stripes are");
    const auto none = uidef::theme::read(themes, "PLAID");
    check(none.id.empty() && none.problems.size() == 1, "a theme that is not there gives no colors, and says so");
    check(uidef::theme::read(themes, "").problems.empty(), "no theme named: the system's colors, and nothing to say");
    App plaid = *students;
    plaid.theme = "PLAID";
    check(uidef::app::theme_problem(plaid, themes).find("no theme \"PLAID\". The themes are: GREENBAR") != std::string::npos, "a theme that is not there");
    check(uidef::app::theme_problem(plaid, "NOPE.dbf").find("There is no table of themes") != std::string::npos, "no table of themes");
    plaid.theme.clear();
    check(uidef::app::theme_problem(plaid, "NOPE.dbf").empty(), "an app may name no theme");

    // The lines of the Preferences window (HOUSE_Prefs).
    const std::string prefs_at = std::string(HOUSE_APPS_DBF).replace(std::string(HOUSE_APPS_DBF).rfind("HOUSE_Apps"), 10, "HOUSE_Prefs");
    const auto prefs = uidef::prefs::read(prefs_at);
    std::string ids;
    for (const auto& p : prefs.rows) ids += p.id + " ";
    check(prefs.error.empty() && prefs.problems.empty() && ids == "TEXT_SIZE THEME LIGHT GRID_LINES ROW_SELECTOR ", "the preferences that ship: " + ids);
    const auto with = uidef::prefs::read(prefs_at, {"Region"});
    check(with.problems.empty() && with.rows.size() == 7 && with.rows[5].id == "REGION" && with.rows[6].id == "DATE_FORMAT" && with.rows[6].choices.size() == 7,
          "an app with a region has two lines more");
    const auto spoken = uidef::prefs::read(prefs_at, {"Language"});
    check(spoken.problems.empty() && spoken.rows.size() == 6 && spoken.rows[5].id == "LANGUAGE", "an app with a language has one line more");
    check(prefs.rows.size() == 5 && prefs.rows[2].choices == decltype(prefs.rows[2].choices){{"light", "Light"}, {"dark", "Dark"}} && prefs.rows[2].unset == "System default",
          "a row says its choices, and the words for none");
    check(uidef::prefs::read("NOPE.dbf").error.find("There is no table of preferences") == 0, "no table of preferences");
    // How dates and numbers are written (HOUSE_Regions): the cases the web page answers too.
    const auto regions = uidef::region::read(std::string(HOUSE_APPS_DBF).replace(std::string(HOUSE_APPS_DBF).rfind("HOUSE_Apps"), 10, "HOUSE_Regions"));
    check(regions.error.empty() && regions.problems.empty() && regions.rows.size() >= 60, "the regions that ship");
    check(students->region == "auto", "the student app takes its region from the computer");
    std::ifstream cases(REGION_CASES);
    std::string line;
    int ran = 0;
    while (std::getline(cases, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> c(1);
        for (const char ch : line) { if (ch == '\t') c.emplace_back(); else c.back() += ch; }
        if (c.size() != 8) { check(false, "a case has eight columns: " + line); continue; }
        const std::string picture = c[5].empty() && c[4] == "D" ? "@D" : c[5];
        std::string is = cli::picture::apply_for_type(c[6], c[4][0], picture, uidef::region::style(regions, {c[0], c[1], c[2], c[3]})) + "|";
        for (std::size_t at; (at = is.find("\xC2\xA0")) != std::string::npos;) is.replace(at, 2, "~");
        ++ran;
        if (is != c[7]) check(false, line + " but it is " + is);
    }
    check(ran >= 50, "the cases both the desktop and the web page answer: " + std::to_string(ran));
    // A date with a time in a time zone: the cases the web page answers too.
    std::ifstream moments(ZONE_CASES);
    ran = 0;
    while (std::getline(moments, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> c(1);
        for (const char ch : line) { if (ch == '\t') c.emplace_back(); else c.back() += ch; }
        if (c.size() != 7) { check(false, "a case has seven columns: " + line); continue; }
        const auto look = uidef::region::style({}, {"", "", "", c[3]});
        const std::string zone = uidef::zone::chosen(c[0], c[1], c[2]);
        const std::string is = (uidef::zone::is_moment(c[4]) ? uidef::zone::shown(c[5], c[4], zone, look) : cli::picture::apply_for_type(c[5], 'T', c[4], look)) + "|";
        ++ran;
        if (is != c[6]) check(false, line + " but it is " + is);
    }
    check(ran >= 30, "the time zone cases both the desktop and the web page answer: " + std::to_string(ran));
    check(uidef::zone::shown("20261231 21:45:05", "", "America/Los_Angeles", {}) == "2026-12-31 13:45:05 UTC-8", "as the server's text comes to a list");
    check(uidef::zone::shown("soon", "", "UTC", {}) == "soon" && uidef::zone::shown("20261331000000", "", "UTC", {}) == "20261331000000", "what is not a time comes back as it is");
    const auto zones = uidef::zone::names();
    const auto has = [&](const char* z) { return std::find(zones.begin(), zones.end(), z) != zones.end(); };
    check(uidef::zone::listed() && zones.size() > 300 && zones[0] == "UTC" && has("America/Los_Angeles") && has("Europe/Rome") && !has("Etc/GMT+8"), "the time zones to pick from: " + std::to_string(zones.size()));
    check(uidef::zone::title("UTC") == "UTC" && uidef::zone::title("America/Phoenix") == "America/Phoenix (UTC-7)", "a zone says its difference: " + uidef::zone::title("America/Phoenix"));
    check(uidef::zone::present_name("Asia/Calcutta") == "Asia/Kolkata" && has("Asia/Kolkata") && !has("Asia/Calcutta"), "an old name has a present one");
    const auto region = [](const char* id, const char* order, const char* mark, const char* decimal, const char* thousands) {
        return uidef::rows::Row{{"region_id", id}, {"ordinal", "1"}, {"title", ""}, {"date_order", order}, {"date_mark", mark}, {"decimal_mark", decimal}, {"thousands_mark", thousands}};
    };
    const auto wrong_regions = uidef::region::plan({region("de-DE", "DMY", ".", ",", "."), region("DE-de", "DMY", ".", ",", "."), region("de", "DMY", ".", ",", "."),
        region("de-AT", "DYM", ".", ",", "."), region("de-AT", "DMY", "*", ",", "."), region("de-AT", "DMY", ".", ";", "."), region("de-AT", "DMY", ".", ",", ",")});
    check(wrong_regions.rows.size() == 1 && wrong_regions.rows[0].title == "de-DE" && wrong_regions.problems.size() == 6, "a wrong region is left out, each with a reason");
    check(!uidef::region::read("NOPE.dbf").error.empty() && uidef::region::day_like(uidef::region::style({}, {"auto", "de-DE", "", ""})) == "2026-12-31", "no table of regions: as without one");
    const auto row = [](const char* id, const char* choices, const char* piece = "", const char* caption = "A line") {
        return uidef::rows::Row{{"pref_id", id}, {"ordinal", "1"}, {"caption", caption}, {"unset", "None"}, {"choices", choices}, {"piece", piece}, {"message", ""}};
    };
    const auto odd = uidef::prefs::plan({row("THEME", ""), row("theme", ""), row("FONT", ""), row("LIGHT", "light=Light; blue=Blue"), row("LIGHT", "dark=Dark"),
                                         row("GRID_LINES", ""), row("ROW_SELECTOR", "left"), row("TEXT_SIZE", "", "", "")});
    check(odd.rows.size() == 2 && odd.rows[0].id == "THEME" && odd.rows[1].choices.size() == 1 && odd.problems.size() == 6, "wrong rows are left out, each with a reason");
    check(odd.problems.size() > 2 && odd.problems[2].find("the values are dark, light; not \"blue=Blue\"") != std::string::npos, "and the reason says what is right");
    const std::vector<uidef::rows::Row> zone{row("THEME", ""), row("LIGHT", "dark=Dark", "Time_Zone")};
    check(uidef::prefs::plan(zone).rows.size() == 1 && uidef::prefs::plan(zone).problems.empty() && uidef::prefs::plan(zone, {"Time_Zone"}).rows.size() == 2,
          "a line of an optional piece is there only in an app that has the piece");
    check(!uidef::prefs::plan({}).error.empty(), "an empty table is no window");

    check(uidef::app::read("NOPE.dbf").error.find("There is no table of apps") == 0, "a missing table is said");
    std::printf("%s\n", g_fail ? "uidef_app_test: FAIL" : "uidef_app_test: PASS");
    return g_fail ? 1 : 0;
}
