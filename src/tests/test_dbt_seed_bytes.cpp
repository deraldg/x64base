// @dottalk.file v1
// subsystem: tests
// layer: smoke
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: experimental
//
// AIF-186 endian/dbt-seed. CREATE of a dBASE (MSDOS flavor) table with a memo
// field seeds a .dbt sidecar whose first four bytes are the next free block,
// little-endian on every host (ruling M-b). The expectation is written as
// literal bytes, never through a codec, so a host-order write fails on a
// big-endian machine (s390x under qemu) instead of agreeing with itself.

#include "xbase/dbf_create.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int main() {
    const fs::path dir = fs::temp_directory_path() / "dottalkpp_dbt_seed_bytes";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    const fs::path dbf = dir / "SEED.dbf";

    xbase::dbf_create::FieldSpec id;
    id.name = "ID";
    id.type = 'N';
    id.len = 4;
    id.dec = 0;
    xbase::dbf_create::FieldSpec note;
    note.name = "NOTE";
    note.type = 'M';
    note.len = 10;
    note.dec = 0;

    std::string err;
    if (!xbase::dbf_create::create_dbf(dbf.string(), {id, note},
                                       xbase::dbf_create::Flavor::MSDOS, err)) {
        std::printf("FAIL create: %s\n", err.c_str());
        return 1;
    }

    std::ifstream in(dir / "SEED.dbt", std::ios::binary);
    const std::vector<unsigned char> b((std::istreambuf_iterator<char>(in)),
                                       std::istreambuf_iterator<char>());
    int fails = 0;
    auto check = [&](bool ok, const char* what) {
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok) ++fails;
    };
    check(b.size() == 512, "DBT seed is one 512-byte block");
    check(b.size() >= 4 && b[0] == 0x01 && b[1] == 0x00 && b[2] == 0x00 && b[3] == 0x00,
          "next free block is 01 00 00 00 (little-endian 1)");
    bool rest_zero = b.size() == 512;
    for (std::size_t i = 4; rest_zero && i < b.size(); ++i) rest_zero = b[i] == 0;
    check(rest_zero, "rest of the header block is zero");

    fs::remove_all(dir, ec);
    return fails == 0 ? 0 : 1;
}
