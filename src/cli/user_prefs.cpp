// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: saved member preferences at the console (USER PREF, and their effect at USER LOGIN)
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: supported

// src/cli/user_prefs.cpp
// Which settings a member can save, and how each one takes effect. Storage and the
// "only your own" rule are in src/identity (SYSPREF, set_preference).
//
// To add a preference, add a row to kPrefs. A setting belongs here only if its own command
// already works for the session.

#include "user_prefs.hpp"

#include "cli/settings.hpp"
#include "colors.hpp"
#include "identity/identity_admin.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

bool message_locale_from_text(const std::string& text, std::string& locale);   // cmd_set.cpp

namespace cli::user_prefs {

namespace {

using dottalk::identity::AdminResult;
using dottalk::identity::MemberPref;

std::string upcase(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    const std::size_t b = s.find_first_not_of(" \t\r");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r") - b + 1);
}

// COLOR itself takes an unknown name as DEFAULT. A saved value is checked, so a typing
// mistake is refused instead of being kept.
bool parse_color(const std::string& text, std::string& value) {
    value = upcase(text);
    if (value == "DEFAULT") return true;
    return value.find('/') == std::string::npos &&
           dli::colors::parseTheme(value) != dli::colors::Theme::Default;
}

std::string current_color() {
    using dli::colors::Theme;
    static const std::pair<Theme, const char*> kNames[] = {
        {Theme::Black, "BLACK"}, {Theme::Blue, "BLUE"}, {Theme::Green, "GREEN"},
        {Theme::Cyan, "CYAN"}, {Theme::Red, "RED"}, {Theme::Magenta, "MAGENTA"},
        {Theme::Brown, "BROWN"}, {Theme::LightGray, "GRAY"}, {Theme::DarkGray, "DARKGRAY"},
        {Theme::BrightBlue, "BRIGHTBLUE"}, {Theme::BrightGreen, "BRIGHTGREEN"},
        {Theme::BrightCyan, "BRIGHTCYAN"}, {Theme::BrightRed, "BRIGHTRED"},
        {Theme::BrightMagenta, "BRIGHTMAGENTA"}, {Theme::Yellow, "AMBER"}, {Theme::White, "WHITE"},
    };
    for (const auto& [theme, name] : kNames)
        if (dli::colors::currentTheme() == theme) return name;
    return "DEFAULT";
}

struct Pref {
    const char* name;
    const char* values;                                        // for the refusal text
    bool (*parse)(const std::string& text, std::string& value);
    std::string (*current)();
    void (*apply)(const std::string& value);
};

const Pref kPrefs[] = {
    {"LANGUAGE", "en-US, es, fr, de, it, pt-BR, nl (or reserved: ru, uk, ja, zh-CN, zh-TW, ko)", message_locale_from_text,
     [] { return Settings::instance().message_locale; },
     [](const std::string& v) { Settings::instance().message_locale = v; }},
    {"COLOR", "DEFAULT, GREEN, AMBER, or another COLOR name", parse_color, current_color,
     [](const std::string& v) { dli::colors::applyTheme(dli::colors::parseTheme(v)); }},
};

const Pref* find_pref(const std::string& name) {
    const std::string n = upcase(name);
    for (const Pref& p : kPrefs)
        if (n == p.name || (n == "LOCALE" && std::string(p.name) == "LANGUAGE")) return &p;
    return nullptr;
}

std::string pref_names() {
    std::string out;
    for (const Pref& p : kPrefs) out += (out.empty() ? "" : ", ") + std::string(p.name);
    return out;
}

// What each setting was before a preference replaced it, and what replaced it.
struct Change { std::string before, applied; };
std::map<std::string, Change> g_changes;

void put_in_effect(const Pref& p, const std::string& value) {
    const std::string now = p.current();
    const auto it = g_changes.find(p.name);
    const std::string before = (it != g_changes.end() && it->second.applied == now) ? it->second.before : now;
    p.apply(value);
    g_changes[p.name] = {before, p.current()};
}

void undo(const Pref& p) {
    const auto it = g_changes.find(p.name);
    if (it == g_changes.end()) return;
    if (p.current() == it->second.applied && it->second.applied != it->second.before)
        p.apply(it->second.before);
    g_changes.erase(it);
}

void usage() {
    std::cout << "USER PREF [LIST]              your saved preferences\n"
              << "USER PREF SET <name> <value>  save one and use it now\n"
              << "USER PREF CLEAR <name>        forget one\n"
              << "USER PREF APPLY               use the saved ones now (a login inside a script does not)\n"
              << "  names: " << pref_names() << "\n";
}

void list() {
    std::vector<MemberPref> saved;
    const AdminResult r = dottalk::identity::preferences(saved);
    if (!r.ok) { std::cout << "USER PREF: " << r.message << "\n"; return; }
    std::cout << "Preferences of " << r.message << "\n";
    for (const Pref& p : kPrefs) {
        const auto it = std::find_if(saved.begin(), saved.end(),
                                     [&](const MemberPref& m) { return m.name == p.name; });
        std::cout << "  " << p.name << " : " << (it == saved.end() ? "(not set)" : it->value)
                  << "   now " << p.current() << "\n";
    }
}

} // namespace

void apply_saved() {
    std::vector<MemberPref> saved;
    const AdminResult r = dottalk::identity::preferences(saved);
    if (!r.ok) { std::cout << "USER PREF: " << r.message << "\n"; return; }
    std::string line;
    for (const MemberPref& m : saved) {
        // A name or value this program does not know may come from a newer one: leave it be.
        const Pref* p = find_pref(m.name);
        std::string value;
        if (!p || !p->parse(m.value, value)) continue;
        put_in_effect(*p, value);
        line += (line.empty() ? "" : ", ") + std::string(p->name) + " " + value;
    }
    if (!line.empty()) std::cout << "USER PREF: using your saved " << line << "\n";
}

void restore_session() {
    for (const Pref& p : kPrefs) undo(p);
}

void command(std::istringstream& args) {
    std::string verb, name, text;
    args >> verb;
    verb = upcase(verb);
    if (verb.empty() || verb == "LIST") { list(); return; }
    if (verb == "APPLY") { apply_saved(); return; }
    if (verb != "SET" && verb != "CLEAR") { usage(); return; }

    args >> name;
    std::getline(args, text);
    text = trim(text);
    if (name.empty()) { usage(); return; }
    const Pref* p = find_pref(name);
    if (!p) {
        std::cout << "USER PREF: refused: no preference named " << upcase(name)
                  << " (names: " << pref_names() << ")\n";
        return;
    }

    std::string value;
    if (verb == "SET") {
        if (upcase(text.substr(0, 3)) == "TO ") text = trim(text.substr(3));
        if (text.empty() || !p->parse(text, value)) {
            std::cout << "USER PREF: refused: " << p->name << " takes " << p->values << "; nothing saved\n";
            return;
        }
    }
    const AdminResult r = dottalk::identity::set_preference(p->name, value);
    if (!r.ok) { std::cout << "USER PREF: refused: " << r.message << "\n"; return; }
    if (value.empty()) {
        undo(*p);
        std::cout << "USER PREF: " << p->name << " cleared; now " << p->current() << "\n";
    } else {
        put_in_effect(*p, value);
        std::cout << "USER PREF: " << p->name << " " << value << " " << r.message << "\n";
    }
}

} // namespace cli::user_prefs
