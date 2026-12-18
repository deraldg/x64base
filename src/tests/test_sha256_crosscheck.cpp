// @dottalk.file v1
// subsystem: security
// layer: test
// owns: SHA-256 cross-check (security/sha256.hpp vs libsodium and FIPS vectors)
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental
//
// DQ-0084 B2c (2026-12-18 PT). SHA256() in the CLI and the ODBC driver uses the
// dependency-free implementation in include/security/sha256.hpp. This test pins
// it to the FIPS 180-2 example vectors and to libsodium's crypto_hash_sha256,
// byte for byte, over every length 0..1100 (all padding boundaries), random
// inputs up to 1 MiB, and chunked updates.
#include "security/sha256.hpp"

#include <sodium.h>

#include <algorithm>
#include <cstdio>
#include <random>
#include <string>

namespace {
int g_fail = 0;

std::string sodium_hex(const std::string& s) {
    unsigned char d[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(d, reinterpret_cast<const unsigned char*>(s.data()), s.size());
    char hex[crypto_hash_sha256_BYTES * 2 + 1];
    sodium_bin2hex(hex, sizeof hex, d, sizeof d);
    return hex;
}

void expect(const std::string& what, const std::string& got, const std::string& want) {
    if (got != want) {
        ++g_fail;
        std::printf("FAIL %s\n  got  %s\n  want %s\n", what.c_str(), got.c_str(), want.c_str());
    }
}
} // namespace

int main() {
    if (sodium_init() < 0) { std::printf("FAIL sodium_init\n"); return 1; }
    using dottalk::security::sha256_hex_core;

    // FIPS 180-2 Appendix B examples, plus the empty message.
    expect("empty", sha256_hex_core(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    expect("abc", sha256_hex_core("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    expect("448-bit", sha256_hex_core("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    expect("million a", sha256_hex_core(std::string(1000000, 'a')),
           "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    std::mt19937_64 rng(20261218);
    int cases = 0;
    for (std::size_t n = 0; n <= 1100; ++n) {
        std::string s(n, '\0');
        for (auto& c : s) c = static_cast<char>(rng() & 0xff);
        expect("len " + std::to_string(n), sha256_hex_core(s), sodium_hex(s));
        ++cases;
    }
    for (int i = 0; i < 64; ++i) {
        const std::size_t n = static_cast<std::size_t>(rng() % (1u << 20));
        std::string s(n, '\0');
        for (auto& c : s) c = static_cast<char>(rng() & 0xff);
        expect("random len " + std::to_string(n), sha256_hex_core(s), sodium_hex(s));
        // Same bytes fed in uneven chunks.
        dottalk::security::Sha256 h;
        std::size_t at = 0;
        while (at < s.size()) {
            const std::size_t take = std::min<std::size_t>(s.size() - at, 1 + rng() % 200);
            h.update(s.data() + at, take);
            at += take;
        }
        const auto d = h.digest();
        static constexpr char hx[] = "0123456789abcdef";
        std::string hex;
        for (unsigned char b : d) { hex += hx[b >> 4]; hex += hx[b & 15]; }
        expect("chunked len " + std::to_string(n), hex, sodium_hex(s));
        cases += 2;
    }
    if (g_fail) { std::printf("sha256 crosscheck: %d FAIL\n", g_fail); return 1; }
    std::printf("sha256 crosscheck: PASS (4 FIPS vectors, %d libsodium comparisons)\n", cases);
    return 0;
}
