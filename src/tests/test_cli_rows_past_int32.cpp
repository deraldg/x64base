// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: the CLI's search, count, scope and append commands on record numbers past 2^31-1
// project: project.x64base.runtime
// lane: AIF-027
// owner: member.derald
// status: supported

// src/tests/test_cli_rows_past_int32.cpp
//
// RECNO64 at the command surface. test_recno64_sparse_e2e proves that DbArea
// reads a record past 2^31; this one runs the REAL CLI on such a table. Until
// 2026-12-30 SEEK, LOCATE and SQLSEL found nothing there, not even row 2, because
// they read the narrow recCount(), which answers -1 past 2^31-1.
//
// The CLI builds a 3-row x64 table with two tags; this program then sets the
// record count to 2^31+50 in the header and extends the file as a SPARSE hole
// (43 GB logical, a few KB on disk). The hole reads as blank live rows. The CLI
// then appends two real rows past the boundary, so the tags hold five keys and
// every step below is quick: nothing walks the two billion rows. The full scans
// (SQLSEL COUNT(*) and LIMIT, SEEK without an index to the end) take minutes; pass --full
// as a third argument to run them too.
//
// Usage: test_cli_rows_past_int32 <dottalkpp exe> <scratch dir> [--full]
// Exit 77 (CTest SKIP) when the file system cannot make a sparse file.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <winioctl.h>
#endif

namespace fs = std::filesystem;

namespace {

int failures = 0;

std::uint64_t le(const std::vector<unsigned char>& b, std::size_t off, int n) {
    std::uint64_t v = 0;
    for (int i = n - 1; i >= 0; --i) v = (v << 8) | b[off + static_cast<std::size_t>(i)];
    return v;
}

// Sparse on NTFS only when asked for; ext4 and friends make holes by themselves.
bool make_sparse(const fs::path& p) {
#ifdef _WIN32
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD br = 0;
    const BOOL ok = DeviceIoControl(h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &br, nullptr);
    CloseHandle(h);
    return ok != 0;
#else
    (void)p;
    return true;
#endif
}

// Set the record count to `rows` and extend the file to match.
bool grow(const fs::path& dbf, std::uint64_t rows) {
    std::vector<unsigned char> h(96);
    {
        std::ifstream in(dbf, std::ios::binary);
        if (!in.read(reinterpret_cast<char*>(h.data()), static_cast<std::streamsize>(h.size()))) return false;
    }
    const std::uint64_t data_start = le(h, 8, 2);
    const std::uint64_t rec_size = le(h, 48, 8);
    if (data_start < 96 || rec_size < 2 || rec_size > 4096) return false;
    std::error_code ec;
    fs::resize_file(dbf, data_start + rows * rec_size, ec);
    if (ec) return false;
    std::fstream f(dbf, std::ios::binary | std::ios::in | std::ios::out);
    const unsigned char narrow[4] = {0xFF, 0xFF, 0xFF, 0x7F};   // the classic count saturates
    unsigned char wide[8];
    for (int i = 0; i < 8; ++i) wide[i] = static_cast<unsigned char>(rows >> (8 * i));
    f.seekp(4);
    f.write(reinterpret_cast<const char*>(narrow), 4);
    f.seekp(32);
    f.write(reinterpret_cast<const char*>(wide), 8);
    return static_cast<bool>(f);
}

std::string run_cli(const fs::path& exe, const fs::path& data, const std::string& name,
                    const std::string& script) {
    const fs::path dts = data / "scripts" / (name + ".dts");
    const fs::path out = data / (name + ".out");
    { std::ofstream(dts, std::ios::binary) << script; }
    std::string cmd = "\"" + exe.string() + "\" --script \"" + dts.string() + "\" > \"" + out.string() + "\" 2>&1";
#ifdef _WIN32
    cmd = "\"" + cmd + "\"";   // cmd.exe strips one outer pair
#endif
    const int rc = std::system(cmd.c_str());
    std::ifstream in(out, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::erase(text, '\r');
    if (rc != 0) {
        std::cout << "FAIL " << name << ": the CLI ended with " << rc << "\n" << text << "\n";
        ++failures;
    }
    return text;
}

struct Step {
    std::string name;
    std::string commands;
    std::vector<std::string> want;     // each must appear in the step's output
    std::vector<std::string> refuse;   // none may appear
};

void run_steps(const fs::path& exe, const fs::path& data, const std::string& name,
               const std::string& setup, const std::vector<Step>& steps) {
    std::string script = setup;
    for (std::size_t i = 0; i < steps.size(); ++i)
        script += "? \"#STEP" + std::to_string(i) + "#\"\n" + steps[i].commands;
    script += "? \"#STEP" + std::to_string(steps.size()) + "#\"\nUSE\nQUIT\n";
    const std::string text = run_cli(exe, data, name, script);
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const auto b = text.find("#STEP" + std::to_string(i) + "#");
        const auto e = text.find("#STEP" + std::to_string(i + 1) + "#");
        const std::string part = b == std::string::npos ? std::string() : text.substr(b, e - b);
        bool ok = b != std::string::npos && e != std::string::npos;
        for (const auto& w : steps[i].want) ok = ok && part.find(w) != std::string::npos;
        for (const auto& r : steps[i].refuse) ok = ok && part.find(r) == std::string::npos;
        std::cout << (ok ? "pass " : "FAIL ") << name << ": " << steps[i].name << "\n";
        if (!ok) {
            ++failures;
            std::cout << "  output: " << part << "\n";
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: test_cli_rows_past_int32 <dottalkpp exe> <scratch dir> [--full]\n";
        return 2;
    }
    const fs::path src = fs::absolute(argv[1]);
    const fs::path work = fs::absolute(argv[2]);
    const bool full = argc > 3 && std::string(argv[3]) == "--full";

    // The exe finds its data root as the nearest "data" folder up from itself,
    // so a copy beside work/data never sees the developer's store.
    std::error_code ec;
    fs::remove_all(work, ec);
    for (const char* d : {"dbf", "indexes", "lmdb", "workspaces", "schemas", "projects", "scripts",
                          "tests", "help", "logs", "sys", "tmp"})
        fs::create_directories(work / "data" / d);
    fs::create_directories(work / "bin");
    for (const auto& e : fs::directory_iterator(src.parent_path())) {
        const std::string ext = e.path().extension().string();
        if (e.is_regular_file() && (ext == ".dll" || ext == ".dylib" ||
                                    e.path().filename().string().find(".so") != std::string::npos))
            fs::copy_file(e.path(), work / "bin" / e.path().filename(), ec);
    }
    const fs::path exe = work / "bin" / src.filename();
    fs::copy_file(src, exe);
    const fs::path data = work / "data";
    fs::current_path(data);

    const std::string common = "SET ECHO OFF\nSTOP_ON_ERROR OFF\nSET DELETED ON\n";
    run_cli(exe, data, "build",
            common +
                "CREATE X64 BIGT (ID N(11,0), TAG C(8))\nUSE BIGT\nAPPEND 3\n"
                "GO 1\nREPLACE ID WITH 1\nREPLACE TAG WITH 'FIRST'\n"
                "GO 2\nREPLACE ID WITH 2\nREPLACE TAG WITH 'SECOND'\n"
                "GO 3\nREPLACE ID WITH 3\nREPLACE TAG WITH 'THIRD'\n"
                "CDX CREATE\nCDX ADDTAG TAG\nCDX ADDTAG ID\nBUILDLMDB YES\nUSE\nQUIT\n");

    // Control: on the small table the same questions must already be answered.
    run_steps(exe, data, "small", common + "USE BIGT\nSET ORDER TO 0\n",
              {{"SEEK without an index", "SEEK TAG SECOND\n? RECNO()\n", {". 2\n"}, {}},
               {"LOCATE", "LOCATE FOR TAG = 'SECOND'\n? RECNO()\n", {". 2\n"}, {}},
               {"SQLSEL by index", "SQLSEL SELECT ID, TAG FROM BIGT WHERE ID = 2\n", {"SECOND"}, {}}});

    fs::path dbf;
    for (const auto& e : fs::directory_iterator(data / "dbf")) {
        std::string ext = e.path().extension().string();
        if (ext == ".dbf" || ext == ".DBF") dbf = e.path();
    }
    if (dbf.empty()) {
        std::cout << "FAIL: the CLI made no table in " << (data / "dbf").string() << "\n";
        return 1;
    }
    const std::uint64_t base = (std::uint64_t{1} << 31) + 50;   // 2147483698 rows
    if (!make_sparse(dbf) || !grow(dbf, base)) {
        std::cout << "SKIP: this file system does not make a sparse file\n";
        fs::remove(dbf, ec);
        return 77;
    }
    const std::string p1 = std::to_string(base + 1);   // PAST1
    const std::string p2 = std::to_string(base + 2);   // PAST2
    const std::string p3 = std::to_string(base + 3);   // a third, blank
    const std::string near_end = std::to_string(base - 4);

    std::vector<Step> steps = {
        {"USE names the row count", "USE\nUSE BIGT\n", {"count " + std::to_string(base)}, {"count -1"}},
        {"APPEND into an indexed table", "APPEND BLANK\nREPLACE ID WITH 77\nREPLACE TAG WITH 'PAST1'\n? RECNO()\n",
         {p1}, {"fail", " -1"}},
        {"APPEND n into an indexed table", "APPEND 2\n? RECCOUNT()\nGO " + p2 + "\nREPLACE ID WITH 78\nREPLACE TAG WITH 'PAST2'\n",
         {p3}, {"fail", "stopped", " -1"}},
        {"SEEK by index, low row", "SET ORDER TO TAG TAG\nSEEK SECOND\n? RECNO()\n", {". 2\n"}, {" -1"}},
        {"SEEK by index, row past the limit", "SEEK PAST1\n? RECNO()\n", {p1}, {" -1"}},
        {"SEEK by index, absent", "SEEK NOSUCH\n? FOUND()\n", {".F."}, {}},
        {"FIND text in the active order", "FIND TAG PAST2\n? RECNO()\n", {p2}, {" -1"}},
        {"LOCATE in the active order", "LOCATE FOR TAG = 'PAST2'\n? RECNO()\n", {p2}, {" -1"}},
        {"SEEK without an index, low row", "SET ORDER TO 0\nSEEK TAG SECOND\n? RECNO()\n", {". 2\n"}, {" -1"}},
        {"LOCATE in record order, low row", "LOCATE FOR TAG = 'SECOND'\n? RECNO()\n", {". 2\n"}, {" -1"}},
        {"CONTINUE across the limit", "GO 2147483640\nCONTINUE FOR TAG = 'PAST1'\n? RECNO()\n", {p1}, {" -1"}},
        {"SKIP names the row", "GO " + p1 + "\nSKIP 1\n? RECNO()\n", {p2}, {" -1"}},
        {"COUNT with deleted rows shown", "SET DELETED OFF\nCOUNT\nSET DELETED ON\n", {p3}, {"18446744073709551615"}},
        {"SQLSEL by index, low row", "SQLSEL SELECT ID, TAG FROM BIGT WHERE ID = 2\n", {"SECOND"}, {}},
        {"SQLSEL by index, row past the limit", "SQLSEL SELECT ID, TAG FROM BIGT WHERE ID = 77\n", {"PAST1"}, {}},
        {"REPLACE NEXT n past the limit",
         "GO " + near_end + "\nREPLACE NEXT 2 ID WITH 909090\nGO " + std::to_string(base - 3) + "\n? ID\n", {". 909090"}, {" -1"}},
        {"DELETE REST past the limit", "GO " + p2 + "\nDELETE REST\nSET DELETED OFF\nGO " + p2 +
         "\n? DELETED()\nGO " + p1 + "\n? DELETED()\n", {"2 deleted", ".T.", ".F."}, {}},
        {"RECALL REST past the limit", "GO " + p2 + "\nRECALL REST\nGO " + p2 + "\n? DELETED()\nSET DELETED ON\n",
         {".F."}, {".T."}},
    };
    // LIST, COPY, SORT and REINDEX. A copy of every row would write 43 GB, so
    // COPY AS X64 is not run here; the refusals must leave nothing behind.
    const fs::path inx = data / "indexes" / "BYTAG.inx";
    const std::string inx_bytes("2INX\x01\0\x08\0\x03\0TAG\0\0\0\0\0\0\0\0\xFF\xFF\xFF\xFF", 25);
    { std::ofstream(inx, std::ios::binary) << inx_bytes; }
    const std::vector<Step> more = {
        {"LIST from a row past the limit", "SET ORDER TO 0\nGO " + p1 + "\nLIST NEXT 2\n",
         {p1 + " 77", "PAST1", p2 + " 78", "PAST2", "2 record(s) listed"}, {"(empty)", " -1"}},
        {"LIST REST FOR across the limit", "GO 2147483640\nLIST REST FOR ID = 77\n",
         {p1 + " 77", "\n1 record(s) listed"}, {"(empty)", " -1"}},
        {"LIST from the top", "GO 1\nLIST NEXT 3\n", {"FIRST", "SECOND", "THIRD"}, {"(empty)"}},
        {"LIST in the active order", "SET ORDER TO TAG TAG\nLIST FOR ID > 0 .AND. ID < 100\nSET ORDER TO 0\n",
         {p1 + " 77", p2 + " 78", "SECOND"}, {"(empty)", " -1"}},
        {"LIST shows a buffered edit past the limit",
         "GO " + p1 + "\nTABLE ON\nREPLACE TAG WITH 'BUFFED'\nLIST NEXT 1\nROLLBACK\nTABLE OFF\n",
         {p1 + " 77", "BUFFED"}, {"(empty)", " -1"}},
        {"SORT the first rows", "SORT TO SRT ON TAG DESC WHILE ID > 0\n", {"selected 3, wrote 3"}, {" -1"}},
        {"COPY AS VFP refuses", "COPY TO CV AS VFP\n", {"refused", "2147483647"}, {"Copied"}},
        {"COPY AS FOX26 refuses", "COPY TO CF AS FOX26\n", {"refused", "2147483647"}, {"Copied"}},
        {"REINDEX INX refuses", "REINDEX INX BYTAG\n", {"refused", "2147483647"}, {"wrote", "Wrote"}},
        {"REINDEX CNX refuses", "CNX CREATE\nCNX ADDTAG TAG\nREINDEX CNX\n", {"refused", "2147483647"}, {"done  OK"}},
    };
    steps.insert(steps.end(), more.begin(), more.end());
    if (full) {
        // LIMIT without ORDER BY still counts every match for its closing line.
        steps.push_back({"SQLSEL LIMIT, every row", "SQLSEL SELECT ID, TAG FROM BIGT LIMIT 2\n",
                         {"FIRST", "SECOND", std::to_string(base + 1) + " more row(s)"}, {}});
        steps.push_back({"SQLSEL COUNT(*), every row", "SQLSEL SELECT COUNT(*) FROM BIGT\n", {p3}, {}});
        steps.push_back({"COUNT FOR, every row", "COUNT FOR ID = 77\n", {". 1\n"}, {}});
        steps.push_back({"SEEK without an index, to the end", "SEEK TAG PAST1\n? RECNO()\n", {p1}, {" -1"}});
    }
    run_steps(exe, data, "big", common + "USE BIGT\n", steps);

    std::ifstream inx_in(inx, std::ios::binary);
    const std::string inx_now((std::istreambuf_iterator<char>(inx_in)), std::istreambuf_iterator<char>());
    const auto after = [](bool ok, const char* what) {
        std::cout << (ok ? "pass " : "FAIL ") << "after: " << what << "\n";
        if (!ok) ++failures;
    };
    after(inx_now == inx_bytes, "the refused REINDEX left the INX as it was");
    after(!fs::exists(data / "dbf" / "CV.dbf") && !fs::exists(data / "dbf" / "CF.dbf"),
          "the refused copies left no table");

    fs::current_path(work.parent_path(), ec);
    if (failures == 0) fs::remove(dbf, ec);   // 43 GB by name, whatever it holds on disk
    std::cout << (failures ? "FAILED: " + std::to_string(failures) + " step(s)" : std::string("PASS")) << "\n";
    return failures ? 1 : 0;
}
