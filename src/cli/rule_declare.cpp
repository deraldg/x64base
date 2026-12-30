// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the checks made when a REQUIRED or DEFAULT rule is declared
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// src/cli/rule_declare.cpp -- contract: rule_declare.hpp.

#include "cli/rule_declare.hpp"

#include "cli/new_row.hpp"
#include "cli/rule_catalog_write.hpp"
#include "cli/scan_selector.hpp"
#include "cli/unique_registry.hpp"
#include "cli/workarea_cursor_restore.hpp"
#include "filters/filter_registry.hpp"
#include "memo/memo_text_strict.hpp"
#include "workareas.hpp"
#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/x64_memo_slot.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>

namespace fs = std::filesystem;

namespace dottalk::constraints::rules::declare {
namespace {

constexpr std::size_t kListed = 10;   // record numbers named per field

std::string up(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

// Rows with a problem in one field: how many, and the first few.
struct Rows {
    std::uint64_t count = 0;
    std::vector<std::uint64_t> first;
    void add(std::uint64_t recno) { if (++count <= kListed) first.push_back(recno); }
    std::string text() const
    {
        std::string out = count == 1 ? "record " : "records ";
        for (std::size_t i = 0; i < first.size(); ++i) out += (i ? ", " : "") + std::to_string(first[i]);
        if (count > first.size()) out += ", ... and " + std::to_string(count - first.size()) + " more";
        return out;
    }
};

int field_of(const xbase::DbArea& a, const std::string& name)
{
    for (std::size_t i = 0; i < a.fields().size(); ++i)
        if (up(a.fields()[i].name) == name) return static_cast<int>(i) + 1;
    return 0;
}

// A field REQUIRED says nothing about: the PRIMARY key and an AUTOINC field are numbered by the file,
// and a memo slot of a non-x64 table holds a pointer, not the text.
bool not_checked(const xbase::DbArea& a, int field1)
{
    const auto& f = a.fields()[static_cast<std::size_t>(field1 - 1)];
    if (unique_reg::primary_field(a) == up(f.name) || a.isAutoIncField(field1)) return true;
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
    return a.versionByte() != xbase::DBF_VERSION_64 && (t == 'M' || t == 'G' || t == 'P' || t == 'W');
}

// What the row stores in the field, "" for NULL. An x64 memo or BLOB slot reads
// as an object number; 0, or a slot APPEND left as spaces, means it has none.
std::string value_of(const xbase::DbArea& a, int field1)
{
    if (a.fieldIsNull(field1)) return {};
    std::string v = a.get(field1);
    if (xbase::is_x64_object_slot(a, field1)) {
        const auto id = xbase::parse_u64_or_zero(v);
        if (id == 0 || id == dottalk::memo::kSpaceFilledMemoSlot) return {};
    }
    return v;
}

// The table a binding speaks about: the file of an open area with that name in
// this database, else <db>/dbf/<T>.dbf or <db>/<T>.dbf. Read through a handle
// of its own, so no cursor moves and SET FILTER hides nothing.
bool open_table(const std::string& schemas_dir, const std::string& table, xbase::DbArea& out)
{
    const fs::path db = fs::path(schemas_dir).parent_path();
    std::vector<fs::path> found;
    for (std::size_t i = 0; i < workareas::count(); ++i) {
        const xbase::DbArea* a = workareas::db_const(i);
        if (!a || !a->isOpen() || table_name_for_area(*a) != table) continue;
        const auto chain = schemas_chain_for_area(*a);
        std::error_code ec;
        if (!chain.empty() && (chain.front() == schemas_dir || fs::equivalent(chain.front(), schemas_dir, ec)))
            found.emplace_back(a->filename());
    }
    for (const fs::path& dir : {db / "dbf", db / "DBF", db}) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (up(e.path().filename().string()) == table + ".DBF") found.push_back(e.path());
    }
    for (const auto& path : found) {
        try {
            out.open(path.string(), path_is_virtual(path.string()) ? xbase::DbArea::OpenMode::ReadWrite
                                                                   : xbase::DbArea::OpenMode::ReadOnly);
            if (out.isOpen()) return true;
        } catch (...) {}
    }
    return false;
}

bool check_change(const std::string& schemas_dir, const std::string& table, const std::string& field,
                  const FieldConstraint& before, const FieldConstraint& after, bool nocheck,
                  std::vector<std::string>& notes, std::string& err)
{
    const bool now_required = after.required && !before.required;
    if (!now_required && !after.default_value) return true;
    const std::string name = table + "." + field;

    xbase::DbArea a;
    if (!open_table(schemas_dir, table, a)) {
        notes.push_back("table " + table + " was not found in this database, so its rows" +
                        (after.default_value ? " and the default" : "") + " were not checked");
        return true;
    }
    const int field1 = field_of(a, field);
    if (!field1) {
        notes.push_back(table + " has no field " + field + ", so this rule does nothing until it has one");
        return true;
    }
    if (not_checked(a, field1)) return true;

    std::string why;
    if (after.default_value && !newrow::default_fits(a, field1, after, why)) {
        err = "REFUSED -- DEFAULT " + *after.default_value + " cannot be stored in " + name + ": " + why + ".";
        return false;
    }
    if (!now_required) return true;
    if (nocheck) {
        notes.push_back(name + ": existing rows were not checked (NOCHECK); VALIDATE RULES lists any that are blank");
        return true;
    }
    Rows blank;
    std::uint64_t live = 0;
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent()) {
            err = "REFUSED -- record " + std::to_string(r) + " of " + table + " could not be read";
            return false;
        }
        if (a.isDeleted()) continue;
        ++live;
        if (value_of(a, field1).find_first_not_of(' ') == std::string::npos) blank.add(r);
    }
    if (blank.count == 0) return true;
    err = "REFUSED -- " + name + " is blank or NULL in " + std::to_string(blank.count) + " of " +
          std::to_string(live) + " row(s): " + blank.text() +
          ". Give them a value first, or add NOCHECK to make it REQUIRED for new rows anyway.";
    return false;
}

} // namespace

FieldConstraint effective(const std::string& schemas_dir, const Binding& b, const RuleDef* pending)
{
    FieldConstraint base;
    if (!b.rule.empty()) {
        if (pending && pending->name == b.rule) base = pending->c;
        else for (const auto& dir : schemas_chain_for_dir(fs::path(schemas_dir).parent_path().string())) {
            const auto db = load_database(dir);
            const auto r = db->rules.find(b.rule);
            if (r == db->rules.end()) continue;
            base = r->second.c;
            break;
        }
    }
    return b.ov.any() ? apply_overrides(base, b.ov, b.field) : base;
}

bool check_binding(const std::string& schemas_dir, const Binding& b, bool nocheck,
                   std::vector<std::string>& notes, std::string& err)
{
    Binding old;
    const auto db = load_database(schemas_dir);
    if (const auto t = db->bindings.find(b.table); t != db->bindings.end())
        if (const auto f = t->second.find(b.field); f != t->second.end()) old = f->second;
    return check_change(schemas_dir, b.table, b.field, effective(schemas_dir, old), effective(schemas_dir, b),
                        nocheck, notes, err);
}

bool check_rule(const std::string& schemas_dir, const RuleDef& r, bool nocheck,
                std::vector<std::string>& notes, std::string& err)
{
    const auto db = load_database(schemas_dir);
    for (const auto& [table, fields] : db->bindings)
        for (const auto& [field, b] : fields)
            if (b.rule == r.name &&
                !check_change(schemas_dir, table, field, effective(schemas_dir, b), effective(schemas_dir, b, &r),
                              nocheck, notes, err))
                return false;
    return true;
}

struct CopyCheck::State {
    struct Field { int field1; std::string name; Rows blank; };
    std::vector<Field> fields;
    std::uint64_t live = 0;
    std::string unread;
};

CopyCheck::~CopyCheck() = default;

CopyCheck::CopyCheck(const xbase::DbArea& src, const std::string& dst_dir, const std::vector<int>& fields1)
    : st_(std::make_unique<State>())
{
    const std::string table = table_name_for_area(src), src_dir = table_dir_for_area(src);
    const std::string dst = write::carry_destination(table, src_dir, dst_dir);
    if (dst.empty()) return;
    const std::string own = schemas_chain_for_dir(src_dir).front();
    const auto db = load_database(own);
    for (const auto& [field, b] : db->bindings.at(table)) {
        const int f1 = field_of(src, field);
        if (!f1 || not_checked(src, f1)) continue;
        if (!fields1.empty() && std::find(fields1.begin(), fields1.end(), f1) == fields1.end()) continue;
        // A rule of this name that the destination already sees is the one the
        // new table will use; otherwise the source's definition is copied in.
        bool seen_there = false;
        for (const auto& d : schemas_chain_for_dir(dst_dir)) seen_there |= load_database(d)->rules.count(b.rule) != 0;
        if (effective(seen_there ? dst : own, b).required) st_->fields.push_back({f1, table + "." + field, {}});
    }
}

bool CopyCheck::any() const { return !st_->fields.empty(); }

void CopyCheck::row(const xbase::DbArea& src, std::uint64_t recno)
{
    if (!any() || src.isDeleted()) return;
    ++st_->live;
    for (auto& f : st_->fields)
        if (value_of(src, f.field1).find_first_not_of(' ') == std::string::npos) f.blank.add(recno);
}

void CopyCheck::whole_file(const xbase::DbArea& src)
{
    if (!any()) return;
    xbase::DbArea a;
    const std::string path = src.filename();
    try {
        a.open(path, path_is_virtual(path) ? xbase::DbArea::OpenMode::ReadWrite : xbase::DbArea::OpenMode::ReadOnly);
    } catch (...) {}
    if (!a.isOpen()) { st_->unread = "the table could not be read to check its REQUIRED fields"; return; }
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent()) {
            st_->unread = "record " + std::to_string(r) + " could not be read";
            return;
        }
        row(a, r);
    }
}

std::string CopyCheck::refusal() const
{
    if (!st_->unread.empty()) return st_->unread;
    std::string out;
    for (const auto& f : st_->fields)
        if (f.blank.count)
            out += (out.empty() ? "" : "; ") + f.name + " is REQUIRED and is blank or NULL in " +
                   std::to_string(f.blank.count) + " of " + std::to_string(st_->live) + " row(s): " + f.blank.text();
    return out;
}

void report_breaches(xbase::DbArea& A, const std::string& field, const std::string& for_text)
{
    struct Check {
        int field1;
        std::string name;
        FieldConstraint c;
        Rows rows;
        std::string why;   // the first row's reason
    };
    const bool all = field.empty() || up(field) == "ALL";
    if (!all && field_of(A, up(field)) == 0) {
        std::cout << "VALIDATE RULES: no field " << field << " in " << table_name_for_area(A) << "\n";
        return;
    }
    std::vector<Check> checks;
    for (int i = 1; i <= static_cast<int>(A.fields().size()); ++i) {
        const std::string name = up(A.fields()[static_cast<std::size_t>(i - 1)].name);
        if (!all && name != up(field)) continue;
        const auto c = rules::constraint_for_field(A, i);
        if (c && !not_checked(A, i)) checks.push_back({i, name, *c, {}, {}});
    }
    if (checks.empty()) {
        std::cout << "VALIDATE RULES: " << table_name_for_area(A) << (all ? "" : "." + up(field))
                  << " has no rule to check (RULE STATUS lists the rules)\n";
        return;
    }

    std::unique_ptr<cli::scan::RowMatcher> match;
    if (!for_text.empty()) {
        try {
            match = std::make_unique<cli::scan::RowMatcher>(A, for_text);
        } catch (const std::exception& e) {
            std::cout << "VALIDATE RULES: FOR condition refused: " << e.what() << "\n";
            return;
        }
    } else if (filter::has_active_filter(&A)) {
        std::cout << "VALIDATE RULES: note - SET FILTER is on; this check reads every row "
                     "(VALIDATE RULES <field>|ALL FOR <condition> checks part of the table).\n";
    }

    std::string err;
    dottalk::tupleaugment::WorkAreaCursorRestore cursors;
    if (!cursors.snapshot(err)) { std::cout << "VALIDATE RULES: " << err << "\n"; return; }

    std::uint64_t read = 0, unread = 0, bad = 0;
    const std::uint64_t n = A.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!A.gotoRec64(r) || !A.readCurrent()) { ++unread; continue; }
        if (A.isDeleted() || (match && !match->test(A))) continue;
        ++read;
        bool row_bad = false;
        for (auto& k : checks) {
            if (validate_value_against(k.c, A, k.field1, value_of(A, k.field1), err)) continue;
            if (k.rows.count == 0) k.why = err;
            k.rows.add(r);
            row_bad = true;
        }
        bad += row_bad;
    }
    for (const auto& k : checks)
        if (k.rows.count)
            std::cout << "  " << k.name << ": " << k.rows.count << " row(s), " << k.rows.text()
                      << "\n    " << k.why << "\n";
    for (const auto& k : checks) {
        if (k.c.default_value && !newrow::default_fits(A, k.field1, k.c, err))
            std::cout << "  " << k.name << ": its DEFAULT " << *k.c.default_value << " cannot be stored: " << err << "\n";
    }
    std::cout << "VALIDATE RULES: " << (bad || unread ? "FAILED" : "OK") << " - " << table_name_for_area(A) << ", "
              << checks.size() << " field(s) with a rule, " << bad << " of " << read << " row(s) break one"
              << (match ? " among rows FOR " + for_text : std::string());
    if (unread) std::cout << "; " << unread << " row(s) could not be read";
    if (match && match->eval_error_rows())
        std::cout << "; " << match->eval_error_rows() << " row(s) where the condition could not be evaluated: "
                  << match->eval_error();
    std::cout << ". Deleted rows are left out.\n";
}

} // namespace dottalk::constraints::rules::declare
