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
#include <iterator>
#include <sstream>
#include <utility>

#include "uidef_rows.hpp"

namespace uidef::app {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct Column { const char* name; std::string App::*value; };
const Column kColumns[] = {
    {"App_ID", &App::id}, {"Title", &App::title}, {"About", &App::about}, {"Program", &App::program},
    {"Folder", &App::folder}, {"Tables", &App::tables}, {"Table_List", &App::table_list},
    {"Keys", &App::keys}, {"Indexes", &App::indexes}, {"Captions", &App::captions}, {"Menu", &App::menu}, {"Screens", &App::screens},
    {"Work", &App::work},
    {"First_Action", &App::first_action}, {"First_Target", &App::first_target},
    {"Theme", &App::theme},
};

// A folder in the row is inside the data root: no drive, no way out of it.
bool inside(const std::string& folder) {
    if (folder.find_first_of(":\\") != std::string::npos || folder.rfind("/", 0) == 0) return false;
    std::istringstream parts(folder);
    for (std::string part; std::getline(parts, part, '/');) if (part == "..") return false;
    return true;
}

} // namespace

Apps read(const std::string& path) {
    Apps out;
    std::vector<std::string> need;
    for (const auto& c : kColumns) need.push_back(lower(c.name));
    const auto found = uidef::rows::read(path, "table of apps", need);
    out.error = found.error;
    for (const auto& r : found.rows) {
        App a;
        for (const auto& c : kColumns) a.*(c.value) = r.at(lower(c.name));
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

std::string work_path(const App& app, const std::string& data_root) {
    return app.work.empty() ? std::string() : data_root + "/" + app.folder + "/work/" + app.work + ".dbf";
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
    for (const auto& [name, value] : {std::pair("Menu", app.menu), std::pair("Screens", app.screens), std::pair("Work", app.work)})
        if (value.find_first_of("/\\:.") != std::string::npos)
            out.push_back(std::string(name) + " is a table's name, without a folder or .dbf, not \"" + value + "\".");

    if (!app.work.empty() && (compiled(app) || app.screens.empty()))
        out.push_back("Work: only a house_app with a table of Screens can have work forms.");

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
