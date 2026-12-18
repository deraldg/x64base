// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the per-BLOB-field length + SHA-256 check line for byte transfers
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental
//
// DQ-0084 B3 (2026-12-18 PT; ruling B-m, OI-094): every byte transfer checks
// length and SHA-256 on both sides. Import and export print, per BLOB field,
// one line:
//   <CMD>: BLOB <field>: <n> value(s), <bytes> byte(s), <k> NULL, sha256 <hex>
// The digest is SHA-256 (security/sha256.hpp) over the field's non-NULL
// values in row order, each preceded by its length as 8 bytes big-endian, so
// the value boundaries count and the same rows give the same line on both
// sides of a round trip.
#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "security/sha256.hpp"

namespace cli_blob {

class BlobTally {
public:
    void add(std::size_t key, const std::string& bytes) {
        Entry& e = entries_[key];
        unsigned char len[8];
        const std::uint64_t n = bytes.size();
        for (int i = 0; i < 8; ++i) len[i] = static_cast<unsigned char>(n >> (56 - 8 * i));
        e.sha.update(len, 8);
        e.sha.update(bytes.data(), bytes.size());
        ++e.values;
        e.bytes += n;
    }
    void add_null(std::size_t key) { ++entries_[key].nulls; }
    bool empty() const { return entries_.empty(); }

    // name_of(key) gives the field name for the line.
    template <class NameOf, class Out>
    void print(const char* cmd, NameOf name_of, Out& out) {
        for (auto& kv : entries_) {
            Entry& e = kv.second;
            const auto d = e.sha.digest();
            static constexpr char hx[] = "0123456789abcdef";
            std::string hex;
            for (unsigned char b : d) { hex += hx[b >> 4]; hex += hx[b & 15]; }
            out << cmd << ": BLOB " << name_of(kv.first) << ": " << e.values << " value(s), "
                << e.bytes << " byte(s), " << e.nulls << " NULL, sha256 " << hex << "\n";
        }
    }

private:
    struct Entry {
        dottalk::security::Sha256 sha;
        std::uint64_t values = 0, bytes = 0, nulls = 0;
    };
    std::map<std::size_t, Entry> entries_;
};

} // namespace cli_blob
