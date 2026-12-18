// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: DQ-0084 B5 memo-to-BLOB retype (FIELDMGR MODIFY ... TYPE W): conversion, bytes kept, refusals
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: candidate
// entry: ctest -R dottalkpp_x64_blob_convert_test
// invoked_by: ctest
//
// DQ-0084 B5 (2026-12-18 PT, ruling B-d). An x64 memo field M(8) that carries
// the old VFP binary bit (descriptor byte 18, 0x04) holds Binary DTX objects;
// no writer makes one today, so the fixture is built the way the ODBC tests
// build theirs: create M(8), store Binary objects, set the bit by hand.
// fields::retypeMemoToBlob, with the CLI's own row check
// (cli_blob::verify_rows_as_blob), must:
//   A  turn it into W(8): type byte 'W', 0x04 cleared, NULL bit 0x02 kept,
//      DBF64_FLAG_HAS_BLOB set; the table reopens and its rows and .dtx are
//      byte-identical; every value reads back as the same bytes, NULL stays
//      NULL, empty stays empty; the check line equals one computed from the
//      source bytes.
//   R  refuse with the file unchanged: a text memo, an object that is Text
//      (not bytes) in a binary-flagged field, an already-W field, a numeric
//      field, an unknown field, a non-x64 table.
// Notes: ASCII only.
#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/byte_order.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/fields.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "cli/blob_retype.hpp"
#include "memo/memostore.hpp"
#include "memo/memo_text_strict.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace dc = xbase::dbf_create;

static int g_fail = 0;
static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

static std::vector<unsigned char> slurp(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)),
                                      std::istreambuf_iterator<char>());
}

static std::size_t desc_at(int field1)
{
    return xbase::LARGE_HEADER_SIZE + 32u * static_cast<std::size_t>(field1 - 1);
}

static const std::size_t kFlagsAt =
    sizeof(xbase::VfpHeader) + offsetof(xbase::LargeHeaderExtension, table_flags);

static void patch_byte(const fs::path& p, std::size_t at, unsigned char v)
{
    std::fstream f(p, std::ios::binary | std::ios::in | std::ios::out);
    f.seekp(static_cast<std::streamoff>(at));
    f.put(static_cast<char>(v));
}

// Rows: 1 = 300 bytes (all values), 2 = NULL, 3 = empty, 4 = 76,800 bytes.
// NOTE is a plain text memo on every row; TXTB is binary-flagged but row 1
// holds a TEXT object (the "cannot be read as bytes" case).
struct Fixture { fs::path dbf, dtx; std::string b1, b4; };

static Fixture make_fixture(const fs::path& dir, const std::string& stem)
{
    Fixture fx;
    fx.dbf = dir / (stem + ".dbf");
    fx.dtx = dir / (stem + ".dtx");
    for (int i = 0; i < 300; ++i) fx.b1.push_back(static_cast<char>(i & 0xFF));
    for (int i = 0; i < 76800; ++i) fx.b4.push_back(static_cast<char>((i * 7) & 0xFF));
    std::vector<dc::FieldSpec> fs_ = {{"ID", 'N', 4, 0}, {"PIC", 'M', 8, 0},
                                      {"NOTE", 'M', 8, 0}, {"TXTB", 'M', 8, 0}};
    fs_[1].nullable = true;
    std::string err;
    if (!dc::create_dbf(fx.dbf.string(), fs_, dc::Flavor::X64, err)) {
        check(false, "fixture create: " + err);
        return fx;
    }
    std::uint64_t id1 = 0, id4 = 0, tid = 0, nid = 0;
    {
        dottalk::memo::MemoStore store;
        store.open(fx.dtx.string(), dottalk::memo::OpenMode::CreateIfMissing);
        store.update_binary_id(0, fx.b1, id1, &err);
        store.update_binary_id(0, fx.b4, id4, &err);
        tid = store.put_text_id("plain text, not bytes");
        nid = store.put_text_id("a note");
        store.close();
    }
    {
        xbase::DbArea a;
        a.open(fx.dbf.string());
        const std::string ids[4] = {std::to_string(id1), "", "", std::to_string(id4)};
        for (int r = 0; r < 4; ++r) {
            a.appendBlank();
            a.set(1, std::to_string(r + 1));
            a.set(2, ids[r]);
            a.set(3, std::to_string(nid));
            a.set(4, r == 0 ? std::to_string(tid) : std::string());
            a.writeCurrent();
            if (r == 1) { std::string e; a.replaceFieldNull(2, true, &e); }
        }
        a.close();
    }
    const auto b = slurp(fx.dbf);
    patch_byte(fx.dbf, desc_at(2) + 18, static_cast<unsigned char>(b[desc_at(2) + 18] | 0x04));
    patch_byte(fx.dbf, desc_at(4) + 18, static_cast<unsigned char>(b[desc_at(4) + 18] | 0x04));
    return fx;
}

static fields::Result retype(const Fixture& fx, const std::string& name, std::string* line = nullptr)
{
    xbase::DbArea a;
    a.open(fx.dbf.string());
    dottalk::memo::MemoStore store;
    store.open_read_only(fx.dtx.string());
    cli_blob::BlobTally tally;
    const fields::Result r = fields::retypeMemoToBlob(
        a, name, [&](xbase::DbArea& area, int field1, std::string& why) {
            return cli_blob::verify_rows_as_blob(area, field1, &store, tally, why);
        });
    if (line) {
        std::ostringstream os;
        tally.print("T", [&](std::size_t) { return name; }, os);
        *line = os.str();
    }
    store.close();
    a.close();
    return r;
}

int main()
{
    const fs::path dir = fs::temp_directory_path() / "dottalkpp_x64_blob_convert_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);

    const Fixture fx = make_fixture(dir, "conv");
    {
        xbase::DbArea a;
        a.open(fx.dbf.string());
        check(a.fieldExtras().size() == 4 && a.fieldExtras()[1].binary && a.fieldExtras()[1].nullable &&
              !a.fieldExtras()[2].binary && a.fieldExtras()[3].binary,
              "fixture: PIC binary + nullable, NOTE text, TXTB binary");
        a.close();
    }

    // ---- R. refusals leave every byte as it was --------------------------
    const auto dbf0 = slurp(fx.dbf);
    const auto dtx0 = slurp(fx.dtx);
    auto refused = [&](const std::string& name, const std::string& expect, const std::string& what) {
        const fields::Result r = retype(fx, name);
        const bool ok = r.status != fields::Status::Ok && r.message.find(expect) != std::string::npos &&
                        r.message.find("nothing was changed") != std::string::npos &&
                        slurp(fx.dbf) == dbf0 && slurp(fx.dtx) == dtx0;
        check(ok, "R " + what + "  [" + r.message + "]");
    };
    refused("NOTE", "text memo", "a text memo is refused (B-d)");
    refused("TXTB", "record 1", "a Text object in a binary-flagged field is refused, record named");
    refused("ID", "only an x64 memo field M(8)", "a numeric field is refused");
    refused("NOPE", "field not found", "an unknown field is refused");
    {
        const fs::path vp = dir / "vfp.dbf";
        std::string err;
        dc::create_dbf(vp.string(), {{"ID", 'N', 4, 0}, {"NOTES", 'M', 4, 0}}, dc::Flavor::VFP, err);
        xbase::DbArea a;
        a.open(vp.string());
        const fields::Result r = fields::retypeMemoToBlob(a, "NOTES",
            [](xbase::DbArea&, int, std::string&) { return true; });
        a.close();
        check(r.status != fields::Status::Ok && r.message.find("only in an x64 table") != std::string::npos,
              "R a non-x64 table is refused  [" + r.message + "]");
    }

    // ---- A. the conversion ------------------------------------------------
    std::string line;
    const fields::Result r = retype(fx, "PIC", &line);
    check(r.status == fields::Status::Ok && r.changed, "A PIC converts  [" + r.message + "]");
    {
        cli_blob::BlobTally want;
        want.add(2, fx.b1);
        want.add_null(2);
        want.add(2, std::string());
        want.add(2, fx.b4);
        std::ostringstream os;
        want.print("T", [](std::size_t) { return std::string("PIC"); }, os);
        check(line == os.str() && line.find("3 value(s), 77100 byte(s), 1 NULL") != std::string::npos,
              "A the check line matches the source bytes  [" + line.substr(0, line.size() ? line.size() - 1 : 0) + "]");
    }
    const auto dbf1 = slurp(fx.dbf);
    {
        const std::size_t hs = desc_at(5);
        bool rows_same = dbf1.size() == dbf0.size();
        for (std::size_t i = hs; rows_same && i < dbf0.size(); ++i) rows_same = dbf0[i] == dbf1[i];
        bool other_header = true;
        for (std::size_t i = 0; i < hs; ++i) {
            if (i == desc_at(2) + 11 || i == desc_at(2) + 18 || (i >= kFlagsAt && i < kFlagsAt + 4)) continue;
            if (dbf0[i] != dbf1[i]) other_header = false;
        }
        check(rows_same, "A every byte after the descriptors (rows) is unchanged");
        check(other_header, "A no other header byte changed");
        check(slurp(fx.dtx) == dtx0, "A the .dtx is unchanged");
        check(dbf1[desc_at(2) + 11] == 'W' && dbf1[desc_at(2) + 16] == 8, "A PIC descriptor reads W(8)");
        check((dbf1[desc_at(2) + 18] & 0x04) == 0 && (dbf1[desc_at(2) + 18] & 0x02) != 0,
              "A binary bit cleared, NULL bit kept");
        check((xbase::le::load_u32(dbf1.data() + kFlagsAt) & xbase::DBF64_FLAG_HAS_BLOB) != 0,
              "A the BLOB table flag is set");
        check(dbf1[desc_at(4) + 11] == 'M' && (dbf1[desc_at(4) + 18] & 0x04) != 0,
              "A TXTB (not asked for) is untouched");
    }
    {
        xbase::DbArea a;
        a.open(fx.dbf.string());
        check(xbase::is_x64_blob_field(a, 2) && xbase::is_x64_memo_field(a, 3), "A reopens: PIC is a BLOB, NOTE still a memo");
        dottalk::memo::MemoStore store;
        store.open_read_only(fx.dtx.string());
        const std::string want[4] = {fx.b1, "", "", fx.b4};
        bool same = true;
        for (int rn = 1; rn <= 4; ++rn) {
            a.gotoRec64(static_cast<std::uint64_t>(rn));
            a.readCurrent();
            const bool isnull = a.fieldIsNullFromBuffer(2);
            if ((rn == 2) != isnull) same = false;
            if (isnull) continue;
            std::string got, why;
            std::uint64_t id = 0;
            for (char c : a.get(2)) if (c >= '0' && c <= '9') id = id * 10 + static_cast<std::uint64_t>(c - '0');
            if (dottalk::memo::read_blob_strict_by_id(&store, id, got, why) != dottalk::memo::StrictBlobAnswer::Bytes ||
                got != want[rn - 1]) same = false;
        }
        check(same, "A every row reads the same bytes; NULL stays NULL, empty stays empty");
        store.close();
        a.close();
    }
    {
        const fields::Result again = retype(fx, "PIC");
        check(again.status != fields::Status::Ok && again.message.find("already a BLOB") != std::string::npos &&
              slurp(fx.dbf) == dbf1, "R converting again is refused, nothing changed  [" + again.message + "]");
    }

    if (!std::getenv("DOTTALK_KEEP_TEST_DIR")) fs::remove_all(dir, ec);
    else std::printf("kept %s\n", dir.string().c_str());
    std::printf("%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
