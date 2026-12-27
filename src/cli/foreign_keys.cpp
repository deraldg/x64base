// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: the foreign key check every write takes, and reading SYSFKEY/SYSFKEYFLD
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: experimental

// foreign_keys.cpp -- see include/cli/foreign_keys.hpp for the contract. In the
// SQL core list (cmake/X64baseSqlselCore.cmake), so the ODBC driver and
// x64base_sqld check the same way the CLI does. The catalog writer is
// fkey_catalog.cpp.
//
// HOW A PARENT ROW IS FOUND. One record is read where the key number suggests
// it is, then a binary search is tried (a minted key rises with the record
// number). Both only ever say "found", from the row itself, so a table in
// another order costs reads and not a wrong answer. "Missing" is said only
// after the whole parent was read, once per check however many rows it has.
//
// HOW CHILDREN ARE FOUND. The child table is read once per check. A CDX tag on
// the child field is not used yet: a tag some writer did not maintain would
// answer "no children" and lose exactly what this file protects.

#include "cli/foreign_keys.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/key_catalog.hpp"
#include "cli/row_key_plan.hpp"
#include "cli/rule_catalog.hpp"
#include "xbase_locks.hpp"
#include "xindex/datetime_key.hpp"
#include "xindex/lmdb_key.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_set>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;
using namespace dottalk::display::detail;

namespace dottalk::fkeys {

namespace {

using dottalk::keys::RowValues;
namespace dtkey = xindex::dtkey;

fs::path fkey_path(const std::string& dir) { return fs::path(dir) / (std::string(kFkeyTable) + ".dbf"); }
fs::path fld_path(const std::string& dir) { return fs::path(dir) / (std::string(kFkeyFldTable) + ".dbf"); }

// One spelling per file, to match a table opened twice.
std::string path_id(const fs::path& p)
{
    if (rules::path_is_virtual(p.string())) return up_copy(p.lexically_normal().generic_string());
    std::error_code ec;
    fs::path c = fs::weakly_canonical(p, ec);
    if (ec) c = p.lexically_normal();
#if defined(_WIN32)
    return up_copy(c.generic_string());
#else
    return c.generic_string();
#endif
}

fs::path dir_of(const xbase::DbArea& A) { return fs::path(rules::table_dir_for_area(A)); }

// Does the folder stored with a foreign key name `table_dir`? A table in the
// RAM file system has one database around it and no second folder to mix up.
bool same_dir(const std::string& schemas_dir, const FKeyDef& k, const fs::path& table_dir)
{
    if (rules::path_is_virtual((table_dir / "x").string())) return true;
    return path_id(fs::path(schemas_dir) / k.dir) == path_id(table_dir);
}

int field_at(const xbase::DbArea& A, const std::string& name)
{
    const auto& f = A.fields();
    for (std::size_t i = 0; i < f.size(); ++i)
        if (up_copy(f[i].name) == name) return static_cast<int>(i) + 1;
    return 0;
}

char type_of(const xbase::DbArea& A, int f1)
{
    return static_cast<char>(std::toupper(
        static_cast<unsigned char>(A.fields()[static_cast<std::size_t>(f1 - 1)].type)));
}

bool blank(const std::string& s)
{
    return std::all_of(s.begin(), s.end(), [](char c) {
        return c == '\0' || std::isspace(static_cast<unsigned char>(c)) != 0;
    });
}

std::string rtrim(std::string s)
{
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
    return s;
}

// Two fields compare as numbers when either is one, as dates when both are,
// else as text without trailing blanks (case matters, as in a key).
enum class Compare { Text, Number, DateTime };

Compare compare_as(char a, char b)
{
    if (xindex::lmdbkey::is_numeric_type(a) || xindex::lmdbkey::is_numeric_type(b)) return Compare::Number;
    if (dtkey::is_datetime_type(a) && dtkey::is_datetime_type(b)) return Compare::DateTime;
    return Compare::Text;
}

void add_part(std::string& key, Compare how, const std::string& raw)
{
    std::string p = how == Compare::Number     ? xindex::lmdbkey::numeric_key(raw)
                    : how == Compare::DateTime ? dtkey::key(raw)
                                               : rtrim(raw);
    key += std::to_string(p.size());
    key += ':';
    key += p;
}

// A row's value in field f1 as `row` leaves it; the area stands on the stored
// row when row.from_current. False when it is NULL or not known yet.
bool value_of(const xbase::DbArea& A, int f1, const RowValues& row, std::string& out)
{
    if (row.nulls.count(f1)) return false;
    const auto it = row.values.find(f1);
    if (it != row.values.end()) { out = it->second; return true; }
    if (!row.from_current) { out.clear(); return true; }
    if (A.fieldIsNullable(f1) && A.fieldIsNull(f1)) return false;
    out = A.get(f1);
    return true;
}

// The comparable key of `fields1` in that row, or false when a part is blank
// or NULL. `text` is for messages: "99" or "1, 2".
bool row_ref(const xbase::DbArea& A, const std::vector<int>& fields1, const std::vector<Compare>& how,
             const RowValues& row, std::string& key, std::string* text)
{
    key.clear();
    if (text) text->clear();
    for (std::size_t i = 0; i < fields1.size(); ++i) {
        std::string v;
        if (!value_of(A, fields1[i], row, v) || blank(v)) return false;
        add_part(key, how[i], v);
        if (text) *text += (i ? ", " : "") + trim_copy(v);
    }
    return true;
}

bool touches(const std::vector<int>& fields1, const RowValues& row)
{
    for (int f : fields1) if (row.values.count(f) || row.nulls.count(f)) return true;
    return false;
}

struct CursorKeep {
    xbase::DbArea& a;
    std::uint64_t at;
    explicit CursorKeep(xbase::DbArea& area) : a(area), at(area.recno64()) {}
    ~CursorKeep()
    {
        try { if (at && at <= a.recCount64()) { a.gotoRec64(at); a.readCurrent(); } } catch (...) {}
    }
};

bool open_table(xbase::DbArea& a, const fs::path& p, std::string& err)
{
    try { a.open(p.string()); }
    catch (const std::exception& e) { err = e.what(); return false; }
    catch (...) { err = "open failed"; return false; }
    if (!a.isOpen()) { err = "open failed"; return false; }
    return true;
}

std::string label(const FKeyDef& k)
{
    return "foreign key " + k.name + " (" + k.table + "." + join_fields(k.fields) + " -> " + k.parent + ")";
}

// ---- the catalog, kept while its two files keep their size and time ----------

struct CacheEntry { std::string stamp; std::vector<FKeyDef> defs; };
std::mutex g_cache_mu;
std::map<std::string, CacheEntry>& cache() { static std::map<std::string, CacheEntry> c; return c; }

std::string stamp_of(const fs::path& p)
{
    std::error_code ec;
    const auto n = fs::file_size(p, ec);
    if (ec) return "-";
    const auto t = fs::last_write_time(p, ec);
    return std::to_string(n) + "@" + (ec ? "0" : std::to_string(static_cast<long long>(t.time_since_epoch().count())));
}

} // namespace

std::string join_fields(const std::vector<std::string>& f)
{
    std::string out;
    for (const auto& s : f) out += (out.empty() ? "" : ", ") + s;
    return out;
}

bool check_enabled()
{
    const char* v = std::getenv("DOTTALK_FKEY_CHECK");
    return !(v && std::string(v) == "0");
}

fs::path table_file(const fs::path& dir, const std::string& name)
{
    const fs::path exact = dir / (name + ".dbf");
    if (file_exists(exact.string())) return exact;
    const fs::path lower = dir / (lower_copy(name) + ".dbf");
    if (file_exists(lower.string())) return lower;
    if (rules::path_is_virtual(exact.string())) return {};
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path p = it->path();
        if (up_copy(p.extension().string()) == ".DBF" && up_copy(p.stem().string()) == up_copy(name)) return p;
    }
    return {};
}

bool load_database(const std::string& schemas_dir, std::vector<FKeyDef>& out, std::string& err)
{
    out.clear();
    if (schemas_dir.empty()) return true;
    const std::string kp = fkey_path(schemas_dir).string();
    const std::string fp = fld_path(schemas_dir).string();
    if (!file_exists(kp)) return true;
    const bool virt = rules::path_is_virtual(kp);
    const std::string stamp = virt ? std::string() : stamp_of(kp) + "|" + stamp_of(fp);
    if (!virt) {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        const auto it = cache().find(schemas_dir);
        if (it != cache().end() && it->second.stamp == stamp) { out = it->second.defs; return true; }
    }

    std::vector<std::string> w;
    using Id = std::string;   // folder | table | name
    const auto id_of = [](const FKeyDef& k) { return k.dir + "|" + k.table + "|" + k.name; };
    std::vector<Id> order;
    std::map<Id, FKeyDef> by;
    scan_active(kp, w, [&](const xbase::DbArea& a) {
        FKeyDef k;
        k.table = up_copy(get(a, "TABLE_NAME"));
        k.dir = get(a, "TABLE_DIR");
        k.name = up_copy(get(a, "FKEY_NAME"));
        k.parent = up_copy(get(a, "PARENT_NAME"));
        k.parent_key = up_copy(get(a, "PARENT_KEY"));
        k.on_delete = up_copy(get(a, "ON_DELETE"));
        k.on_update = up_copy(get(a, "ON_UPDATE"));
        k.hard = up_copy(get(a, "ENFORCE")) == "HARD";
        k.origin = get(a, "ORIGIN");
        if (k.name.empty() || k.table.empty()) return;
        const Id id = id_of(k);
        if (!by.count(id)) order.push_back(id);
        by[id] = std::move(k);
    });
    std::map<Id, std::map<int, std::string>> parts;
    if (!file_exists(fp)) {
        if (!by.empty()) w.push_back(std::string(kFkeyFldTable) + " is missing");
    } else {
        scan_active(fp, w, [&](const xbase::DbArea& a) {
            FKeyDef k;
            k.table = up_copy(get(a, "TABLE_NAME"));
            k.dir = get(a, "TABLE_DIR");
            k.name = up_copy(get(a, "FKEY_NAME"));
            int seq = 0;
            try { seq = std::stoi("0" + get(a, "KEY_SEQ")); } catch (...) {}
            parts[id_of(k)][seq] = up_copy(get(a, "FIELD_NAME"));
        });
    }
    for (const auto& id : order) {
        FKeyDef& k = by[id];
        int expect = 1;
        for (const auto& [seq, f] : parts[id]) {
            if (seq != expect++ || f.empty()) { k.fields.clear(); break; }
            k.fields.push_back(f);
        }
        if (k.fields.empty()) { w.push_back("foreign key " + k.table + "." + k.name + " has no fields or a gap in KEY_SEQ"); continue; }
        out.push_back(k);
    }
    if (!w.empty()) {
        err = "the foreign key catalog in " + schemas_dir + " could not be read: " + w.front();
        out.clear();
        return false;
    }
    if (!virt) {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        cache()[schemas_dir] = CacheEntry{stamp, out};
    }
    return true;
}

namespace {

bool keys_for_table(const std::string& schemas_dir, const fs::path& table_dir, const std::string& table,
                    std::vector<FKeyDef>& as_child, std::vector<FKeyDef>& as_parent, std::string& err)
{
    as_child.clear();
    as_parent.clear();
    std::vector<FKeyDef> all;
    if (!load_database(schemas_dir, all, err)) return false;
    for (const auto& k : all) {
        if (k.table != table && k.parent != table) continue;
        if (!same_dir(schemas_dir, k, table_dir)) continue;
        if (k.table == table) as_child.push_back(k);
        if (k.parent == table) as_parent.push_back(k);
    }
    return true;
}

void keep_hard(std::vector<FKeyDef>& v)
{
    v.erase(std::remove_if(v.begin(), v.end(), [](const FKeyDef& k) { return !k.hard; }), v.end());
}

} // namespace

bool keys_for_area(const xbase::DbArea& A, std::vector<FKeyDef>& as_child,
                   std::vector<FKeyDef>& as_parent, std::string& err)
{
    as_child.clear();
    as_parent.clear();
    if (!A.isOpen()) return true;
    const std::string dir = dottalk::display::own_schemas_dir(A);
    if (dir.empty()) return true;
    return keys_for_table(dir, dir_of(A), rules::table_name_for_area(A), as_child, as_parent, err);
}

bool governs(const xbase::DbArea& A)
{
    if (!check_enabled()) return false;
    std::vector<FKeyDef> c, p;
    std::string err;
    if (!keys_for_area(A, c, p, err)) return true;
    keep_hard(c);
    keep_hard(p);
    return !c.empty() || !p.empty();
}

std::vector<std::string> referencing_fields(const xbase::DbArea& A)
{
    std::vector<std::string> out;
    std::vector<FKeyDef> c, p;
    std::string err;
    if (!check_enabled() || !keys_for_area(A, c, p, err)) return out;
    keep_hard(c);
    for (const auto& k : c) out.insert(out.end(), k.fields.begin(), k.fields.end());
    return out;
}

bool parent_key_fields(xbase::DbArea& parent, const std::string& key_name,
                       std::vector<int>& fields1, std::string& err)
{
    fields1.clear();
    if (key_name == kPrimaryWord) {
        fields1 = parent.primaryKeyFields();
        if (fields1.empty()) err = rules::table_name_for_area(parent) + " has no primary key";
        return !fields1.empty();
    }
    for (const auto& k : dottalk::keys::keys_for_area(parent)) {
        if (k.name != key_name) continue;
        for (const auto& f : k.fields) {
            const int at = field_at(parent, f);
            if (!at) { fields1.clear(); break; }
            fields1.push_back(at);
        }
    }
    if (fields1.empty()) err = rules::table_name_for_area(parent) + " has no unique key " + key_name;
    return !fields1.empty();
}

// ---- the locks ---------------------------------------------------------------

class Holds {
public:
    // `area` carries the lock. `reader` is opened once the lock is held: an
    // open area keeps the record count it was opened with, and another session
    // may have added rows while this one waited.
    struct Held {
        std::string id;
        std::unique_ptr<xbase::DbArea> area;
        std::unique_ptr<xbase::DbArea> reader;
        xbase::locks::Owner owner;
        bool acquired = false;
        ~Held()
        {
            if (!acquired || !area) return;
            std::string ignored;
            try { (void)xbase::locks::unlock_table(*area, owner, &ignored); } catch (...) {}
        }
    };
    std::vector<std::unique_ptr<Held>> held;

    xbase::DbArea* area(const std::string& id) const
    {
        for (const auto& h : held) if (h->id == id) return h->reader.get();
        return nullptr;
    }

    // Opens `file` and takes its table lock for this owner. A lock this owner
    // holds already is left as it is: it is not this check's to release.
    Verdict take(const std::string& id, const fs::path& file, const std::string& table, std::string& why)
    {
        if (area(id)) return Verdict::Ok;
        auto h = std::make_unique<Held>();
        h->id = id;
        h->area = std::make_unique<xbase::DbArea>();
        std::string err;
        if (!open_table(*h->area, file, err)) {
            why = "the foreign key check could not open " + table + " (" + err + "); nothing was written";
            return Verdict::CannotCheck;
        }
        h->owner = xbase::locks::current_owner();
        xbase::locks::LockHolder now;
        const bool ours = xbase::locks::table_lock_holder(*h->area, &now) && now.owner_id == h->owner.id;
        if (!ours && !h->area->isReadOnly()) {
            const auto deadline = std::chrono::steady_clock::now() +
                                  std::chrono::milliseconds(xbase::locks::write_wait_ms());
            for (;;) {
                xbase::locks::FenceFailure ff = xbase::locks::FenceFailure::None;
                if (xbase::locks::try_lock_table_commit_fence(*h->area, h->owner, &err, &ff)) {
                    h->acquired = true;
                    break;
                }
                if (ff != xbase::locks::FenceFailure::Busy) {
                    why = "the foreign key check could not lock " + table + " (" + err + "); nothing was written";
                    return Verdict::CannotCheck;
                }
                if (std::chrono::steady_clock::now() >= deadline) {
                    why = "the foreign key check waits for " + table + ", which another session holds (" + err +
                          "); nothing was written, try again";
                    return Verdict::Busy;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
        h->reader = std::make_unique<xbase::DbArea>();
        if (!open_table(*h->reader, file, err)) {
            why = "the foreign key check could not read " + table + " (" + err + "); nothing was written";
            return Verdict::CannotCheck;
        }
        held.push_back(std::move(h));
        return Verdict::Ok;
    }
};

namespace {

// One table of the write, as the rest of the group has to see it.
struct Member {
    const TableChange* t = nullptr;
    std::string id;           // path_id of the table
    fs::path dir;
    std::string name;
    std::vector<FKeyDef> child, parent;            // HARD only
    std::map<std::uint64_t, const RowChange*> by_recno;   // existing rows only
};

const Member* member_of(const std::vector<Member>& ms, const std::string& id)
{
    for (const auto& m : ms) if (m.id == id) return &m;
    return nullptr;
}

// The parent rows a child may name: the stored ones, corrected by what the
// same write does to the parent.
class ParentRows {
public:
    ParentRows(xbase::DbArea& p, std::vector<int> fields1, std::vector<Compare> how,
               const Member* m, bool primary)
        : p_(p), f_(std::move(fields1)), how_(std::move(how)), m_(m)
    {
        if (!m_) return;
        long long next = 0;
        const bool minted = primary && f_.size() == 1;
        CursorKeep keep(*m_->t->A);
        for (const auto& r : m_->t->rows) {
            if (r.insert) {
                if (r.deleted) continue;
                RowValues row = r.row;
                if (minted) {
                    // COMMIT mints a blank primary key at apply, counting up
                    // from here; an explicit higher number moves the count.
                    std::string v;
                    if (!value_of(*m_->t->A, f_[0], row, v) || blank(v)) {
                        if (!next) next = dottalk::rowkeys::identity_peek(*m_->t->A, f_[0]);
                        row.nulls.erase(f_[0]);
                        row.values[f_[0]] = std::to_string(next++);
                    } else {
                        try { const long long n = std::stoll(v); if (next && n >= next) next = n + 1; } catch (...) {}
                    }
                }
                std::string key;
                if (row_ref(*m_->t->A, f_, how_, row, key, nullptr)) added_.insert(key);
                continue;
            }
            if (r.deleted) { gone_.insert(r.recno); continue; }
            if (!r.recalled && !touches(f_, r.row)) continue;
            gone_.insert(r.recno);
            if (!m_->t->A->gotoRec64(r.recno) || !m_->t->A->readCurrent()) continue;
            if (m_->t->A->isDeleted() && !r.recalled) continue;
            std::string key;
            if (row_ref(*m_->t->A, f_, how_, r.row, key, nullptr)) added_.insert(key);
        }
    }

    bool has(const std::string& key, const std::string& text)
    {
        if (added_.count(key) || known_.count(key)) return true;
        if (all_read_) return false;
        if (f_.size() == 1 && how_[0] == Compare::Number && near(key, text)) { known_.insert(key); return true; }
        read_all();
        return known_.count(key) != 0;
    }

private:
    bool at(std::uint64_t r, std::string& key, bool& live)
    {
        if (!r || r > p_.recCount64() || !p_.gotoRec64(r) || !p_.readCurrent()) return false;
        live = !p_.isDeleted() && !gone_.count(r);
        return row_ref(p_, f_, how_, RowValues{}, key, nullptr);
    }

    // numeric_key sorts as the numbers do, so the search compares keys; the
    // length in front is the same for all of them.
    bool near(const std::string& key, const std::string& text)
    {
        std::string got;
        bool live = false;
        std::uint64_t guess = 0;
        try { guess = static_cast<std::uint64_t>(std::stoull(text)); } catch (...) {}
        if (at(guess, got, live) && live && got == key) return true;
        std::uint64_t lo = 1, hi = p_.recCount64();
        while (lo <= hi) {
            const std::uint64_t mid = lo + (hi - lo) / 2;
            if (!at(mid, got, live)) return false;
            if (got == key) return live;
            if (got < key) lo = mid + 1; else hi = mid - 1;
        }
        return false;
    }

    void read_all()
    {
        all_read_ = true;
        const std::uint64_t n = p_.recCount64();
        std::string key;
        bool live = false;
        for (std::uint64_t r = 1; r <= n; ++r) if (at(r, key, live) && live) known_.insert(key);
    }

    xbase::DbArea& p_;
    std::vector<int> f_;
    std::vector<Compare> how_;
    const Member* m_;
    std::unordered_set<std::string> added_, known_;
    std::set<std::uint64_t> gone_;
    bool all_read_ = false;
};

// The fields of both sides of `k`, and how each pair compares.
bool resolve(xbase::DbArea& child, xbase::DbArea& parent, const FKeyDef& k, std::vector<int>& cf,
             std::vector<int>& pf, std::vector<Compare>& how, std::string& err)
{
    cf.clear();
    how.clear();
    if (k.parent_fields.empty()) {
        if (!parent_key_fields(parent, k.parent_key, pf, err)) return false;
    } else {   // bound a moment ago; the key itself may not be stored yet
        pf.clear();
        for (const auto& f : k.parent_fields) {
            const int at = field_at(parent, f);
            if (!at) { err = k.parent + " has no field " + f; return false; }
            pf.push_back(at);
        }
    }
    if (pf.size() != k.fields.size()) {
        err = "the key of " + k.parent + " has " + std::to_string(pf.size()) + " field(s) and the foreign key " +
              std::to_string(k.fields.size());
        return false;
    }
    for (std::size_t i = 0; i < k.fields.size(); ++i) {
        const int f = field_at(child, k.fields[i]);
        if (!f) { err = k.table + " has no field " + k.fields[i]; return false; }
        cf.push_back(f);
        how.push_back(compare_as(type_of(child, f), type_of(parent, pf[i])));
    }
    return true;
}

Verdict cannot(const FKeyDef& k, const std::string& err, std::string& why)
{
    why = label(k) + " could not be checked: " + err + "; nothing was written";
    return Verdict::CannotCheck;
}

std::string still_used(const FKeyDef& k, const std::string& what, std::uint64_t n, std::uint64_t first)
{
    std::string m = "23000: " + what + " is still used by " + std::to_string(n) + " record(s) of " + k.table +
                    " (the first is record " + std::to_string(first) + ", foreign key " + k.name +
                    "); nothing was written";
    if (k.on_delete == "CASCADE" || k.on_delete == "SET NULL")
        m += ". ON DELETE " + k.on_delete + " is declared but not built yet: " +
             (k.on_delete == "CASCADE" ? "delete" : "clear") + " those records first";
    return m;
}

// Rows of the child of `k` that name one of `gone` once this write is done.
bool count_children(const FKeyDef& k, const fs::path& dir, const std::vector<Member>& ms, xbase::DbArea& parent,
                    const std::map<std::string, std::string>& gone, std::uint64_t& n, std::uint64_t& first,
                    std::string& value, std::string& err)
{
    n = first = 0;
    const fs::path file = table_file(dir, k.table);
    if (file.empty()) return true;   // no child table, no children
    xbase::DbArea c;
    if (!open_table(c, file, err)) { err = "cannot open " + k.table + " (" + err + ")"; return false; }
    std::vector<int> cf, pf;
    std::vector<Compare> how;
    if (!resolve(c, parent, k, cf, pf, how, err)) return false;
    const Member* m = member_of(ms, path_id(file));
    const std::uint64_t rows = c.recCount64();
    std::string key;
    for (std::uint64_t r = 1; r <= rows; ++r) {
        if (!c.gotoRec64(r) || !c.readCurrent()) {
            err = "record " + std::to_string(r) + " of " + k.table + " could not be read";
            return false;
        }
        bool live = !c.isDeleted();
        RowValues row;
        if (m) {
            const auto it = m->by_recno.find(r);
            if (it != m->by_recno.end()) {
                if (it->second->deleted) live = false;
                else if (it->second->recalled) live = true;
                row = it->second->row;
                row.from_current = true;
            }
        }
        if (!live || !row_ref(c, cf, how, row, key, nullptr)) continue;
        const auto g = gone.find(key);
        if (g == gone.end()) continue;
        if (!n++) { first = r; value = g->second; }
    }
    return true;
}

} // namespace

Verdict check(const std::vector<TableChange>& group, HoldsPtr& holds, std::string& why)
{
    holds.reset();
    why.clear();
    if (!check_enabled()) return Verdict::Ok;

    std::vector<Member> ms;
    bool any = false;
    for (const auto& t : group) {
        if (!t.A || !t.A->isOpen()) continue;
        Member m;
        m.t = &t;
        std::string err;
        if (!keys_for_area(*t.A, m.child, m.parent, err)) {
            why = err + "; nothing was written";
            return Verdict::CannotCheck;
        }
        keep_hard(m.child);
        keep_hard(m.parent);
        any = any || !m.child.empty() || !m.parent.empty();
        ms.push_back(std::move(m));
    }
    if (!any) return Verdict::Ok;
    for (auto& m : ms) {
        m.id = path_id(m.t->A->filename());
        m.dir = dir_of(*m.t->A);
        m.name = rules::table_name_for_area(*m.t->A);
        for (const auto& r : m.t->rows) if (!r.insert) m.by_recno[r.recno] = &r;
    }

    // Which parents this write leans on. A child row that leaves its reference
    // alone, or has none, needs no look at the parent and no lock.
    struct Ref { const Member* m; const FKeyDef* k; std::vector<const RowChange*> rows; fs::path file; std::string id; };
    std::vector<Ref> refs;
    std::map<std::string, std::pair<fs::path, std::string>> parents;   // id -> file, name; sorted
    for (const auto& m : ms) {
        xbase::DbArea& A = *m.t->A;
        for (const auto& k : m.child) {
            std::vector<int> cf;
            for (const auto& f : k.fields) cf.push_back(field_at(A, f));
            if (std::count(cf.begin(), cf.end(), 0)) return cannot(k, k.table + " lacks one of its fields", why);
            Ref ref{&m, &k, {}, {}, {}};
            CursorKeep keep(A);
            for (const auto& r : m.t->rows) {
                if (r.deleted || (!r.insert && !r.recalled && !touches(cf, r.row))) continue;
                if (!r.insert) {
                    if (!A.gotoRec64(r.recno) || !A.readCurrent())
                        return cannot(k, "record " + std::to_string(r.recno) + " could not be read", why);
                    if (A.isDeleted() && !r.recalled) continue;   // a deleted row refers to nothing
                }
                // Type does not matter for "is there a value".
                std::string v;
                bool has = true;
                for (int f : cf) has = has && value_of(A, f, r.row, v) && !blank(v);
                if (has) ref.rows.push_back(&r);
            }
            if (ref.rows.empty()) continue;
            ref.file = table_file(m.dir, k.parent);
            if (ref.file.empty()) return cannot(k, "table " + k.parent + " is not in " + m.dir.string(), why);
            ref.id = path_id(ref.file);
            parents[ref.id] = {ref.file, k.parent};
            refs.push_back(std::move(ref));
        }
    }
    struct Loss { const Member* m; const FKeyDef* k; };
    std::vector<Loss> losses;
    for (const auto& m : ms) {
        for (const auto& k : m.parent) {
            bool need = false;
            for (const auto& r : m.t->rows) need = need || (!r.insert && (r.deleted || !r.row.values.empty() || !r.row.nulls.empty()));
            if (!need) continue;
            // A primary key never changes, so only a delete can take one away.
            if (k.parent_key == kPrimaryWord &&
                std::none_of(m.t->rows.begin(), m.t->rows.end(), [](const RowChange& r) { return r.deleted && !r.insert; }))
                continue;
            parents[m.id] = {fs::path(m.t->A->filename()), m.name};
            losses.push_back({&m, &k});
        }
    }
    if (refs.empty() && losses.empty()) return Verdict::Ok;

    auto h = std::make_shared<Holds>();
    for (const auto& [id, p] : parents) {
        const Verdict v = h->take(id, p.first, p.second, why);
        if (v != Verdict::Ok) return v;
    }

    // Child side: every reference names a live parent row.
    for (const auto& ref : refs) {
        const FKeyDef& k = *ref.k;
        xbase::DbArea& A = *ref.m->t->A;
        xbase::DbArea& P = *h->area(ref.id);
        std::vector<int> cf, pf;
        std::vector<Compare> how;
        std::string err;
        if (!resolve(A, P, k, cf, pf, how, err)) return cannot(k, err, why);
        ParentRows parent(P, pf, how, member_of(ms, ref.id), k.parent_key == kPrimaryWord);
        CursorKeep keep(A);
        for (const RowChange* r : ref.rows) {
            std::string old, key, text;
            if (!r->insert) {
                if (!A.gotoRec64(r->recno) || !A.readCurrent())
                    return cannot(k, "record " + std::to_string(r->recno) + " could not be read", why);
                if (!r->recalled && !row_ref(A, cf, how, RowValues{}, old, nullptr)) old.clear();
            }
            if (!row_ref(A, cf, how, r->row, key, &text)) continue;
            // An unchanged reference still counts when this write takes its
            // parent away; the parent side below sees that.
            if (!old.empty() && old == key) continue;
            if (parent.has(key, text)) continue;
            why = "23000: " + join_fields(k.fields) + " = " + text + " names no record of " + k.parent + " (" + (r->insert ? std::string("a new record") : "record " + std::to_string(r->recno)) + " of " +
                  k.table + ", foreign key " + k.name + "); nothing was written";
            return Verdict::Refused;
        }
    }

    // Parent side: no row may leave while a child still names it.
    for (const auto& loss : losses) {
        const FKeyDef& k = *loss.k;
        xbase::DbArea& A = *loss.m->t->A;
        xbase::DbArea& P = *h->area(loss.m->id);
        std::string err;
        std::vector<int> pf;
        if (!parent_key_fields(P, k.parent_key, pf, err)) return cannot(k, err, why);
        // How the pair compares depends on the child's field types.
        std::vector<Compare> how;
        {
            const fs::path file = table_file(loss.m->dir, k.table);
            if (file.empty()) continue;
            xbase::DbArea c;
            if (!open_table(c, file, err)) return cannot(k, "cannot open " + k.table + " (" + err + ")", why);
            std::vector<int> cf, again;
            if (!resolve(c, P, k, cf, again, how, err)) return cannot(k, err, why);
        }
        std::map<std::string, std::string> gone;   // key -> its text
        std::set<std::string> kept;                // keys this write gives to a row
        CursorKeep keep(A);
        for (const auto& r : loss.m->t->rows) {
            std::string key, text;
            if (r.insert) {
                if (!r.deleted && row_ref(A, pf, how, r.row, key, nullptr)) kept.insert(key);
                continue;
            }
            if (!r.deleted && !touches(pf, r.row)) continue;
            if (!P.gotoRec64(r.recno) || !P.readCurrent())
                return cannot(k, "record " + std::to_string(r.recno) + " of " + k.parent + " could not be read", why);
            if (P.isDeleted()) continue;
            const bool had = row_ref(P, pf, how, RowValues{}, key, &text);
            if (!r.deleted) {
                std::string now;
                if (row_ref(P, pf, how, r.row, now, nullptr)) kept.insert(now);
                if (had && now == key) continue;
            }
            if (had) gone[key] = text;
        }
        for (const auto& key : kept) gone.erase(key);
        if (gone.empty()) continue;
        std::uint64_t n = 0, first = 0;
        std::string value;
        if (!count_children(k, loss.m->dir, ms, P, gone, n, first, value, err)) return cannot(k, err, why);
        if (!n) continue;
        std::vector<std::string> names;
        for (int f : pf) names.push_back(up_copy(P.fields()[static_cast<std::size_t>(f - 1)].name));
        why = still_used(k, k.parent + " " + join_fields(names) + " = " + value, n, first);
        return Verdict::Refused;
    }

    holds = std::move(h);
    return Verdict::Ok;
}

Verdict check_delete(xbase::DbArea& A, const std::vector<std::uint64_t>& recnos, HoldsPtr& holds, std::string& why)
{
    TableChange t;
    t.A = &A;
    for (const auto r : recnos) { RowChange c; c.recno = r; c.deleted = true; t.rows.push_back(std::move(c)); }
    return check({t}, holds, why);
}

Verdict check_recall(xbase::DbArea& A, const std::vector<std::uint64_t>& recnos, HoldsPtr& holds, std::string& why)
{
    TableChange t;
    t.A = &A;
    for (const auto r : recnos) { RowChange c; c.recno = r; c.recalled = true; t.rows.push_back(std::move(c)); }
    return check({t}, holds, why);
}

Verdict check_table_removed(const fs::path& dbf, HoldsPtr& holds, std::string& why)
{
    holds.reset();
    why.clear();
    if (!check_enabled() || !file_exists(dbf.string())) return Verdict::Ok;
    const auto chain = rules::schemas_chain_for_dir(dbf.parent_path().string());
    if (chain.empty()) return Verdict::Ok;
    const std::string table = up_copy(dbf.stem().string());
    std::vector<FKeyDef> child, parent;
    std::string err;
    if (!keys_for_table(chain.front(), dbf.parent_path(), table, child, parent, err)) {
        why = err + "; nothing was written";
        return Verdict::CannotCheck;
    }
    keep_hard(parent);
    if (parent.empty()) return Verdict::Ok;

    auto h = std::make_shared<Holds>();
    const std::string id = path_id(dbf);
    const Verdict v = h->take(id, dbf, table, why);
    if (v != Verdict::Ok) return v;
    xbase::DbArea& P = *h->area(id);
    for (const auto& k : parent) {
        if (k.table == table) continue;   // its own rows go with it
        const fs::path file = table_file(dbf.parent_path(), k.table);
        if (file.empty()) continue;
        xbase::DbArea c;
        if (!open_table(c, file, err)) return cannot(k, "cannot open " + k.table + " (" + err + ")", why);
        std::vector<int> cf, pf;
        std::vector<Compare> how;
        if (!resolve(c, P, k, cf, pf, how, err)) return cannot(k, err, why);
        std::uint64_t n = 0, first = 0;
        const std::uint64_t rows = c.recCount64();
        std::string key;
        for (std::uint64_t r = 1; r <= rows; ++r) {
            if (!c.gotoRec64(r) || !c.readCurrent())
                return cannot(k, "record " + std::to_string(r) + " of " + k.table + " could not be read", why);
            if (c.isDeleted() || !row_ref(c, cf, how, RowValues{}, key, nullptr)) continue;
            if (!n++) first = r;
        }
        if (!n) continue;
        why = "23000: table " + table + " is still used by " + std::to_string(n) + " record(s) of " + k.table +
              " (the first is record " + std::to_string(first) + ", foreign key " + k.name + "); nothing was changed";
        return Verdict::Refused;
    }
    holds = std::move(h);
    return Verdict::Ok;
}

bool find_orphans(xbase::DbArea& child, const FKeyDef& k, Orphans& out, std::string& err)
{
    out = Orphans{};
    const fs::path file = table_file(dir_of(child), k.parent);
    if (file.empty()) { err = "table " + k.parent + " is not in " + dir_of(child).string(); return false; }
    xbase::DbArea P;
    if (!open_table(P, file, err)) { err = "cannot open " + k.parent + " (" + err + ")"; return false; }
    std::vector<int> cf, pf;
    std::vector<Compare> how;
    if (!resolve(child, P, k, cf, pf, how, err)) return false;
    ParentRows parent(P, pf, how, nullptr, false);
    CursorKeep keep(child);
    const std::uint64_t n = child.recCount64();
    std::string key, text;
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!child.gotoRec64(r) || !child.readCurrent()) {
            err = "record " + std::to_string(r) + " of " + k.table + " could not be read";
            return false;
        }
        if (child.isDeleted() || !row_ref(child, cf, how, RowValues{}, key, &text)) continue;
        if (parent.has(key, text)) continue;
        ++out.count;
        if (out.first.size() < 10) out.first.emplace_back(r, text);
    }
    return true;
}

} // namespace dottalk::fkeys
