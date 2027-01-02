// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: a moment in a person's time zone, by the system's own zone data
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental
#include "uidef_zone.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <utility>

#include "xindex/datetime_key.hpp"

#if defined(_MSC_VER) || (defined(_GLIBCXX_RELEASE) && _GLIBCXX_RELEASE >= 13)
#define UIDEF_ZONES 1   // the library has the C++20 zones
#endif

namespace uidef::zone {
namespace {

using Seconds = std::chrono::sys_seconds;

#ifdef UIDEF_ZONES
const std::chrono::time_zone* find(const std::string& name) {
    try { return std::chrono::locate_zone(name); } catch (const std::exception&) { return nullptr; }
}

// Windows lists these places by the name they had before (the time zone database's
// "backward" file; gui/web/lib/zone.js has the same list, for browsers).
constexpr std::pair<const char*, const char*> kPresent[] = {
    {"Africa/Asmera", "Africa/Asmara"}, {"America/Buenos_Aires", "America/Argentina/Buenos_Aires"},
    {"America/Catamarca", "America/Argentina/Catamarca"}, {"America/Cordoba", "America/Argentina/Cordoba"},
    {"America/Jujuy", "America/Argentina/Jujuy"}, {"America/Mendoza", "America/Argentina/Mendoza"},
    {"America/Coral_Harbour", "America/Atikokan"}, {"America/Godthab", "America/Nuuk"},
    {"America/Indianapolis", "America/Indiana/Indianapolis"}, {"America/Louisville", "America/Kentucky/Louisville"},
    {"Asia/Calcutta", "Asia/Kolkata"}, {"Asia/Katmandu", "Asia/Kathmandu"},
    {"Asia/Rangoon", "Asia/Yangon"}, {"Asia/Saigon", "Asia/Ho_Chi_Minh"},
    {"Atlantic/Faeroe", "Atlantic/Faroe"}, {"Europe/Kiev", "Europe/Kyiv"},
    {"Pacific/Enderbury", "Pacific/Kanton"}, {"Pacific/Ponape", "Pacific/Pohnpei"},
    {"Pacific/Truk", "Pacific/Chuuk"}};
#endif

// How far the zone's clocks are from UTC at that moment, in seconds.
long offset(const std::string& zone, Seconds at) {
#ifdef UIDEF_ZONES
    if (const auto* z = zone == "UTC" ? nullptr : find(zone)) return static_cast<long>(z->get_info(at).offset.count());
#else
    (void)zone; (void)at;
#endif
    return 0;
}

// UTC, UTC-8, UTC+5:30
std::string difference(long seconds) {
    if (seconds == 0) return "UTC";
    const long minutes = std::labs(seconds) / 60;
    std::string out = (seconds < 0 ? "UTC-" : "UTC+") + std::to_string(minutes / 60);
    if (minutes % 60) out += (minutes % 60 < 10 ? ":0" : ":") + std::to_string(minutes % 60);
    return out;
}

} // namespace

bool listed() {
#ifdef UIDEF_ZONES
    static const bool is = [] { try { return !std::chrono::get_tzdb().zones.empty(); } catch (const std::exception&) { return false; } }();
    return is;
#else
    return false;
#endif
}

bool known(const std::string& s) {
#ifdef UIDEF_ZONES
    if (listed()) return s == "UTC" || find(s) != nullptr;
#endif
    return s == "UTC" || (s.find('/') != std::string::npos && s.front() != '/' && s.back() != '/' &&
                          std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '/' || c == '_' || c == '-' || c == '+'; }));
}

std::string present_name(const std::string& name) {
#ifdef UIDEF_ZONES
    if (const auto* z = name == "UTC" || !listed() ? nullptr : find(name)) {
        const std::string is(z->name());
        for (const auto& [before, now] : kPresent) if (is == before && find(now)) return now;
        return is;
    }
#endif
    return name;
}

std::vector<std::string> names() {
    std::vector<std::string> out;
#ifdef UIDEF_ZONES
    if (listed())
        for (const auto& z : std::chrono::get_tzdb().zones) {
            const std::string name = present_name(std::string(z.name()));
            if (name.find('/') != std::string::npos && name.rfind("Etc/", 0) != 0 && name.rfind("SystemV/", 0) != 0) out.push_back(name);
        }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
#endif
    out.insert(out.begin(), "UTC");
    return out;
}

std::string computer() {
    if (const char* said = std::getenv("TZ"); said && *said) {   // what this one program was told
        const std::string name = *said == ':' ? said + 1 : said;
        if (known(name)) return present_name(name);
    }
#ifdef UIDEF_ZONES
    try { if (listed()) return std::string(std::chrono::current_zone()->name()); } catch (const std::exception&) {}
#endif
    return {};
}

std::string chosen(const std::string& app, const std::string& computer, const std::string& person) {
    if (!person.empty() && known(person)) return person;
    const std::string& own = app == "auto" ? computer : app;
    return !own.empty() && known(own) ? own : "UTC";
}

std::string title(const std::string& name) {
    const std::string is = difference(offset(name, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())));
    if (is == name) return name;
    std::string out = name;
    std::replace(out.begin(), out.end(), '_', ' ');
    return out + " (" + is + ")";
}

bool is_moment(const std::string& picture) {
    std::string codes, places = picture;
    if (!picture.empty() && picture[0] == '@') {
        const auto space = picture.find(' ');
        codes = picture.substr(1, space == std::string::npos ? space : space - 1);
        places = space == std::string::npos ? "" : picture.substr(space + 1);
    }
    if (codes.find_first_of("Dd") != std::string::npos) return false;
    return places.empty() || std::count_if(places.begin(), places.end(), [](char c) { return std::string("9#AaNnLlXx!").find(c) != std::string::npos; }) > 8;
}

// The engine's own code reads the field and writes the moved time back (xindex::dtkey,
// the key of a T field: a day number and the milliseconds of that day).
std::string shown(const std::string& stored, const std::string& picture, const std::string& zone, const cli::picture::Style& style) {
    namespace dt = xindex::dtkey;
    std::string plain;   // the server's "20261231 21:45:05" as x64base holds it
    for (const char c : stored) if (c != ' ' && c != ':') plain += c;
    std::int32_t day = 0;
    std::uint32_t ms = 0;
    bool inexact = false;
    if (!dt::parse(plain, day, ms, inexact)) return stored;
    constexpr std::int64_t kDay = 86400000, kEpochDay = 2440588;   // the day number of 1970-01-01
    const std::int64_t utc = (day - kEpochDay) * kDay + ms;
    const long off = offset(zone, std::chrono::floor<std::chrono::seconds>(std::chrono::sys_time<std::chrono::milliseconds>(std::chrono::milliseconds(utc))));
    const std::int64_t local = utc + off * 1000LL + kEpochDay * kDay;
    std::string key, now;
    dt::detail::put_be32(key, static_cast<std::uint32_t>(local / kDay));
    dt::detail::put_be32(key, static_cast<std::uint32_t>(local % kDay));
    if (!dt::key_text(key, now)) return stored;
    now.resize(14);      // whole seconds, as the lists always showed
    const std::string out = picture.empty()
        ? cli::picture::apply_for_type(now.substr(0, 8), 'D', "@D", style) + " " + now.substr(8, 2) + ":" + now.substr(10, 2) + ":" + now.substr(12, 2)
        : cli::picture::apply_for_type(now, 'T', picture, style);
    return out + " " + difference(off);
}

} // namespace uidef::zone
