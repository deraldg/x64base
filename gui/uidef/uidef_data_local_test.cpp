// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that an in-process grid cursor finds FOR matches past its first page
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_data_local_test.cpp -- LocalCursor::page over 205 rows.
//
// DbTupleStream::next_page(n) steps n records and keeps the ones a FOR filter
// passes, so a page that stopped at the first short read missed every match
// past the first n records (found by the Workbench shared-grids thread,
// 2026-12-19: FOR NUMBER > 200, page(100) gave 0 rows). This pins the fix for
// both SET DELETED OFF and ON, and that the last record is not repeated.
#include "uidef_data.hpp"

#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "cli/settings.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>

void shell_bind_engine(xbase::XBaseEngine* engine) noexcept;
// The host's half of shutdown (wx_host.cpp); this test never shuts down.
void uidef_host_release() {}

namespace {
int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}
std::string first_last(const std::vector<dottalk::TupleRow>& rows) {
    if (rows.empty()) return "none";
    auto num = [](const dottalk::TupleRow& r) {
        std::string v = r.values.empty() ? "" : r.values.back();
        const auto b = v.find_first_not_of(' ');
        return b == std::string::npos ? std::string() : v.substr(b);
    };
    return num(rows.front()) + ".." + num(rows.back());
}
} // namespace

int main() {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() /
        ("uidef_data_local_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    const auto table = root / "PEOPLE.dbf";
    std::string error;
    if (!xbase::dbf_create::create_dbf(table.string(), {{"NAME", 'C', 24}, {"NUMBER", 'N', 8}},
                                       xbase::dbf_create::Flavor::X64, error)) {
        std::printf("FAIL fixture: %s\n", error.c_str());
        return 1;
    }
    {
        xbase::DbArea area; area.open(table.string());
        for (int n = 1; n <= 205; ++n)
            if (!(area.appendBlank() && area.set(1, "Person " + std::to_string(n)) &&
                  area.set(2, std::to_string(n)) && area.writeCurrent())) {
                std::printf("FAIL fixture row %d\n", n);
                return 1;
            }
    }
    {
        xbase::XBaseEngine eng;
        shell_bind_engine(&eng);
        eng.selectArea(0);
        eng.area(0).open(table.string());
        auto& data = uidef::data::provider();
        for (const bool deleted_on : {false, true}) {
            cli::Settings::instance().deleted_on = deleted_on;
            const std::string mode = deleted_on ? " (SET DELETED ON)" : " (SET DELETED OFF)";
            auto cur = data.cursor("PEOPLE.*", 0, "PEOPLE");
            auto all = cur->page(200);
            check(all.size() == 200 && first_last(all) == "1..200", "200 of 205 rows, 1..200" + mode);
            auto rest = cur->page(300);
            check(rest.size() == 205 && first_last(rest) == "1..205", "all 205 rows once, no repeat" + mode);
            cur->set_filter("NUMBER > 200");
            auto late = cur->page(100);
            check(late.size() == 5 && first_last(late) == "201..205",
                  "FOR NUMBER > 200 finds 201..205 past the first page" + mode + ", got " +
                  std::to_string(late.size()));
            cur->set_filter("NUMBER < 6");
            auto early = cur->page(100);
            check(early.size() == 5 && first_last(early) == "1..5", "FOR NUMBER < 6 finds 1..5" + mode);
            cur->set_filter("NUMBER > 1000");
            check(cur->page(50).empty(), "a filter nothing passes gives no rows and stops" + mode);
            cur->set_filter("NUMBER > 150");
            auto capped = cur->page(20);
            check(capped.size() == 20 && first_last(capped) == "151..170", "max_rows still caps the page" + mode);
        }
        cli::Settings::instance().deleted_on = false;
        eng.area(0).close();
        shell_bind_engine(nullptr);
    }
    std::error_code ec;
    fs::remove_all(root, ec);
    std::printf("%s uidef_data_local_test (%d failure(s))\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
