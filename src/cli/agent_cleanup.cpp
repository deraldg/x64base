// @dottalk.file v1
// subsystem: cli
// layer: service
// owns: cli::agents CLEANUP, the temp-file cleanup agent
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental

// src/cli/agent_cleanup.cpp
//
// AIF-204 agent objects, phase A3 (DQ-0036 follow-on; owner "yes" 2026-12-22
// PT; scoping doc section 6.2). A CHANGE agent, so the guard rails of section
// 7 apply in full:
//
//   - It touches only the SETPATH TMP slot. Every path it moves or puts back is
//     checked to sit under that root first.
//   - It never moves table data. Tables and every sidecar the engine knows
//     (cli::table_companions, the list OVERWRITE and ERASE use), index files,
//     LMDB folders and database files are listed as "kept (data)" (owner rule
//     2026-12-15: test data stays until the owner decides).
//   - It never follows a link, junction or other reparse point.
//   - Lock files and the files of a table open in this session are "kept (in
//     use)". wscat_run_* folders belong to the regression runner's own 14-day
//     sweep and are left to it.
//   - Without APPLY it is a dry run. With APPLY it MOVES files into
//     TMP/.trash/<run>/files/ and writes MANIFEST.tsv (path, size, sha256) as
//     it goes, so even a run stopped half way can be put back.
//   - UNDO <run> APPLY puts the files back and checks each one against the
//     manifest's sha256. EMPTY [DAYS n] APPLY is the only path that deletes,
//     and only trash runs older than n days (default 30). Nothing deletes on
//     its own (owner plan 2026-12-22 PT; the scoping doc's automatic purge
//     was replaced by this explicit step).

#include "cli/agents.hpp"

#include "cli/ask.hpp"
#include "cli/command_output.hpp"
#include "cli/prompt_policy.hpp"
#include "cli/table_companions.hpp"
#include "common/path_state.hpp"
#include "security/sha256.hpp"
#include "workareas.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace fs = std::filesystem;

namespace cli::agents {

namespace {

constexpr int kDefaultDays = 14;
constexpr int kDefaultTrashDays = 30;
constexpr std::size_t kShow = 40;      // rows listed per section; the rest are counted
constexpr const char* kManifest = "MANIFEST.tsv";
constexpr const char* kUndone = "UNDONE.txt";

// Set by the interactive class after it printed the dry run the caller said
// yes to, so the APPLY run that follows does not print the same list twice.
bool g_scan_shown = false;

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string low(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void say(const std::string& s) { cli::cmdout::print_line(s); }

std::string bytes_text(std::uintmax_t b)
{
    char buf[64];
    if (b < 1024) std::snprintf(buf, sizeof buf, "%llu bytes", static_cast<unsigned long long>(b));
    else if (b < 1024ull * 1024ull) std::snprintf(buf, sizeof buf, "%llu bytes (%.1f KB)", static_cast<unsigned long long>(b), b / 1024.0);
    else std::snprintf(buf, sizeof buf, "%llu bytes (%.1f MB)", static_cast<unsigned long long>(b), b / (1024.0 * 1024.0));
    return buf;
}

std::string utc_stamp(std::time_t t)
{
    std::tm tmv{};
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[24] = {0};
    std::strftime(buf, sizeof buf, "%Y%m%dT%H%M%SZ", &tmv);
    return buf;
}

// "20261223T021500Z" -> time_t (UTC); -1 when it is not a run name.
std::time_t parse_stamp(const std::string& s)
{
    if (s.size() < 16 || s[8] != 'T' || s[15] != 'Z') return -1;
    for (int i : {0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14})
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return -1;
    std::tm tmv{};
    tmv.tm_year = std::stoi(s.substr(0, 4)) - 1900;
    tmv.tm_mon = std::stoi(s.substr(4, 2)) - 1;
    tmv.tm_mday = std::stoi(s.substr(6, 2));
    tmv.tm_hour = std::stoi(s.substr(9, 2));
    tmv.tm_min = std::stoi(s.substr(11, 2));
    tmv.tm_sec = std::stoi(s.substr(13, 2));
#if defined(_WIN32)
    return _mkgmtime(&tmv);
#else
    return timegm(&tmv);
#endif
}

bool is_reparse(const fs::path& p)
{
    std::error_code ec;
    if (fs::is_symlink(fs::symlink_status(p, ec))) return true;
#if defined(_WIN32)
    const DWORD a = GetFileAttributesW(p.wstring().c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT)) return true;
#endif
    return false;
}

bool under(const fs::path& root, const fs::path& p)
{
    const std::string r = fs::weakly_canonical(root).generic_string();
    const std::string q = fs::weakly_canonical(p).generic_string();
#if defined(_WIN32)
    const std::string rl = low(r), ql = low(q);
#else
    const std::string& rl = r;
    const std::string& ql = q;
#endif
    return ql.size() > rl.size() && ql.compare(0, rl.size(), rl) == 0 && ql[rl.size()] == '/';
}

std::string rel(const fs::path& root, const fs::path& p)
{
    // Lexical, so a link is named as itself and never resolved.
    const fs::path r = p.lexically_relative(root);
    return r.empty() ? p.generic_string() : r.generic_string();
}

std::string sha256_file(const fs::path& p, bool& ok)
{
    ok = false;
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    dottalk::security::Sha256 h;
    char buf[65536];
    while (in) {
        in.read(buf, sizeof buf);
        const std::streamsize n = in.gcount();
        if (n > 0) h.update(buf, static_cast<std::size_t>(n));
    }
    if (in.bad()) return {};
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (unsigned char c : h.digest()) { out += hex[c >> 4]; out += hex[c & 15]; }
    ok = true;
    return out;
}

// Extensions that are table data whether or not their table sits beside them.
bool is_data_ext(const fs::path& p)
{
    static const std::set<std::string> data = {
        ".dbf", ".dbt", ".fpt", ".dtx", ".cdx", ".cnx", ".inx", ".idx", ".ndx", ".mdx",
        ".xcol", ".xcold", ".cpg", ".mdb", ".accdb", ".sqlite", ".sqlite3", ".db", ".minidb"};
    const std::string e = low(p.extension().string());
    if (data.count(e)) return true;
    // Table-buffer journals: <table>.dbf.tbj and <table>.dbf.tbj2 .. tbj64.
    return e.rfind(".tbj", 0) == 0;
}

bool is_lock_file(const fs::path& p)
{
    const std::string e = low(p.extension().string());
    return e == ".lock" || e == ".lck";
}

struct Item {
    std::string rel;
    std::uintmax_t size = 0;
};

struct Scan {
    fs::path root;
    int days = kDefaultDays;
    std::vector<Item> candidates;
    std::vector<Item> kept_data;
    std::vector<Item> kept_use;
    std::vector<Item> links;
    std::vector<std::string> regression;   // wscat_run_* folders
    long newer = 0;
    std::uintmax_t newer_bytes = 0;
    std::uintmax_t candidate_bytes = 0;
    std::string error;
};

// Every file of every table open in this session, by its normalized path.
std::set<std::string> open_table_files()
{
    std::set<std::string> out;
    for (std::size_t i = 0; i < workareas::count(); ++i) {
        const xbase::DbArea* a = workareas::db_const(i);
        if (!a) continue;
        bool open = false;
        try { open = a->isOpen(); } catch (...) { open = false; }
        if (!open) continue;
        std::string fn;
        try { fn = a->filename(); } catch (...) {}
        if (fn.empty()) continue;
        std::error_code ec;
        for (const auto& c : dottalk::tablefiles::same_stem_companions(fs::path(fn))) {
            std::string k = fs::weakly_canonical(c, ec).generic_string();
#if defined(_WIN32)
            k = low(k);
#endif
            out.insert(k);
        }
    }
    return out;
}

bool is_lmdb_dir(const fs::path& d)
{
    std::error_code ec;
    return fs::exists(d / "data.mdb", ec);
}

void walk(Scan& s, const fs::path& dir, const std::set<std::string>& in_use,
          fs::file_time_type cutoff)
{
    std::error_code ec;
    // Same-stem companions of every table in this folder are data.
    std::set<std::string> companions;
    std::vector<fs::path> entries;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) entries.push_back(it->path());
    std::sort(entries.begin(), entries.end());
    for (const auto& p : entries) {
        if (low(p.extension().string()) == ".dbf" && fs::is_regular_file(fs::symlink_status(p, ec)))
            for (const auto& c : dottalk::tablefiles::same_stem_companions(p))
                companions.insert(c.filename().generic_string());
    }

    for (const auto& p : entries) {
        const std::string r = rel(s.root, p);
        if (is_reparse(p)) { s.links.push_back({r, 0}); continue; }
        const auto st = fs::symlink_status(p, ec);
        if (fs::is_directory(st)) {
            const std::string name = p.filename().string();
            if (dir == s.root && name == ".trash") continue;
            if (name.rfind("wscat_run_", 0) == 0) { s.regression.push_back(r + "/"); continue; }
            if (is_lmdb_dir(p)) { s.kept_data.push_back({r + "/", 0}); continue; }
            walk(s, p, in_use, cutoff);
            continue;
        }
        if (!fs::is_regular_file(st)) continue;
        const std::uintmax_t size = fs::file_size(p, ec);
        std::string key = fs::weakly_canonical(p, ec).generic_string();
#if defined(_WIN32)
        key = low(key);
#endif
        if (is_lock_file(p) || in_use.count(key)) { s.kept_use.push_back({r, size}); continue; }
        if (is_data_ext(p) || companions.count(p.filename().generic_string())) {
            s.kept_data.push_back({r, size});
            continue;
        }
        const auto when = fs::last_write_time(p, ec);
        if (!ec && when > cutoff) { ++s.newer; s.newer_bytes += size; continue; }
        s.candidates.push_back({r, size});
        s.candidate_bytes += size;
    }
}

bool scan_tmp(Scan& s, int days)
{
    s.days = days;
    s.root = dottalk::paths::get_slot(dottalk::paths::Slot::TMP);
    std::error_code ec;
    if (s.root.empty() || !fs::is_directory(s.root, ec)) {
        s.error = "the TMP folder does not exist: " + s.root.string() + ".";
        return false;
    }
    if (is_reparse(s.root)) {
        s.error = "the TMP folder is itself a link or junction; refusing to clean through it.";
        return false;
    }
    const auto cutoff = fs::file_time_type::clock::now() - std::chrono::hours(24) * days;
    walk(s, s.root, open_table_files(), cutoff);
    return true;
}

void list_section(const std::string& title, const std::vector<Item>& v, bool sizes)
{
    if (v.empty()) return;
    say("  " + title + ": " + std::to_string(v.size()));
    std::size_t shown = 0;
    for (const auto& it : v) {
        if (shown++ == kShow) break;
        say("    " + it.rel + (sizes && it.size ? "  " + std::to_string(it.size) : std::string()));
    }
    if (v.size() > kShow) say("    ... and " + std::to_string(v.size() - kShow) + " more");
}

void print_scan(const Scan& s)
{
    say("AGENT CLEANUP TEMP: TMP is " + s.root.generic_string());
    say("  candidates (older than " + std::to_string(s.days) + " day(s)): " +
        std::to_string(s.candidates.size()) + " file(s), " + bytes_text(s.candidate_bytes));
    std::size_t shown = 0;
    for (const auto& it : s.candidates) {
        if (shown++ == kShow) break;
        say("    " + it.rel + "  " + std::to_string(it.size));
    }
    if (s.candidates.size() > kShow) say("    ... and " + std::to_string(s.candidates.size() - kShow) + " more");
    list_section("kept (data: tables, sidecars, indexes, LMDB, databases)", s.kept_data, false);
    list_section("kept (in use: lock files, tables open now)", s.kept_use, false);
    list_section("kept (links and junctions, never followed)", s.links, false);
    if (!s.regression.empty()) {
        say("  left to the regression sweep (wscat_run_*): " + std::to_string(s.regression.size()) + " folder(s)");
    }
    if (s.newer) say("  newer than " + std::to_string(s.days) + " day(s): " + std::to_string(s.newer) +
                     " file(s), " + bytes_text(s.newer_bytes));
}

// ---- argument parsing -------------------------------------------------------

bool parse_days(const std::vector<std::string>& t, std::size_t& i, int& days, std::string& why)
{
    if (i + 1 >= t.size()) { why = "DAYS needs a number."; return false; }
    const std::string& v = t[i + 1];
    // 36500 (100 years) is the ceiling: the file clock is nanoseconds from an
    // epoch that is not 1970 (libstdc++ counts from 2174), so a cutoff much
    // further back overflows and wraps to the future (measured: DAYS 99999
    // listed files written a second earlier).
    const bool digits = !v.empty() && v.size() <= 5 &&
        std::all_of(v.begin(), v.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
    if (!digits || std::stoi(v) > 36500) {
        why = "DAYS needs a whole number of days, 0 to 36500; got '" + v + "'.";
        return false;
    }
    days = std::stoi(v);
    ++i;
    return true;
}

fs::path trash_root(const fs::path& tmp) { return tmp / ".trash"; }

std::string new_run_name(const fs::path& tmp)
{
    const std::string base = utc_stamp(std::time(nullptr));
    std::error_code ec;
    std::string name = base;
    for (int n = 2; fs::exists(trash_root(tmp) / name, ec); ++n) name = base + "_" + std::to_string(n);
    return name;
}

struct Entry {
    std::string rel;
    std::uintmax_t size = 0;
    std::string sha;
};

bool read_manifest(const fs::path& run, std::vector<Entry>& out, std::string& why)
{
    std::ifstream in(run / kManifest, std::ios::binary);
    if (!in) { why = "run " + run.filename().string() + " has no " + kManifest + "."; return false; }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream f(line);
        Entry e;
        std::string size;
        if (!std::getline(f, e.rel, '\t') || !std::getline(f, size, '\t') || !std::getline(f, e.sha, '\t')) {
            why = std::string(kManifest) + " has a line it cannot read: " + line;
            return false;
        }
        try { e.size = static_cast<std::uintmax_t>(std::stoull(size)); } catch (...) { why = "bad size in " + std::string(kManifest) + ": " + line; return false; }
        out.push_back(e);
    }
    return true;
}

// ---- the verbs --------------------------------------------------------------

Result do_temp(const Args& args, std::size_t from)
{
    Result r;
    int days = kDefaultDays;
    const auto& t = args.tokens;
    for (std::size_t i = from; i < t.size(); ++i) {
        const std::string w = up(t[i]);
        std::string why;
        if (w == "DAYS") { if (!parse_days(t, i, days, why)) { r.verdict = "REFUSED"; r.message = why; return r; } continue; }
        r.verdict = "REFUSED";
        r.message = "did not understand '" + t[i] + "'; expected: AGENT CLEANUP TEMP [DAYS <n>] [APPLY].";
        return r;
    }
    Scan s;
    if (!scan_tmp(s, days)) { r.verdict = "REFUSED"; r.message = s.error; return r; }
    if (!g_scan_shown) print_scan(s);
    g_scan_shown = false;
    r.items = static_cast<long>(s.candidates.size());

    if (!args.apply) {
        r.verdict = "DRYRUN";
        if (s.candidates.empty()) {
            say("AGENT CLEANUP: dry run; nothing to move.");
        } else {
            say("AGENT CLEANUP: dry run; nothing moved. Add APPLY to move the " +
                std::to_string(s.candidates.size()) + " candidate(s) to TMP/.trash.");
        }
        r.message = "dry run, " + std::to_string(s.candidates.size()) + " candidate(s)";
        return r;
    }
    if (s.candidates.empty()) {
        say("AGENT CLEANUP: nothing to move.");
        r.message = "nothing to move";
        return r;
    }

    const std::string run = new_run_name(s.root);
    const fs::path run_dir = trash_root(s.root) / run;
    const fs::path files = run_dir / "files";
    std::error_code ec;
    fs::create_directories(files, ec);
    if (ec) { r.verdict = "FAILED"; r.message = "cannot make " + rel(s.root, files) + ": " + ec.message(); return r; }
    std::ofstream man(run_dir / kManifest, std::ios::binary);
    if (!man) { r.verdict = "FAILED"; r.message = std::string("cannot write ") + kManifest + "."; return r; }
    man << "# agent_cleanup_v1\trun " << run << "\troot " << s.root.generic_string() << "\tdays " << days << "\n";
    man.flush();

    long moved = 0;
    std::uintmax_t moved_bytes = 0;
    std::vector<std::string> not_moved;
    for (const auto& it : s.candidates) {
        const fs::path src = s.root / fs::path(it.rel);
        const fs::path dst = files / fs::path(it.rel);
        if (!under(s.root, src) || is_reparse(src)) { not_moved.push_back(it.rel + ": outside TMP or a link"); continue; }
        bool ok = false;
        const std::string sha = sha256_file(src, ok);
        if (!ok) { not_moved.push_back(it.rel + ": cannot read it"); continue; }
        fs::create_directories(dst.parent_path(), ec);
        ec.clear();
        fs::rename(src, dst, ec);
        if (ec) { not_moved.push_back(it.rel + ": " + ec.message()); continue; }
        man << it.rel << "\t" << it.size << "\t" << sha << "\n";
        man.flush();
        ++moved;
        moved_bytes += it.size;
    }
    man.close();
    for (const auto& n : not_moved) say("  not moved (in use or unreadable): " + n);
    say("AGENT CLEANUP: moved " + std::to_string(moved) + " file(s), " + bytes_text(moved_bytes) +
        ", to TMP/.trash/" + run + ". AGENT CLEANUP UNDO " + run + " APPLY puts them back.");
    r.items = moved;
    r.output = (run_dir / kManifest).string();
    r.message = "moved " + std::to_string(moved) + " file(s) to .trash/" + run +
                (not_moved.empty() ? std::string() : "; " + std::to_string(not_moved.size()) + " not moved");
    if (!not_moved.empty() && moved == 0) r.verdict = "FAILED";
    return r;
}

struct RunInfo;
std::vector<RunInfo> trash_runs(const fs::path& tmp);
std::string last_open_run(const fs::path& tmp);

Result do_undo(const Args& args)
{
    Result r;
    const auto& t = args.tokens;
    if (t.size() != 2) {
        r.verdict = "REFUSED";
        r.message = "UNDO needs one run name, or LAST: AGENT CLEANUP UNDO <run> | LAST [APPLY]; AGENT CLEANUP TRASH lists them.";
        return r;
    }
    const fs::path tmp = dottalk::paths::get_slot(dottalk::paths::Slot::TMP);
    std::string run = t[1];
    if (up(run) == "LAST") {
        run = last_open_run(tmp);
        if (run.empty()) {
            r.verdict = "REFUSED";
            r.message = "no trash run is left to put back; AGENT CLEANUP TRASH lists them.";
            return r;
        }
    }
    const fs::path run_dir = trash_root(tmp) / run;
    std::error_code ec;
    if (run.find_first_of("/\\") != std::string::npos || run.find("..") != std::string::npos ||
        !fs::is_directory(run_dir, ec)) {
        r.verdict = "REFUSED";
        r.message = "no trash run named '" + run + "'; AGENT CLEANUP TRASH lists them.";
        return r;
    }
    if (fs::exists(run_dir / kUndone, ec)) {
        r.verdict = "REFUSED";
        r.message = "run " + run + " was already put back.";
        return r;
    }
    std::vector<Entry> entries;
    std::string why;
    if (!read_manifest(run_dir, entries, why)) { r.verdict = "FAILED"; r.message = why; return r; }

    long back = 0, same = 0;
    std::vector<std::string> problems;
    for (const auto& e : entries) {
        const fs::path src = run_dir / "files" / fs::path(e.rel);
        const fs::path dst = tmp / fs::path(e.rel);
        if (!under(tmp, dst)) { problems.push_back(e.rel + ": outside TMP, left in the trash"); continue; }
        if (!fs::exists(src, ec)) { problems.push_back(e.rel + ": no longer in the trash"); continue; }
        if (fs::exists(dst, ec)) { problems.push_back(e.rel + ": a file of that name is there again, left in the trash"); continue; }
        if (!args.apply) { ++back; continue; }
        fs::create_directories(dst.parent_path(), ec);
        ec.clear();
        fs::rename(src, dst, ec);
        if (ec) { problems.push_back(e.rel + ": " + ec.message()); continue; }
        ++back;
        bool ok = false;
        if (sha256_file(dst, ok) == e.sha && ok) ++same;
        else problems.push_back(e.rel + ": put back, but its bytes differ from the manifest");
    }
    say("AGENT CLEANUP UNDO " + run + ": " + std::to_string(entries.size()) + " file(s) in the manifest");
    for (const auto& p : problems) say("  " + p);
    r.items = back;
    if (!args.apply) {
        r.verdict = "DRYRUN";
        say("AGENT CLEANUP: dry run; " + std::to_string(back) + " file(s) can go back. Add APPLY to put them back.");
        r.message = "dry run, " + std::to_string(back) + " can go back";
        return r;
    }
    say("AGENT CLEANUP: put back " + std::to_string(back) + " file(s); " + std::to_string(same) +
        " byte-identical to the manifest (sha256).");
    if (problems.empty() && back == static_cast<long>(entries.size())) {
        std::ofstream(run_dir / kUndone) << "put back " << utc_stamp(std::time(nullptr)) << "\n";
    }
    r.message = "put back " + std::to_string(back) + " file(s), " + std::to_string(same) + " byte-identical";
    if (!problems.empty()) r.verdict = back ? "OK" : "FAILED";
    return r;
}

struct RunInfo {
    std::string name;
    std::time_t when = -1;
    std::size_t files = 0;
    std::uintmax_t bytes = 0;
    bool undone = false;
};

std::vector<RunInfo> trash_runs(const fs::path& tmp)
{
    std::vector<RunInfo> v;
    std::error_code ec;
    const fs::path tr = trash_root(tmp);
    for (fs::directory_iterator it(tr, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec) || is_reparse(it->path())) continue;
        RunInfo ri;
        ri.name = it->path().filename().string();
        ri.when = parse_stamp(ri.name);
        ri.undone = fs::exists(it->path() / kUndone, ec);
        std::vector<Entry> e;
        std::string why;
        if (read_manifest(it->path(), e, why)) {
            ri.files = e.size();
            for (const auto& x : e) ri.bytes += x.size;
        }
        v.push_back(ri);
    }
    std::sort(v.begin(), v.end(), [](const RunInfo& a, const RunInfo& b) { return a.name < b.name; });
    return v;
}

// The newest run that was not put back yet; "" when there is none.
std::string last_open_run(const fs::path& tmp)
{
    std::string best;
    for (const auto& ri : trash_runs(tmp))
        if (!ri.undone && ri.name > best) best = ri.name;
    return best;
}

Result do_trash(const Args& args)
{
    Result r;
    if (args.tokens.size() != 1) { r.verdict = "REFUSED"; r.message = "TRASH takes no arguments."; return r; }
    const fs::path tmp = dottalk::paths::get_slot(dottalk::paths::Slot::TMP);
    const auto runs = trash_runs(tmp);
    say("AGENT CLEANUP TRASH: " + std::to_string(runs.size()) + " run(s) in TMP/.trash");
    for (const auto& ri : runs)
        say("  " + ri.name + "  " + std::to_string(ri.files) + " file(s), " + bytes_text(ri.bytes) +
            (ri.undone ? "  (put back)" : ""));
    r.items = static_cast<long>(runs.size());
    r.message = std::to_string(runs.size()) + " trash run(s)";
    return r;
}

Result do_empty(const Args& args)
{
    Result r;
    int days = kDefaultTrashDays;
    const auto& t = args.tokens;
    for (std::size_t i = 1; i < t.size(); ++i) {
        std::string why;
        if (up(t[i]) == "DAYS") { if (!parse_days(t, i, days, why)) { r.verdict = "REFUSED"; r.message = why; return r; } continue; }
        r.verdict = "REFUSED";
        r.message = "did not understand '" + t[i] + "'; expected: AGENT CLEANUP EMPTY [DAYS <n>] [APPLY].";
        return r;
    }
    const fs::path tmp = dottalk::paths::get_slot(dottalk::paths::Slot::TMP);
    const std::time_t now = std::time(nullptr);
    std::vector<RunInfo> old;
    for (const auto& ri : trash_runs(tmp))
        if (ri.when >= 0 && now - ri.when >= static_cast<std::time_t>(days) * 86400) old.push_back(ri);
    say("AGENT CLEANUP EMPTY: " + std::to_string(old.size()) + " trash run(s) older than " +
        std::to_string(days) + " day(s)");
    std::uintmax_t total = 0;
    for (const auto& ri : old) {
        say("  " + ri.name + "  " + (ri.undone ? std::string("put back; manifest only")
                                               : std::to_string(ri.files) + " file(s), " + bytes_text(ri.bytes)));
        if (!ri.undone) total += ri.bytes;
    }
    r.items = static_cast<long>(old.size());
    if (!args.apply) {
        r.verdict = "DRYRUN";
        say(old.empty() ? std::string("AGENT CLEANUP: dry run; nothing to empty.")
                        : "AGENT CLEANUP: dry run; nothing deleted. Add APPLY to delete these run(s) for good (" +
                              bytes_text(total) + ").");
        r.message = "dry run, " + std::to_string(old.size()) + " run(s)";
        return r;
    }
    long gone = 0;
    for (const auto& ri : old) {
        const fs::path d = trash_root(tmp) / ri.name;
        std::error_code ec;
        bool link = false;
        for (fs::recursive_directory_iterator it(d, fs::directory_options::none, ec), end; !ec && it != end; it.increment(ec))
            if (is_reparse(it->path())) { link = true; break; }
        if (link || !under(tmp, d)) { say("  " + ri.name + ": holds a link or junction; not deleted"); continue; }
        fs::remove_all(d, ec);
        if (ec) { say("  " + ri.name + ": " + ec.message()); continue; }
        ++gone;
    }
    say("AGENT CLEANUP: deleted " + std::to_string(gone) + " trash run(s) for good.");
    r.items = gone;
    r.message = "deleted " + std::to_string(gone) + " trash run(s)";
    return r;
}

} // namespace

Result run_cleanup(xbase::DbArea&, const Args& args)
{
    Result r;
    if (args.tokens.empty()) {
        r.verdict = "REFUSED";
        r.message = "expected TEMP, UNDO, TRASH or EMPTY: AGENT CLEANUP TEMP [DAYS <n>] [APPLY].";
        return r;
    }
    const std::string verb = up(args.tokens[0]);
    if (verb == "TEMP") return do_temp(args, 1);
    if (verb == "UNDO") return do_undo(args);
    if (verb == "TRASH") {
        if (args.apply) { r.verdict = "REFUSED"; r.message = "TRASH only lists; APPLY does not apply to it."; return r; }
        return do_trash(args);
    }
    if (verb == "EMPTY") return do_empty(args);
    r.verdict = "REFUSED";
    r.message = "did not understand '" + args.tokens[0] + "'; expected TEMP, UNDO, TRASH or EMPTY.";
    return r;
}

// INTERACTIVE: AGENT CLEANUP with no arguments. Shows the dry run, then asks
// once. Yes hands back TEMP APPLY; anything else moves nothing.
bool interact_cleanup(xbase::DbArea&, Args& out, std::string& why)
{
    if (cli::prompt::suppressed() || !cli::ask::console_available()) {
        why = "interactive mode asks at a console; in a script give its arguments: "
              "AGENT CLEANUP TEMP [DAYS <n>] [APPLY].";
        return false;
    }
    Scan s;
    if (!scan_tmp(s, kDefaultDays)) { why = s.error; return false; }
    print_scan(s);
    if (s.candidates.empty()) { why = "nothing to move."; return false; }
    cli::ask::Ask q;
    q.prompt = "Move these " + std::to_string(s.candidates.size()) + " file(s) to TMP/.trash?";
    q.options = {{"YES", 'Y', "Yes"}, {"NO", 'N', "No"}};
    q.on_empty = "NO";
    q.when_unattended = "NO";
    if (cli::ask::ask(q).token != "YES") { why = "nothing moved: you answered No."; return false; }
    out.tokens = {"TEMP"};
    out.apply = true;
    g_scan_shown = true;
    out.raw = "TEMP APPLY";
    say("Same as: AGENT CLEANUP TEMP APPLY");
    return true;
}

} // namespace cli::agents
