// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what a menu table means and what is wrong with one, with no toolkit in it
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_menu_rules.cpp -- see uidef_menu_rules.hpp.
#include "uidef_menu_rules.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <utility>

#include "xbase.hpp"

namespace uidef::menu {
namespace {

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The caption as read, without its mnemonic mark ("&&" is a real ampersand).
std::string plain(const std::string& caption) {
    std::string out;
    for (std::size_t i = 0; i < caption.size(); ++i) {
        if (caption[i] == '&' && ++i == caption.size()) break;
        out += caption[i];
    }
    return out;
}

std::string named(const Row& r) {
    return "Row " + std::to_string(r.id) + (r.caption.empty() ? "" : " (" + plain(r.caption) + ")");
}

// "a / b" with single spaces, in lower case.
std::string path_of(const std::string& target) {
    std::string out;
    for (std::size_t at = 0; at <= target.size();) {
        const auto slash = std::min(target.find('/', at), target.size());
        out += (at ? " / " : "") + lower(trim(target.substr(at, slash - at)));
        at = slash + 1;
    }
    return out;
}

// Key names the toolkits agree on, by the spellings people type.
const std::map<std::string, std::string>& key_names() {
    static const std::map<std::string, std::string> names = {
        {"del", "Delete"}, {"delete", "Delete"}, {"back", "Back"}, {"backspace", "Back"},
        {"ins", "Insert"}, {"insert", "Insert"}, {"enter", "Enter"}, {"return", "Enter"},
        {"pgup", "PageUp"}, {"pageup", "PageUp"}, {"pgdn", "PageDown"}, {"pagedown", "PageDown"},
        {"left", "Left"}, {"right", "Right"}, {"up", "Up"}, {"down", "Down"}, {"home", "Home"},
        {"end", "End"}, {"space", "Space"}, {"tab", "Tab"}, {"esc", "Esc"}, {"escape", "Esc"},
    };
    return names;
}

bool function_key(const std::string& key) {
    return key.size() > 1 && key[0] == 'F' && std::isdigit(static_cast<unsigned char>(key[1]));
}

struct Planner {
    const Known& known;
    std::map<long, std::vector<const Row*>> under;   // parent -> its rows, in order
    std::set<long> placed;
    std::map<std::string, std::string> keys;         // key -> the item that has it
    std::vector<std::string> problems;

    void say(const Row& r, const std::string& what) { problems.push_back(named(r) + ": " + what); }

    // The key this row gets, or "" when it cannot have the one it asks for. The
    // rows on screen use plain keys (F2 edits a cell, Delete deletes a row), so
    // a menu may take only a key with Ctrl or Alt, or another function key.
    std::string key_of(const Row& r) {
        if (r.shortcut.empty()) return {};
        const std::string key = normal_key(r.shortcut);
        if (key.empty()) { say(r, "\"" + r.shortcut + "\" is not a key."); return {}; }
        const bool with = key.rfind("Ctrl+", 0) == 0 || key.rfind("Alt+", 0) == 0;
        const std::string last = key.rfind("Shift+", 0) == 0 ? key.substr(6) : key;
        if (!with && (!function_key(last) || last == "F2")) {
            say(r, "a menu cannot use " + r.shortcut + ", because lists and boxes use it. Add Ctrl or Alt.");
            return {};
        }
        const auto [it, fresh] = keys.emplace(key, plain(r.caption));
        if (!fresh) { say(r, r.shortcut + " is already used by \"" + it->second + "\"."); return {}; }
        return key;
    }

    Item item(const Row& r) {
        Item it;
        it.row = r;
        if (r.caption == "-") { it.separator = true; return it; }
        const auto a = known.find(lower(r.action));
        if (r.action.empty()) it.why = "it has no action, and no row is under it.";
        else if (a == known.end()) it.why = "this app has no action named " + r.action + ".";
        else if (a->second) it.why = a->second(r.target);
        if (it.why.empty()) it.key = key_of(r);
        else say(r, it.why);
        return it;
    }

    std::vector<Item> fill(long parent) {
        std::vector<Item> out;
        for (const Row* r : under[parent]) {
            placed.insert(r->id);
            if (r->caption.empty()) { say(*r, "it has no caption, so it is left out."); continue; }
            if (!under.count(r->id)) { out.push_back(item(*r)); continue; }
            if (!r->action.empty()) say(*r, "it has rows under it, so its action is not used.");
            Item menu;
            menu.row = *r;
            menu.under = fill(r->id);
            out.push_back(std::move(menu));
        }
        return out;
    }
};

} // namespace

Table read(const std::string& path) {
    Table t;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::path(path), ec)) {
        t.error = "There is no menu table at " + path + ".";
        return t;
    }
    try {
        xbase::DbArea area;
        area.open(path, xbase::DbArea::OpenMode::ReadOnly);
        std::map<std::string, int> at;   // column -> 1-based field
        for (std::size_t i = 0; i < area.fields().size(); ++i)
            at[lower(area.fields()[i].name)] = static_cast<int>(i) + 1;
        for (const char* need : {"menu_id", "parent_id", "ordinal", "caption", "shortcut", "action", "target", "message"})
            if (!at.count(need)) t.error += (t.error.empty() ? "" : ", ") + std::string(need);
        if (!t.error.empty()) { t.error = path + " is not a menu table. It has no column " + t.error + "."; return t; }
        const auto get = [&](const char* c) { return trim(area.get(at[c])); };
        const auto num = [&](const char* c) { return std::strtol(get(c).c_str(), nullptr, 10); };
        for (std::uint64_t n = 1; n <= area.recCount64(); ++n) {
            if (!area.gotoRec64(n) || area.isDeleted()) continue;
            t.rows.push_back({num("menu_id"), num("parent_id"), num("ordinal"), get("caption"), get("shortcut"),
                              get("action"), get("target"), get("message")});
        }
        area.close();
    } catch (const std::exception& e) {
        t.rows.clear();
        t.error = "The menu table " + path + " cannot be read: " + e.what();
        return t;
    }
    if (std::none_of(t.rows.begin(), t.rows.end(), [](const Row& r) { return r.parent == 0 && !r.caption.empty(); }))
        t.error = "The menu table " + path + " has no row for the menu bar (Parent_ID 0).";
    return t;
}

int find_screen(const std::vector<Screen>& screens, const std::string& target) {
    const std::string id = lower(trim(target)), path = path_of(target);
    if (id.empty()) return -1;
    for (std::size_t i = 0; i < screens.size(); ++i) if (lower(screens[i].id) == id) return static_cast<int>(i);
    for (std::size_t i = 0; i < screens.size(); ++i) if (path_of(screens[i].path) == path) return static_cast<int>(i);
    return -1;
}

const std::map<std::string, Takes>& actions() {
    static const std::map<std::string, Takes> all = {
        {"file.open_table", Takes::Nothing}, {"file.exit", Takes::Nothing},
        {"edit.cut", Takes::Nothing}, {"edit.copy", Takes::Nothing}, {"edit.paste", Takes::Nothing},
        {"edit.select_all", Takes::Nothing},
        {"row.edit", Takes::Nothing}, {"row.add", Takes::Nothing}, {"row.delete", Takes::Nothing},
        {"row.commit", Takes::Nothing}, {"row.rollback", Takes::Nothing},
        {"view.text_larger", Takes::Nothing}, {"view.text_smaller", Takes::Nothing},
        {"view.text_normal", Takes::Nothing},
        {"open.screen", Takes::Screen}, {"open.table", Takes::Table},
        {"help.about", Takes::Nothing}, {"help.menu", Takes::Nothing},
    };
    return all;
}

std::string normal_key(const std::string& shortcut) {
    bool ctrl = false, alt = false, shift = false;
    std::string rest = trim(shortcut);
    for (;;) {
        const auto plus = rest.find('+');
        if (plus == std::string::npos || plus == 0) break;   // the key itself; "+" can be one
        const std::string part = lower(trim(rest.substr(0, plus)));
        bool* flag = part == "ctrl" ? &ctrl : part == "alt" ? &alt : part == "shift" ? &shift : nullptr;
        if (!flag || *flag) return {};
        *flag = true;
        rest = trim(rest.substr(plus + 1));
    }
    std::string key;
    if (rest.size() == 1 && std::isgraph(static_cast<unsigned char>(rest[0])))
        key = std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(rest[0]))));
    else if (const auto n = key_names().find(lower(rest)); n != key_names().end()) key = n->second;
    else if (rest.size() > 1 && rest.size() < 4 && (rest[0] == 'F' || rest[0] == 'f') &&
             std::all_of(rest.begin() + 1, rest.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
        const int n = std::atoi(rest.c_str() + 1);
        if (n >= 1 && n <= 24) key = "F" + std::to_string(n);
    }
    if (key.empty()) return {};
    return std::string(ctrl ? "Ctrl+" : "") + (alt ? "Alt+" : "") + (shift ? "Shift+" : "") + key;
}

Plan plan(const std::vector<Row>& rows, const Known& known) {
    Planner b{known, {}, {}, {}, {}};
    std::map<long, const Row*> by_id;
    std::vector<const Row*> order;
    for (const Row& r : rows) {
        if (r.id == 0) { b.say(r, "it has no Menu_ID, so it is left out."); continue; }
        if (!by_id.emplace(r.id, &r).second) { b.say(r, "another row has the same Menu_ID, so it is left out."); continue; }
        order.push_back(&r);
    }
    std::stable_sort(order.begin(), order.end(), [](const Row* x, const Row* y) {
        return std::pair(x->ordinal, x->id) < std::pair(y->ordinal, y->id);
    });
    for (const Row* r : order) b.under[r->parent].push_back(r);

    Plan out;
    for (const Row* r : std::vector<const Row*>(b.under[0])) {
        b.placed.insert(r->id);
        if (r->caption.empty() || r->caption == "-") { b.say(*r, "a menu on the bar needs a caption, so it is left out."); continue; }
        if (!b.under.count(r->id)) { b.say(*r, "a menu on the bar needs rows under it, so it is left out."); continue; }
        if (!r->action.empty()) b.say(*r, "it has rows under it, so its action is not used.");
        Item menu;
        menu.row = *r;
        menu.under = b.fill(r->id);
        out.bar.push_back(std::move(menu));
    }
    // Left over: under a row that is not there, or under each other in a ring.
    for (const Row* r : order)
        if (!b.placed.count(r->id))
            b.say(*r, by_id.count(r->parent) ? "the row it is under (" + std::to_string(r->parent) + ") is not on the menu, so it is left out."
                                             : "there is no row " + std::to_string(r->parent) + " for it to be under, so it is left out.");
    out.problems = std::move(b.problems);
    return out;
}

std::vector<std::string> advice(const std::vector<Row>& rows, const std::vector<Screen>& screens) {
    std::vector<std::string> out;
    std::map<std::pair<long, char>, std::string> letters;
    for (const Row& r : rows) {
        const auto a = actions().find(lower(r.action));
        if (a != actions().end() && a->second == Takes::Nothing && !r.target.empty())
            out.push_back(named(r) + ": " + r.action + " does not use a target.");
        if (a != actions().end() && a->second == Takes::Screen) {
            const int at = find_screen(screens, r.target);
            if (at >= 0 && lower(screens[static_cast<std::size_t>(at)].id) != lower(trim(r.target)))
                out.push_back(named(r) + ": its target \"" + r.target + "\" is a tab caption, which can change. Use the screen's id, " +
                              screens[static_cast<std::size_t>(at)].id + ".");
        }
        for (std::size_t i = 0; i + 1 < r.caption.size(); ++i) {
            if (r.caption[i] != '&') continue;
            const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(r.caption[++i])));
            if (c == '&') continue;
            const auto [it, fresh] = letters.emplace(std::pair(r.parent, c), plain(r.caption));
            if (!fresh) out.push_back(named(r) + ": its underlined letter " + c + " is also used by " + it->second + " in the same menu.");
            break;
        }
    }
    return out;
}

} // namespace uidef::menu
