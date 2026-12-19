// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: cli::lms
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental
//
// AIF-198 C0: shared core of the LMS read adapters. See lms_core.hpp.
// Moved from src/cli/cmd_moodle.cpp (AIF-197) with the command keyword and
// product name made parameters; MOODLE's output is unchanged.

#include "cli/lms/lms_core.hpp"

#include "cli/append_fence.hpp"
#include "cli/console_secret.hpp"
#include "cli/external_process_policy.hpp"
#include "cli/net/http_client.hpp"
#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "selfdoc/event_record.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/fields.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <thread>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <wincrypt.h>
#  pragma comment(lib, "crypt32.lib")
#else
#  include <sys/stat.h>
#endif

using xbase::DbArea;
using nlohmann::json;
namespace fs = std::filesystem;

namespace cli::lms {

namespace {
constexpr const char* kDpapiMagic = "X64BASE-DPAPI-1\n";

std::string read_all(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// --- minimal base64 for the DPAPI blob ---
const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

[[maybe_unused]] std::string b64_encode(const std::string& in)
{
    std::string out;
    int val = 0, bits = -6;
    for (unsigned char c : in) {
        val = (val << 8) + c; bits += 8;
        while (bits >= 0) { out.push_back(kB64[(val >> bits) & 0x3F]); bits -= 6; }
    }
    if (bits > -6) out.push_back(kB64[((val << 8) >> (bits + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

[[maybe_unused]] std::string b64_decode(const std::string& in)
{
    std::string out;
    int val = 0, bits = -8;
    for (unsigned char c : in) {
        const char* p = std::strchr(kB64, c);
        if (c == '=' || !p || !c) continue;
        val = (val << 6) + static_cast<int>(p - kB64); bits += 6;
        if (bits >= 0) { out.push_back(static_cast<char>((val >> bits) & 0xFF)); bits -= 8; }
    }
    return out;
}

std::string V(const Provider& p) { return p.verb; }
} // namespace

// ---------------------------------------------------------------------------
// Text

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool all_digits(const std::string& s)
{
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
}

void say(const Provider& p, const std::string& line) { std::cout << p.verb << " " << line << "\n"; }

// ---------------------------------------------------------------------------
// State: one remembered site; one token file per site.

fs::path state_dir(const Provider& p)
{
    if (const char* s = std::getenv(p.state_env); s && *s) return fs::path(s);
    if (const char* l = std::getenv("LOCALAPPDATA"); l && *l) return fs::path(l) / "x64base" / p.dir;
    const char* h = std::getenv("HOME");
    return fs::path(h ? h : ".") / ".local" / "share" / "x64base" / p.dir;
}

fs::path site_file(const Provider& p) { return state_dir(p) / "site.txt"; }

fs::path token_file(const Provider& p, const Site& s) { return state_dir(p) / (s.slug + ".token"); }

bool make_site(const std::string& raw, Site& out, std::string& err)
{
    std::string url = trim(raw);
    while (!url.empty() && url.back() == '/') url.pop_back();
    cli::net::UrlParts u;
    if (!cli::net::parse_url(url, u, err)) return false;
    if (u.path_and_query.find('?') != std::string::npos) { err = "site URL must not carry a query"; return false; }
    out.loopback = cli::net::is_loopback_host(u.host);
    if (!u.secure && !out.loopback) {
        err = "only https sites are accepted (plain http only for localhost, 127.0.0.1 or ::1)";
        return false;
    }
    out.url = url;
    std::string slug;
    for (char c : lower(u.host)) slug.push_back(std::isalnum(static_cast<unsigned char>(c)) ? c : '-');
    const unsigned def = u.secure ? 443u : 80u;
    if (u.port != def) slug += "-" + std::to_string(u.port);
    out.slug = slug;
    return true;
}

// <site_env>, when set, overrides site.txt for this process only and writes
// nothing. The MOODLERO regression uses it so a test run never changes the
// site the operator chose; a script or CI job can use it the same way.
const char* site_override(const Provider& p)
{
    if (!p.site_env) return nullptr;
    const char* s = std::getenv(p.site_env);
    return (s && *s) ? s : nullptr;
}

bool load_site(const Provider& p, Site& out, std::string& err)
{
    if (const char* o = site_override(p)) return make_site(o, out, err);
    std::ifstream in(site_file(p));
    std::string line;
    if (!in || !std::getline(in, line) || trim(line).empty()) {
        err = "no site set -- run " + V(p) + " SITE <url> first";
        return false;
    }
    return make_site(line, out, err);
}

TokenKind load_protected(const Provider& p, const fs::path& path, std::string& text, std::string& err,
                         const std::string& redo)
{
    text.clear();
    std::error_code ec;
    if (!fs::exists(path, ec)) return TokenKind::None;
    const std::string raw = read_all(path);
    if (raw.rfind(kDpapiMagic, 0) == 0) {
#ifdef _WIN32
        const std::string blob = b64_decode(raw.substr(std::strlen(kDpapiMagic)));
        DATA_BLOB in{static_cast<DWORD>(blob.size()),
                     reinterpret_cast<BYTE*>(const_cast<char*>(blob.data()))};
        DATA_BLOB plain_blob{};
        if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &plain_blob)) {
            err = path.filename().string() + " could not be decrypted for this Windows user -- run " + redo + " again";
            return TokenKind::None;
        }
        text.assign(reinterpret_cast<char*>(plain_blob.pbData), plain_blob.cbData);
        SecureZeroMemory(plain_blob.pbData, plain_blob.cbData);
        LocalFree(plain_blob.pbData);
        return TokenKind::Protected;
#else
        (void)p; (void)redo;
        err = path.filename().string() + " is DPAPI-encrypted (written on Windows) and cannot be read here";
        return TokenKind::None;
#endif
    }
    text = trim(raw);
    if (text.empty()) return TokenKind::None;
    return TokenKind::Plain;
}

bool save_protected(const Provider& p, const fs::path& path, const std::string& text, std::string& err)
{
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::string content;
#ifdef _WIN32
    DATA_BLOB in{static_cast<DWORD>(text.size()),
                 reinterpret_cast<BYTE*>(const_cast<char*>(text.data()))};
    DATA_BLOB enc{};
    if (!CryptProtectData(&in, p.dpapi_desc, nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &enc)) {
        err = "DPAPI could not encrypt " + path.filename().string();
        return false;
    }
    content = std::string(kDpapiMagic) +
              b64_encode(std::string(reinterpret_cast<char*>(enc.pbData), enc.cbData)) + "\n";
    LocalFree(enc.pbData);
#else
    (void)p.dpapi_desc;
    content = text + "\n";
#endif
    const fs::path tmp = path.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) { err = "cannot write " + tmp.string(); return false; }
#ifndef _WIN32
        ::chmod(tmp.c_str(), S_IRUSR | S_IWUSR);
#endif
        out << content;
        if (!out) { err = "cannot write " + tmp.string(); return false; }
    }
    std::fill(content.begin(), content.end(), '\0');
    fs::rename(tmp, path, ec);
    if (ec) { err = "cannot replace " + path.string() + ": " + ec.message(); return false; }
    return true;
}

TokenKind load_token(const Provider& p, const Site& s, std::string& token, std::string& err)
{
    const TokenKind k = load_protected(p, token_file(p, s), token, err, V(p) + " TOKEN SET");
    if (k == TokenKind::None && !err.empty()) err = "the token file: " + err;
    return k;
}

bool save_token(const Provider& p, const Site& s, const std::string& token, std::string& err)
{
    return save_protected(p, token_file(p, s), token, err);
}

// ---------------------------------------------------------------------------
// Token expiry (Provider::asks_expiry)

fs::path expiry_file(const Provider& p, const Site& s) { return state_dir(p) / (s.slug + ".expires"); }

std::string load_expiry(const Provider& p, const Site& s)
{
    if (!p.asks_expiry) return {};
    std::ifstream in(expiry_file(p, s));
    std::string line;
    if (!in || !std::getline(in, line)) return {};
    line = trim(line);
    return valid_date(line) ? line : std::string();
}

namespace {
// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
long long days_from_civil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}
} // namespace

bool valid_date(const std::string& v)
{
    if (v.size() != 10 || v[4] != '-' || v[7] != '-') return false;
    for (std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u})
        if (!std::isdigit(static_cast<unsigned char>(v[i]))) return false;
    const int y = std::stoi(v.substr(0, 4)), m = std::stoi(v.substr(5, 2)), d = std::stoi(v.substr(8, 2));
    if (y < 2000 || y > 2199 || m < 1 || m > 12 || d < 1) return false;
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return d <= kDays[m - 1] + ((m == 2 && leap) ? 1 : 0);
}

int days_until(const std::string& v)
{
    if (!valid_date(v)) return kNoExpiry;
    const long long then = days_from_civil(std::stoi(v.substr(0, 4)), static_cast<unsigned>(std::stoi(v.substr(5, 2))),
                                           static_cast<unsigned>(std::stoi(v.substr(8, 2))));
    const long long today = static_cast<long long>(std::time(nullptr)) / 86400;
    return static_cast<int>(then - today);
}

// ---------------------------------------------------------------------------
// Gates

bool identity_ok(const Provider& p, const std::string& what)
{
    const auto d = dottalk::identity::agent_permitted(kPerm);
    if (!d.allowed()) {
        say(p, what + ": refused for " + dottalk::identity::acting_member_key() + " -- " + d.reason +
            " (" + V(p) + " " + p.free_verbs + " need no permission)");
        return false;
    }
    return true;
}

bool network_ok(const Provider& p, const std::string& what)
{
    if (!identity_ok(p, what)) return false;
    if (!cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS") ||
        !cli::security::env_truthy("DOTTALK_ALLOW_NETWORK")) {
        say(p, what + ": network is off -- set DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1");
        return false;
    }
    return cli::security::authorize_external_process((V(p) + " " + what).c_str(), true);
}

bool token_credentials(const Provider& p, const std::string& what, const Site& site, std::string& token)
{
    std::string err;
    const TokenKind kind = load_token(p, site, token, err);
    if (kind == TokenKind::None) {
        say(p, what + ": " + (err.empty() ? "no token for " + site.slug + " -- run " + V(p) + " TOKEN SET" : err));
        return false;
    }
#ifdef _WIN32
    if (kind == TokenKind::Plain && !site.loopback) {
        say(p, what + ": the token file for " + site.slug +
            " is not encrypted; plain token files are accepted only for a loopback site -- run " + V(p) + " TOKEN SET");
        return false;
    }
#endif
    if (p.asks_expiry) {
        const std::string exp = load_expiry(p, site);
        const int left = days_until(exp);
        if (left != kNoExpiry && left < 0) {
            say(p, what + ": the token for " + site.slug + " expired on " + exp + " -- make a new " + p.product +
                " token and run " + V(p) + " TOKEN SET");
            return false;
        }
        if (left != kNoExpiry && left <= kExpiryWarnDays)
            say(p, what + ": note -- the token for " + site.slug + " expires on " + exp + " (" +
                std::to_string(left) + " day(s) left)");
    }
    return true;
}

bool open_credentials(const Provider& p, const std::string& what, Site& site, std::string& token)
{
    if (!network_ok(p, what)) return false;
    std::string err;
    if (!load_site(p, site, err)) { say(p, what + ": " + err); return false; }
    return token_credentials(p, what, site, token);
}

// ---------------------------------------------------------------------------
// selfdoc

void record(const Provider& p, const Site& s, const std::string& verb, const char* call_key,
            const std::string& call, int status, std::size_t rows, const std::string& result)
{
    dottalk::selfdoc::record_event("runtime", p.dir, dottalk::identity::acting_member_key(),
        V(p) + " " + verb,
        {"site=" + s.slug, std::string(call_key) + "=" + call, "http_status=" + std::to_string(status),
         "rows=" + std::to_string(rows), "result=" + result});
}

// ---------------------------------------------------------------------------
// Tables: shapes come from SCHEMAS/<dir>/<T>.schema.json (dogfood: the same
// schema_json_v1 files DDL VALIDATE/CREATE read).

fs::path schema_path(const Provider& p, const std::string& table)
{
    return dottalk::paths::get_slot(dottalk::paths::Slot::SCHEMAS) / p.dir / (table + ".schema.json");
}

fs::path table_dir(const Provider& p, const std::string& slug)
{
    return dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / "lms" / p.dir / slug;
}

bool write_table(const Provider& p, const Site& s, const std::string& table,
                 const std::vector<Row>& rows, const std::string& pulled_at, std::string& err)
{
    std::vector<xbase::dbf_create::FieldSpec> specs;
    try {
        std::ifstream in(schema_path(p, table));
        if (!in) { err = "missing schema " + schema_path(p, table).string(); return false; }
        const json j = json::parse(in, nullptr, true, true);
        for (const auto& f : j.at("fields")) {
            xbase::dbf_create::FieldSpec spec;
            spec.name = f.at("name").get<std::string>();
            const std::string t = f.at("type").get<std::string>();
            spec.type = t.empty() ? 'C' : t[0];
            spec.len = f.value("length", 0u);
            spec.dec = static_cast<std::uint8_t>(f.value("decimals", 0u));
            if (spec.type == 'T') spec.len = 8;
            if (spec.type == 'L') spec.len = 1;
            if (spec.type == 'D') spec.len = 8;
            specs.push_back(spec);
        }
    } catch (const std::exception& e) {
        err = "bad schema " + schema_path(p, table).string() + ": " + e.what();
        return false;
    }

    std::error_code ec;
    const fs::path dir = table_dir(p, s.slug);
    fs::create_directories(dir, ec);
    const fs::path path = dir / (table + ".dbf");
    fs::remove(path, ec);
    if (!xbase::dbf_create::create_dbf(path.string(), specs, xbase::dbf_create::Flavor::X64, err)) return false;

    DbArea a;
    try { a.open(path.string()); }
    catch (const std::exception& e) { err = std::string("cannot open ") + path.string() + ": " + e.what(); return false; }
    for (const Row& r : rows) {
        std::string aerr;
        if (cli::fence::append_fenced(a, &aerr) == 0) { err = "append failed on " + table + ": " + aerr; a.close(); return false; }
        for (const auto& spec : specs) {
            std::string v;
            if (spec.name == "SITE") v = s.slug;
            else if (spec.name == "PULLED_AT") v = pulled_at;
            else if (auto it = r.find(spec.name); it != r.end()) v = it->second;
            else continue;
            if (spec.type == 'C' && v.size() > spec.len) v.resize(spec.len);
            const int idx = fields::findFieldCI(a, spec.name.c_str());
            if (idx >= 0) a.set(idx + 1, v);
        }
        if (!a.writeCurrent()) { err = "write failed on " + table; a.close(); return false; }
    }
    a.close();
    return true;
}

// ---------------------------------------------------------------------------
// Time

std::string now_stamp()
{
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y%m%d%H%M%S", &tm);
    return buf;
}

std::string unix_to_stamp(long long secs)
{
    if (secs <= 0) return {};
    const std::time_t t = static_cast<std::time_t>(secs);
    std::tm tm{};
#ifdef _WIN32
    if (gmtime_s(&tm, &t) != 0) return {};
#else
    if (!gmtime_r(&t, &tm)) return {};
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y%m%d%H%M%S", &tm);
    return buf;
}

// 20261220032132 -> 2026-12-20 03:21 UTC, for the printed lists only.
std::string show_stamp(const std::string& st)
{
    if (st.size() != 14) return st.empty() ? std::string("-") : st;
    return st.substr(0, 4) + "-" + st.substr(4, 2) + "-" + st.substr(6, 2) + " " + st.substr(8, 2) + ":" +
           st.substr(10, 2) + " UTC";
}

// ---------------------------------------------------------------------------
// JSON

std::string jtext(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key)) return {};
    const json& v = o[key];
    if (v.is_null()) return {};
    if (v.is_string()) return v.get<std::string>();
    if (v.is_boolean()) return v.get<bool>() ? "T" : "F";
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    if (v.is_number()) { std::ostringstream ss; ss << v.get<double>(); return ss.str(); }
    return v.dump();
}

long long jint(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key)) return 0;
    const json& v = o[key];
    if (v.is_number()) return v.get<long long>();
    if (v.is_string()) { try { return std::stoll(v.get<std::string>()); } catch (...) { return 0; } }
    if (v.is_boolean()) return v.get<bool>() ? 1 : 0;
    return 0;
}

std::string jtime(const json& o, const char* key) { return unix_to_stamp(jint(o, key)); }

std::string jbool(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key) || o[key].is_null()) return {};
    return jint(o, key) ? "T" : "F";
}

std::string plain(const std::string& html, std::size_t max_len)
{
    std::string out;
    bool in_tag = false, space = false;
    for (char c : html) {
        if (c == '<') { in_tag = true; continue; }
        if (c == '>') { in_tag = false; space = true; continue; }
        if (in_tag) continue;
        if (std::isspace(static_cast<unsigned char>(c))) { space = true; continue; }
        if (space && !out.empty()) out.push_back(' ');
        space = false;
        out.push_back(c);
    }
    static const std::pair<const char*, const char*> kEntities[] = {
        {"&nbsp;", " "}, {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}};
    for (const auto& e : kEntities) {
        for (std::size_t at = out.find(e.first); at != std::string::npos; at = out.find(e.first, at + 1))
            out.replace(at, std::strlen(e.first), e.second);
    }
    if (out.size() > max_len) out.resize(max_len);
    return out;
}

// ---------------------------------------------------------------------------
// Shared local verbs (no network)

fs::path outbox_dir()
{
    if (const char* q = std::getenv("X64BASE_LMS_OUTBOX"); q && *q) return fs::path(q);
    // DATA is <repo>/dottalkpp/data; the LabTalk LMS outbox is <repo>/labtalk/lms/queue/outbox.
    return dottalk::paths::get_slot(dottalk::paths::Slot::DATA).parent_path().parent_path() /
           "labtalk" / "lms" / "queue" / "outbox";
}

void do_outbox(const Provider& p)
{
    const fs::path q = outbox_dir();
    std::error_code ec;
    if (!fs::is_directory(q, ec)) { say(p, "OUTBOX: no LabTalk LMS outbox at " + q.string() + " (nothing queued)"); return; }
    std::size_t n = 0;
    for (const auto& e : fs::directory_iterator(q, ec)) if (e.is_regular_file() && e.path().extension() == ".json") ++n;
    say(p, "OUTBOX: " + std::to_string(n) + " queued message(s) in " + q.string() + " (local only; nothing is sent)");
}

void do_status(const Provider& p, const std::vector<const char*>& tables,
               const std::function<void(const Site&)>& extra)
{
    Site site; std::string err;
    const bool have_site = load_site(p, site, err);
    say(p, "STATUS");
    std::cout << "  site        : " << (have_site ? site.url + "  (" + site.slug + ")" : "(none) -- " + V(p) + " SITE <url>")
              << (site_override(p) ? std::string("  [from ") + p.site_env + "]" : std::string()) << "\n";
    if (!have_site && site_override(p)) std::cout << "                " << err << "\n";
    if (have_site) {
        std::string tok, terr;
        const TokenKind k = load_token(p, site, tok, terr);
        std::string what = "none -- " + V(p) + " TOKEN SET";
        if (k == TokenKind::Protected) what = "present (DPAPI, current Windows user)";
        if (k == TokenKind::Plain)
            what = site.loopback ? "present (plain file; local sandbox)"
#ifdef _WIN32
                                 : "present but NOT encrypted -- refused for this site; run " + V(p) + " TOKEN SET";
#else
                                 : "present (plain file, mode 0600; no DPAPI on this platform)";
#endif
        if (k == TokenKind::None && !terr.empty()) what = terr;
        std::fill(tok.begin(), tok.end(), '\0');
        std::cout << "  token       : " << what << "\n";
        std::cout << "  token file  : " << token_file(p, site).string() << "\n";
        if (p.asks_expiry && k != TokenKind::None) {
            const std::string exp = load_expiry(p, site);
            const int left = days_until(exp);
            std::string line = "not recorded (TOKEN SET asks for it)";
            if (left != kNoExpiry)
                line = left < 0 ? exp + " -- EXPIRED; make a new token and run " + V(p) + " TOKEN SET"
                     : exp + " (" + std::to_string(left) + " day(s) left" + (left <= kExpiryWarnDays ? "; renew soon)" : ")");
            std::cout << "  expires     : " << line << "\n";
        }
        if (extra) extra(site);
        std::cout << "  tables      : " << table_dir(p, site.slug).string() << "\n";
        for (const char* t : tables) {
            const fs::path tp = table_dir(p, site.slug) / (std::string(t) + ".dbf");
            std::error_code ec;
            if (!fs::exists(tp, ec)) continue;
            std::cout << "                " << t << " (" << fs::file_size(tp, ec) << " bytes)\n";
        }
    }
    const bool host = cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS");
    const bool net = cli::security::env_truthy("DOTTALK_ALLOW_NETWORK");
    std::cout << "  network     : " << ((host && net) ? "on" : "off (DOTTALK_ALLOW_HOST_COMMANDS and DOTTALK_ALLOW_NETWORK)") << "\n";
    const auto d = dottalk::identity::agent_permitted(kPerm);
    std::cout << "  identity    : " << dottalk::identity::acting_member_key() << " -- "
              << (d.allowed() ? "may use network verbs" : "network verbs refused (" + d.reason + ")") << "\n";
    std::cout << "  http client : " << cli::net::backend_name() << "\n";
    std::cout << "  outbox      : " << outbox_dir().string() << "\n";
}

void do_site(const Provider& p, std::istringstream& S)
{
    std::string url;
    if (!(S >> url)) {
        Site s; std::string err;
        if (load_site(p, s, err)) say(p, "SITE: " + s.url + (site_override(p) ? std::string(" (from ") + p.site_env + ")" : std::string()));
        else say(p, "SITE: " + err);
        return;
    }
    if (!identity_ok(p, "SITE")) return;
    Site s; std::string err;
    if (!make_site(url, s, err)) { say(p, "SITE: " + err); return; }
    std::error_code ec;
    fs::create_directories(state_dir(p), ec);
    std::ofstream out(site_file(p), std::ios::trunc);
    out << s.url << "\n";
    if (!out) { say(p, "SITE: cannot write " + site_file(p).string()); return; }
    say(p, "SITE: " + s.url + " (" + s.slug + ")");
    if (site_override(p)) say(p, std::string("SITE: note -- ") + p.site_env + " is set and wins in this process");
    std::string tok;
    if (load_token(p, s, tok, err) == TokenKind::None) say(p, "SITE: no token yet -- run " + V(p) + " TOKEN SET");
    std::fill(tok.begin(), tok.end(), '\0');
}

void do_token(const Provider& p, std::istringstream& S,
              const std::function<bool(const std::string&)>& shape_ok, const std::string& shape_hint)
{
    std::string sub;
    S >> sub;
    sub = upper(sub);
    if (sub != "SET" && sub != "CLEAR") { say(p, "TOKEN: expected TOKEN SET or TOKEN CLEAR"); return; }
    if (!identity_ok(p, "TOKEN")) return;
    Site s; std::string err;
    if (!load_site(p, s, err)) { say(p, "TOKEN: " + err); return; }
    if (sub == "CLEAR") {
        std::error_code ec;
        const bool had = fs::remove(token_file(p, s), ec);
        fs::remove(expiry_file(p, s), ec);
        say(p, std::string("TOKEN CLEAR: ") + (had ? "removed the token for " : "no token stored for ") + s.slug);
        return;
    }
    std::string rest;
    std::getline(S, rest);
    if (!trim(rest).empty()) {
        say(p, "TOKEN SET: refused -- a token typed on the command line lands in scrollback and transcripts; "
               "run " + V(p) + " TOKEN SET and paste it at the prompt");
        return;
    }
    if (!cli::console::can_prompt_for_secret()) {
        say(p, "TOKEN SET: needs an interactive console (no-echo prompt); not available in a script");
        return;
    }
    std::string token;
    const std::string prompt = std::string(p.product) + " token (input hidden): ";
    if (!cli::console::read_secret_no_echo(prompt.c_str(), token)) {
        say(p, "TOKEN SET: could not read the token without echo; nothing saved");
        return;
    }
    token = trim(token);
    if (!shape_ok(token)) {
        std::fill(token.begin(), token.end(), '\0');
        say(p, "TOKEN SET: that does not look like a " + std::string(p.product) + " token (" + shape_hint + "); nothing saved");
        return;
    }
    const bool ok = save_token(p, s, token, err);
    std::fill(token.begin(), token.end(), '\0');
    if (!ok) { say(p, "TOKEN SET: " + err); return; }
    say(p, "TOKEN SET: stored for " + s.slug + " in " + token_file(p, s).string() +
#ifdef _WIN32
        " (DPAPI, current user)"
#else
        " (mode 0600)"
#endif
    );
    if (!p.asks_expiry) return;
    std::error_code ec;
    fs::remove(expiry_file(p, s), ec);
    std::cout << "Token expiry date as " << p.product << " showed it (YYYY-MM-DD, Enter to skip): " << std::flush;
    std::string line;
    if (!std::getline(std::cin, line) || trim(line).empty()) {
        say(p, "TOKEN SET: no expiry recorded; STATUS cannot warn before the token stops working");
        return;
    }
    line = trim(line);
    if (!valid_date(line)) {
        say(p, "TOKEN SET: '" + line + "' is not a YYYY-MM-DD date; no expiry recorded (the token is saved)");
        return;
    }
    std::ofstream out(expiry_file(p, s), std::ios::trunc);
    out << line << "\n";
    if (!out) { say(p, "TOKEN SET: cannot write " + expiry_file(p, s).string()); return; }
    say(p, "TOKEN SET: expiry " + line + " recorded (" + std::to_string(days_until(line)) + " day(s) from today)");
}

int parse_days(std::istringstream& S)
{
    std::string kw;
    if (!(S >> kw)) return 30;
    if (upper(kw) != "DAYS") return -1;
    int n = 0;
    if (!(S >> n) || n < 1 || n > 366) return -1;
    return n;
}

// --- ISO 8601 + numbers ---------------------------------------------------------

std::string iso_to_stamp(const std::string& iso)
{
    // YYYY-MM-DDTHH:MM:SS[.fff][Z|+hh:mm|-hh:mm]
    if (iso.size() < 19 || iso[4] != '-' || iso[7] != '-' || (iso[10] != 'T' && iso[10] != ' ') ||
        iso[13] != ':' || iso[16] != ':')
        return {};
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 17, 18})
        if (!std::isdigit(static_cast<unsigned char>(iso[i]))) return {};
    const int y = std::stoi(iso.substr(0, 4));
    const int mo = std::stoi(iso.substr(5, 2)), d = std::stoi(iso.substr(8, 2));
    const int h = std::stoi(iso.substr(11, 2)), mi = std::stoi(iso.substr(14, 2)), sec = std::stoi(iso.substr(17, 2));
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || sec > 60) return {};
    std::size_t i = 19;
    if (i < iso.size() && iso[i] == '.') {
        ++i;
        while (i < iso.size() && std::isdigit(static_cast<unsigned char>(iso[i]))) ++i;
    }
    long long offset = 0;   // seconds east of UTC
    if (i < iso.size()) {
        const char z = iso[i];
        const auto dig = [&](std::size_t k) { return k < iso.size() && std::isdigit(static_cast<unsigned char>(iso[k])); };
        if (z == 'Z' || z == 'z') {
            ++i;
        } else if ((z == '+' || z == '-') && i + 6 <= iso.size() && iso[i + 3] == ':' &&
                   dig(i + 1) && dig(i + 2) && dig(i + 4) && dig(i + 5)) {
            offset = (std::stoi(iso.substr(i + 1, 2)) * 3600LL + std::stoi(iso.substr(i + 4, 2)) * 60LL) * (z == '-' ? -1 : 1);
            i += 6;
        } else {
            return {};
        }
    }
    if (i != iso.size()) return {};
    const long long days = days_from_civil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d));
    return unix_to_stamp(days * 86400LL + h * 3600LL + mi * 60LL + sec - offset);
}

std::string jiso(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key) || !o[key].is_string()) return {};
    return iso_to_stamp(o[key].get<std::string>());
}

std::string jnum(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key)) return {};
    const json& v = o[key];
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    if (v.is_number()) {
        std::ostringstream ss;
        ss.precision(15);
        ss << v.get<double>();
        return ss.str();
    }
    if (v.is_string()) {
        const std::string t = trim(v.get<std::string>());
        char* end = nullptr;
        if (!t.empty()) {
            std::strtod(t.c_str(), &end);
            if (end && *end == '\0') return t;
        }
    }
    return {};
}

// --- REST reads ----------------------------------------------------------------------

std::string link_rel(const std::string& link_header, const std::string& rel)
{
    // <url>; rel="next", <url>; rel="last"   (rel may be unquoted or hold several names)
    const std::string want = lower(rel);
    std::size_t pos = 0;
    while (pos < link_header.size()) {
        const std::size_t lt = link_header.find('<', pos);
        if (lt == std::string::npos) break;
        const std::size_t gt = link_header.find('>', lt);
        if (gt == std::string::npos) break;
        const std::string url = link_header.substr(lt + 1, gt - lt - 1);
        const std::size_t end = link_header.find('<', gt);
        const std::string params =
            lower(link_header.substr(gt + 1, (end == std::string::npos ? link_header.size() : end) - gt - 1));
        const std::size_t r = params.find("rel=");
        if (r != std::string::npos) {
            std::string v = params.substr(r + 4);
            if (!v.empty() && v[0] == '"') {
                v = v.substr(1);
                v = v.substr(0, v.find('"'));
            } else {
                v = v.substr(0, v.find_first_of(";, "));
            }
            std::istringstream names(v);
            std::string n;
            while (names >> n)
                if (n == want) return url;
        }
        pos = gt + 1;
    }
    return {};
}

bool same_origin(const Site& s, const std::string& url, std::string& err)
{
    cli::net::UrlParts a, b;
    std::string e;
    if (!cli::net::parse_url(s.url, a, e) || !cli::net::parse_url(url, b, e)) {
        err = "could not be read as a URL; nothing was sent";
        return false;
    }
    if (a.scheme != b.scheme || lower(a.host) != lower(b.host) || a.port != b.port) {
        err = "points to " + b.scheme + "://" + b.host + ":" + std::to_string(b.port) +
              ", not this site; nothing was sent there";
        return false;
    }
    return true;
}

namespace {

std::string server_message(const std::string& body)
{
    try {
        const json j = json::parse(body);
        if (j.is_object()) {
            if (j.contains("errors") && j["errors"].is_array() && !j["errors"].empty() && j["errors"][0].is_object())
                return plain(j["errors"][0].value("message", std::string()), 300);
            if (j.contains("errors") && j["errors"].is_object()) return plain(j["errors"].dump(), 300);
            if (j.contains("message") && j["message"].is_string()) return plain(j["message"].get<std::string>(), 300);
        }
    } catch (const std::exception&) {
    }
    return plain(body, 200);
}

bool is_throttle(const cli::net::HttpResponse& r)
{
    if (r.status == 429) return true;
    return r.status == 403 && lower(r.body).find("rate limit exceeded") != std::string::npos;
}

int retry_after(const cli::net::HttpResponse& r, int attempt)
{
    const std::string v = trim(r.header("Retry-After"));
    if (!v.empty() && v.size() < 4 && all_digits(v)) return std::min(60, std::max(1, std::stoi(v)));
    return 1 << attempt;   // 1, 2, 4, 8
}

} // namespace

bool rest_get_all(const Site& s, const std::string& token, const std::string& path_and_query,
                  std::vector<json>& items, RestStats& st, std::string& err, const RestHint& hint)
{
    std::string url = s.url + path_and_query;
    if (path_and_query.find("per_page=") == std::string::npos)
        url += std::string(path_and_query.find('?') == std::string::npos ? "?" : "&") + "per_page=" +
               std::to_string(kPerPage);

    while (true) {
        if (st.pages >= kMaxPages) {
            st.capped = true;
            return true;
        }
        cli::net::HttpRequest req;
        req.method = "GET";
        req.url = url;
        req.follow_redirects = false;
        req.headers.push_back({"Authorization", "Bearer " + token});
        req.headers.push_back({"Accept", "application/json"});
        cli::net::HttpResponse resp;
        int attempt = 0;
        while (true) {
            std::string terr;
            ++st.requests;
            if (!cli::net::http_request(req, resp, terr)) {
                st.status = 0;
                err = cli::net::redact(terr);
                return false;
            }
            st.status = resp.status;
            st.cost = resp.header("X-Request-Cost");
            st.remaining = resp.header("X-Rate-Limit-Remaining");
            if (!is_throttle(resp)) break;
            if (attempt >= kMaxThrottleTries) {
                err = "the site is still throttling after " + std::to_string(kMaxThrottleTries) + " waits (HTTP " +
                      std::to_string(resp.status) + ", rate limit); try again later";
                return false;
            }
            const int wait = retry_after(resp, attempt);
            std::cout << "  (the site asked us to slow down: waiting " << wait << " s, try " << (attempt + 1)
                      << " of " << kMaxThrottleTries << ")\n"
                      << std::flush;
            std::this_thread::sleep_for(std::chrono::seconds(wait));
            ++attempt;
            ++st.retries;
        }
        if (resp.status >= 300 && resp.status < 400) {
            cli::net::UrlParts lp;
            std::string pe;
            const std::string where = resp.header("Location");
            const std::string host =
                cli::net::parse_url(where, lp, pe) ? lp.scheme + "://" + lp.host : std::string("another address");
            err = "HTTP " + std::to_string(resp.status) + ": the site redirected to " + host +
                  "; redirects are not followed with the token (check SITE: use the address the browser ends up on)";
            return false;
        }
        if (!resp.ok()) {
            const std::string msg = server_message(resp.body);
            err = cli::net::redact("HTTP " + std::to_string(resp.status) + (msg.empty() ? "" : ": " + msg));
            if (hint) {
                const std::string h = hint(resp.status, msg);
                if (!h.empty()) err += " -- " + h;
            }
            return false;
        }
        json page;
        try {
            page = json::parse(resp.body);
        } catch (const std::exception&) {
            err = "the site did not answer with JSON (HTTP " + std::to_string(resp.status) + ")";
            return false;
        }
        ++st.pages;
        if (page.is_array()) {
            for (auto& e : page) items.push_back(std::move(e));
        } else {
            items.push_back(std::move(page));
        }
        const std::string next = link_rel(resp.header("Link"), "next");
        if (next.empty()) return true;
        std::string oe;
        if (!same_origin(s, next, oe)) {
            err = "the next-page link " + oe + " (" + std::to_string(items.size()) + " row(s) read before it)";
            return false;
        }
        url = next;
    }
}

} // namespace cli::lms
