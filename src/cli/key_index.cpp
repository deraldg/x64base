// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: the key indexes behind multi-field keys (DQ-0149 K2) and the KEYS command
// project: project.x64base.runtime
// lane: composite-keys
// owner: member.derald
// status: experimental

// key_index.cpp -- see include/cli/key_index.hpp for the contract.

#include "cli/key_index.hpp"
#include "cli/rule_catalog.hpp"
#include "common/path_resolver.hpp"
#include "xindex/lmdb_key.hpp"

#if DOTTALK_HAS_XINDEX
#include "xindex/lmdb_backend.hpp"
#endif

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;

namespace dottalk::keys {

namespace {

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(std::string s)
{
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

// 1-based field numbers of the key's parts, or empty when a part is missing.
std::vector<int> part_fields(const xbase::DbArea& A, const KeyDef& k)
{
    std::vector<int> out;
    const auto& f = A.fields();
    for (const auto& name : k.fields) {
        int at = 0;
        for (std::size_t i = 0; i < f.size(); ++i) {
            if (up(f[i].name) == name) { at = static_cast<int>(i) + 1; break; }
        }
        if (!at) return {};
        out.push_back(at);
    }
    return out;
}

// One part's bytes: the LMDB base key for its type, except that character
// text keeps its case. A key compares exactly, as SQL does; folding case is
// a calculated field's job (UPPER(EMAIL) as a stored generated field), not
// the key's. Every part is fixed-length for its field, so the parts laid end
// to end cannot run into each other.
void append_part(const xbase::DbArea& A, int f1, std::vector<std::uint8_t>& out)
{
    const auto& fd = A.fields()[static_cast<std::size_t>(f1 - 1)];
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));
    const std::string raw = A.get(f1);
    if (t == 'C' || t == 'V') {
        std::string s = raw;
        const std::size_t len = static_cast<std::size_t>(fd.length);
        if (s.size() > len) s.resize(len);
        if (s.size() < len) s.append(len - s.size(), ' ');
        out.insert(out.end(), s.begin(), s.end());
        return;
    }
    const auto b = xindex::lmdbkey::base_key(t, static_cast<std::size_t>(fd.length), raw);
    out.insert(out.end(), b.begin(), b.end());
}

std::uint64_t file_size_or_zero(const fs::path& p)
{
    std::error_code ec;
    const auto n = fs::file_size(p, ec);
    return ec ? 0 : static_cast<std::uint64_t>(n);
}

// What the index was built from: the table's record count, size and change
// time. Any write changes at least one of them.
std::string fingerprint(const xbase::DbArea& A)
{
    const fs::path p(A.filename());
    std::error_code ec;
    const auto t = fs::last_write_time(p, ec);
    std::ostringstream o;
    o << "rows=" << A.recCount64() << " bytes=" << file_size_or_zero(p)
      << " time=" << (ec ? 0 : static_cast<long long>(t.time_since_epoch().count()));
    return o.str();
}

std::string stamp_line(const KeyDef& k, const xbase::DbArea& A)
{
    std::string parts;
    for (const auto& f : k.fields) parts += (parts.empty() ? "" : ",") + f;
    return "key=" + k.name + " parts=" + parts + " " + fingerprint(A);
}

[[maybe_unused]] bool stamp_matches(const fs::path& dir, const KeyDef& k, const xbase::DbArea& A)
{
    std::ifstream in(dir / "stamp.txt");
    std::string line;
    if (!in || !std::getline(in, line)) return false;
    return trim(line) == stamp_line(k, A);
}

void group_duplicates(std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>>& seen,
                      const std::map<std::vector<std::uint8_t>, std::string>& text,
                      KeyReport& rep)
{
    for (auto& [bytes, recs] : seen) {
        if (recs.size() < 2) continue;
        std::sort(recs.begin(), recs.end());
        DuplicateGroup g;
        auto it = text.find(bytes);
        g.value = it == text.end() ? std::string() : it->second;
        g.recnos = recs;
        rep.duplicates.push_back(std::move(g));
    }
}

// Read every row (deleted ones included) and group by key in memory.
[[maybe_unused]] bool scan_table(xbase::DbArea& A, const KeyDef& k, KeyReport& rep, std::string& err)
{
    if (part_fields(A, k).empty()) { err = "key " + k.name + " names a field the table does not have"; return false; }
    std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>> seen;
    std::map<std::vector<std::uint8_t>, std::string> text;
    const std::uint64_t n = A.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!A.gotoRec64(r) || !A.readCurrent()) continue;
        std::vector<std::uint8_t> key;
        if (!record_key(A, k, key)) { ++rep.null_rows; continue; }
        ++rep.rows;
        auto& v = seen[key];
        if (v.empty()) text[key] = record_key_text(A, k);
        v.push_back(r);
    }
    group_duplicates(seen, text, rep);
    rep.source = "table scan";
    return true;
}

} // namespace

std::vector<KeyDef> table_keys(const xbase::DbArea& A, bool include_single_pk)
{
    std::vector<KeyDef> out;
    if (!A.isOpen()) return out;
    const auto pk = A.primaryKeyFields();
    if (pk.size() >= 2 || (include_single_pk && pk.size() == 1)) {
        KeyDef k;
        k.table = rules::table_name_for_area(A);
        k.name = "PK_" + k.table;
        k.kind = "PRIMARY";
        k.nulls_distinct = false;
        for (int f1 : pk) k.fields.push_back(up(A.fields()[static_cast<std::size_t>(f1 - 1)].name));
        out.push_back(std::move(k));
    }
    for (auto& k : keys_for_area(A)) out.push_back(std::move(k));
    return out;
}

bool record_key(const xbase::DbArea& A, const KeyDef& k, std::vector<std::uint8_t>& out)
{
    out.clear();
    const auto parts = part_fields(A, k);
    if (parts.empty()) return false;
    for (int f1 : parts) {
        if (A.fieldIsNullable(f1) && A.fieldIsNull(f1)) return false;
        append_part(A, f1, out);
    }
    return true;
}

std::string record_key_text(const xbase::DbArea& A, const KeyDef& k)
{
    std::string s;
    for (int f1 : part_fields(A, k)) s += (s.empty() ? "" : ", ") + trim(A.get(f1));
    return s;
}

fs::path index_root_for_dbf(const fs::path& dbf_path)
{
    return dottalk::paths::resolve_lmdb_root() / (dbf_path.stem().string() + ".kix");
}

fs::path index_dir(const xbase::DbArea& A, const KeyDef& k)
{
    return index_root_for_dbf(fs::path(A.filename())) / k.name;
}

bool build_index(xbase::DbArea& A, const KeyDef& k, KeyReport& rep, std::string& err)
{
    rep = KeyReport{};
    rep.key = k;
#if DOTTALK_HAS_XINDEX
    if (part_fields(A, k).empty()) { err = "key " + k.name + " names a field the table does not have"; return false; }
    const fs::path dir = index_dir(A, k);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) { err = "cannot create " + dir.string() + ": " + ec.message(); return false; }
    fs::remove(dir / "stamp.txt", ec);

    const std::uint64_t keep = A.recno64();
    std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>> seen;
    std::map<std::vector<std::uint8_t>, std::string> text;
    try {
        xindex::LmdbBackend be;
        if (!be.open(dir.string())) { err = "cannot open the key index at " + dir.string(); return false; }
        be.rebuild();
        const std::uint64_t n = A.recCount64();
        for (std::uint64_t r = 1; r <= n; ++r) {
            if (!A.gotoRec64(r) || !A.readCurrent()) continue;
            std::vector<std::uint8_t> key;
            if (!record_key(A, k, key)) { ++rep.null_rows; continue; }
            ++rep.rows;
            be.upsert(key, r);
            auto& v = seen[key];
            if (v.empty()) text[key] = record_key_text(A, k);
            v.push_back(r);
        }
        be.close();
    } catch (const std::exception& e) {
        err = std::string("key index build failed: ") + e.what();
        if (keep) { A.gotoRec64(keep); A.readCurrent(); }
        return false;
    }
    if (keep) { A.gotoRec64(keep); A.readCurrent(); }
    group_duplicates(seen, text, rep);
    {
        std::ofstream st(dir / "stamp.txt", std::ios::trunc);
        st << stamp_line(k, A) << "\n";
        if (!st) { err = "cannot write " + (dir / "stamp.txt").string(); return false; }
    }
    rep.source = "key index";
    rep.rebuilt = true;
    return true;
#else
    (void)A;
    err = "no LMDB in this build; KEYS CHECK reads the table instead";
    return false;
#endif
}

bool check_key(xbase::DbArea& A, const KeyDef& k, KeyReport& rep, std::string& err)
{
    rep = KeyReport{};
    rep.key = k;
#if DOTTALK_HAS_XINDEX
    const fs::path dir = index_dir(A, k);
    if (!stamp_matches(dir, k, A)) {
        // Missing or stale (the table changed since the build): rebuild; the
        // build's own pass reports the duplicates.
        return build_index(A, k, rep, err);
    }
    const std::uint64_t keep = A.recno64();
    try {
        xindex::LmdbBackend be;
        if (!be.open(dir.string())) { err = "cannot open the key index at " + dir.string(); return false; }
        const std::vector<std::uint8_t> low(1, 0x00);   // MDB_SET_RANGE refuses an empty key
        const std::vector<std::uint8_t> high(1024, 0xFF);
        auto cur = be.scan(low, high);
        xindex::Key key, prev;
        xindex::RecNo rec = 0;
        std::vector<std::uint64_t> group;
        auto flush = [&]() {
            if (group.size() >= 2) {
                DuplicateGroup g;
                g.recnos = group;
                std::sort(g.recnos.begin(), g.recnos.end());
                if (A.gotoRec64(g.recnos.front()) && A.readCurrent()) g.value = record_key_text(A, k);
                rep.duplicates.push_back(std::move(g));
            }
            group.clear();
        };
        for (bool ok = cur && cur->first(key, rec); ok; ok = cur->next(key, rec)) {
            ++rep.rows;
            if (!group.empty() && key != prev) flush();
            group.push_back(rec);
            prev = key;
        }
        flush();
        cur.reset();
        be.close();
    } catch (const std::exception& e) {
        err = std::string("key index read failed: ") + e.what();
        if (keep) { A.gotoRec64(keep); A.readCurrent(); }
        return false;
    }
    if (keep) { A.gotoRec64(keep); A.readCurrent(); }
    // Rows left out for a NULL part are not in the index; count them so the
    // report adds up to the table.
    {
        const std::uint64_t n = A.recCount64();
        rep.null_rows = n >= rep.rows ? n - rep.rows : 0;
    }
    rep.source = "key index";
    return true;
#else
    const std::uint64_t keep = A.recno64();
    const bool ok = scan_table(A, k, rep, err);
    if (keep) { A.gotoRec64(keep); A.readCurrent(); }
    return ok;
#endif
}

} // namespace dottalk::keys
