// @dottalk.file v1
// subsystem: gui
// layer: tool
// owns: checking an app's menu table before the app starts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_menu_check.cpp -- GUI app harness step 2 (owner "yes"
// 2026-12-24 PT). Says what is wrong with a menu table, by the rules the app
// itself uses (uidef_menu_rules.cpp). It opens no window, starts no engine and
// changes nothing. The app's screens are compiled in, from the same UIDEF
// document its window is made from (uidef_screens.py).
//
//   cascade_menu_check <menu.dbf> [--tables <folder>]
//
// --tables: the folder an open.table row's table must be in; without it, table
// names are not checked. Exit 0: nothing to fix (advice may be printed); 1: rows
// to fix; 2: the table cannot be read, or the command line is wrong.
#include "uidef_menu_rules.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>

const std::vector<uidef::menu::Screen>& uidef_screens();   // generated

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    using namespace uidef::menu;
    std::string path, folder;
    bool usage = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--tables" && i + 1 < argc) folder = argv[++i];
        else if (path.empty() && a.rfind("--", 0) != 0) path = a;
        else usage = true;
    }
    if (usage || path.empty()) {
        std::printf("Usage: cascade_menu_check <menu.dbf> [--tables <folder>]\n");
        return 2;
    }

    std::set<std::string> tables;
    if (!folder.empty()) {
        std::error_code ec;
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
            if (lower(it->path().extension().string()) == ".dbf") tables.insert(lower(it->path().stem().string()));
        if (ec || tables.empty()) { std::printf("No tables were found in %s.\n", folder.c_str()); return 2; }
    }

    const Table table = read(path);
    if (!table.error.empty()) { std::printf("%s\n", table.error.c_str()); return 2; }

    Known known;
    for (const auto& [name, takes] : actions()) {
        auto& refuse = known[name];
        if (takes == Takes::Screen)
            refuse = [](const std::string& t) {
                return find_screen(uidef_screens(), t) >= 0 ? std::string() : "there is no screen \"" + t + "\".";
            };
        if (takes == Takes::Table)
            refuse = [&](const std::string& t) {
                if (t.empty()) return std::string("its target names no table.");
                return folder.empty() || tables.count(lower(t)) ? std::string() : "there is no table \"" + t + "\".";
            };
    }

    const Plan p = plan(table.rows, known);
    const auto hints = advice(table.rows, uidef_screens());
    std::printf("Menu table: %s, %zu rows\n", path.c_str(), table.rows.size());
    for (const auto& s : p.problems) std::printf("FIX   %s\n", s.c_str());
    for (const auto& s : hints) std::printf("NOTE  %s\n", s.c_str());
    if (std::any_of(p.problems.begin(), p.problems.end(),
                    [](const std::string& s) { return s.find("there is no screen") != std::string::npos; })) {
        std::printf("The screens are:\n");
        for (const auto& s : uidef_screens()) std::printf("  %-12s %s\n", s.id.c_str(), s.path.c_str());
    }
    if (p.problems.empty()) std::printf("Nothing to fix.\n");
    else std::printf("%zu to fix. The app still starts: such an item is greyed or left out.\n", p.problems.size());
    return p.problems.empty() ? 0 : 1;
}
