// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: reading and advancing the AUTOINC counters in SYSKEYSEQ
// project: project.x64base.runtime
// lane: AIF-156
// owner: member.derald
// status: supported

// autoinc_catalog.cpp -- see include/cli/autoinc_catalog.hpp. Compiled into
// the SQL core too, so the ODBC driver and x64base_sqld number a classic
// table's rows as the CLI does. Declaring is key_catalog.cpp (CLI only).

#include "cli/autoinc_catalog.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/rule_catalog.hpp"
#include "xbase.hpp"
#include "xbase/autoinc_hooks.hpp"

#include <filesystem>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;
using namespace dottalk::display::detail;

namespace dottalk::keys {

namespace {

// Open SYSKEYSEQ on the live row of A's table. False when there is none.
bool open_at_row(const xbase::DbArea& A, xbase::DbArea& cat, xbase::DbArea::OpenMode mode)
{
    const std::string dir = dottalk::display::own_schemas_dir(A);
    if (dir.empty()) return false;
    const std::string path = (fs::path(dir) / (std::string(kKeySeqTable) + ".dbf")).string();
    if (!file_exists(path)) return false;
    cat.open(path, mode);
    if (!cat.isOpen()) return false;
    const std::string table = rules::table_name_for_area(A);
    const std::string where = seq_table_dir(dir, rules::table_dir_for_area(A));
    for (std::uint64_t r = cat.recCount64(); r >= 1; --r) {   // the newest declaration is last
        if (!cat.gotoRec64(r) || !cat.readCurrent() || cat.isDeleted()) continue;
        if (up_copy(get(cat, "ACTIVE")) == "T" && up_copy(get(cat, "TABLE_NAME")) == table &&
            get(cat, "TABLE_DIR") == where)
            return true;
    }
    cat.close();
    return false;
}

bool find_counter(const xbase::DbArea& A, xbase::autoinc_hooks::Counter& out)
{
    try {
        xbase::DbArea cat;
        if (!open_at_row(A, cat, xbase::DbArea::OpenMode::ReadOnly)) return false;
        out.field = up_copy(get(cat, "FIELD_NAME"));
        out.next = std::stoll(get(cat, "NEXT_NO"));
        out.step = std::stoi(get(cat, "STEP"));
        return !out.field.empty() && out.step >= 1;
    } catch (...) { return false; }
}

bool store_counter(xbase::DbArea& A, long long next)
{
    try {
        xbase::DbArea cat;
        if (!open_at_row(A, cat, xbase::DbArea::OpenMode::ReadWrite)) return false;
        const int col = idx1(cat, "NEXT_NO");
        return col > 0 && cat.set(col, std::to_string(next)) && cat.writeCurrent();
    } catch (...) { return false; }
}

bool has_database(const xbase::DbArea& A) { return !dottalk::display::own_schemas_dir(A).empty(); }

} // namespace

std::string seq_table_dir(const std::string& schemas_dir, const std::string& table_dir)
{
    std::error_code ec;
    const fs::path to = fs::weakly_canonical(table_dir, ec);
    const fs::path rel = to.lexically_relative(fs::weakly_canonical(schemas_dir, ec));
    return rel.empty() ? to.generic_string() : rel.generic_string();
}

bool install_autoinc_counter()
{
    xbase::autoinc_hooks::install(xbase::autoinc_hooks::Reader{&find_counter, &store_counter, &has_database});
    return true;
}

} // namespace dottalk::keys
