// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// AIF-186 (ruling M-b) endian/bptree-xidx. The map-backed B+tree backend saves
// an XIDX file on close: "XIDX", a u32 count, then per entry a u32 key length,
// the key bytes and a u32 recno, all little-endian. Checked as byte literals,
// so a host-order write fails on a big-endian machine.
#include "xindex/bptree_backend.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace fs = std::filesystem;

int main()
{
    const fs::path p = fs::temp_directory_path() / "dottalkpp_bptree_xidx_bytes.xidx";
    std::error_code ec;
    fs::remove(p, ec);

    {
        xindex::BPlusTreeBackend b;
        b.open(p.string());
        b.upsert(xindex::Key{0x41, 0x42}, 0x0102);
        b.close();
    }

    std::ifstream in(p, std::ios::binary);
    const std::vector<unsigned char> got((std::istreambuf_iterator<char>(in)),
                                         std::istreambuf_iterator<char>());
    in.close();
    const unsigned char expect[18] = {
        'X', 'I', 'D', 'X',
        1, 0, 0, 0,            // count
        2, 0, 0, 0,            // key length
        0x41, 0x42,            // key
        0x02, 0x01, 0, 0,      // recno 0x0102
    };
    int fail = 0;
    if (got.size() != sizeof(expect) || std::memcmp(got.data(), expect, sizeof(expect)) != 0) {
        std::printf("FAIL: XIDX bytes\n  got     :");
        for (unsigned char c : got) std::printf(" %02X", c);
        std::printf("\n  expected:");
        for (unsigned char c : expect) std::printf(" %02X", c);
        std::printf("\n");
        fail = 1;
    }

    {
        xindex::BPlusTreeBackend b;
        b.open(p.string());
        auto c = b.seek(xindex::Key{0x41, 0x42});
        xindex::Key k;
        xindex::RecNo r = 0;
        if (!c || !c->next(k, r) || r != 0x0102) { std::printf("FAIL: XIDX reload\n"); fail = 1; }
    }
    fs::remove(p, ec);
    if (!fail) std::printf("XIDX bytes: PASS\n");
    return fail;
}
