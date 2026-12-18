// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: RFC 4648 base64 (standard alphabet, padded) for BLOB bytes in text formats
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental
//
// DQ-0084 B3 (2026-12-18 PT; ruling B-m). A BLOB travels through a text
// format (CSV, PIPE, TAB, JSON, NDJSON) and through the IMPORTSQL row writer
// as base64, never as raw bytes. RFC 4648 section 4, standard alphabet,
// '=' padding. The decoder is strict: no white space, no other alphabet, a
// length that is a multiple of 4, padding only at the end and zero pad bits
// (so one text has one byte value), and it names the first bad offset.
// Header-only, no dependency (the SQL core has no libsodium).
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace cli_base64 {

inline std::string encode(std::string_view bytes) {
    static constexpr char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
        const unsigned v = (static_cast<unsigned char>(bytes[i]) << 16) |
                           (static_cast<unsigned char>(bytes[i + 1]) << 8) |
                           static_cast<unsigned char>(bytes[i + 2]);
        out += a[(v >> 18) & 63]; out += a[(v >> 12) & 63]; out += a[(v >> 6) & 63]; out += a[v & 63];
    }
    const std::size_t rest = bytes.size() - i;
    if (rest == 1) {
        const unsigned v = static_cast<unsigned char>(bytes[i]) << 16;
        out += a[(v >> 18) & 63]; out += a[(v >> 12) & 63]; out += "==";
    } else if (rest == 2) {
        const unsigned v = (static_cast<unsigned char>(bytes[i]) << 16) |
                           (static_cast<unsigned char>(bytes[i + 1]) << 8);
        out += a[(v >> 18) & 63]; out += a[(v >> 12) & 63]; out += a[(v >> 6) & 63]; out += '=';
    }
    return out;
}

namespace detail {
inline int value_of(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
} // namespace detail

// Strict decode. On failure returns false and says why (offset is 0-based).
inline bool decode(std::string_view text, std::string& out, std::string& why) {
    out.clear();
    why.clear();
    if (text.size() % 4 != 0) {
        why = "not base64: the length " + std::to_string(text.size()) +
              " is not a multiple of 4";
        return false;
    }
    out.reserve(text.size() / 4 * 3);
    for (std::size_t i = 0; i < text.size(); i += 4) {
        const bool last = i + 4 == text.size();
        int v[4];
        int pad = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = text[i + k];
            if (c == '=' && last && k >= 2) { v[k] = 0; ++pad; continue; }
            if (pad > 0 || (v[k] = detail::value_of(c)) < 0) {
                why = "not base64: character '" + std::string(1, c) + "' at offset " +
                      std::to_string(i + k);
                return false;
            }
        }
        if (pad == 1 && text[i + 3] != '=') { why = "not base64: bad padding"; return false; }
        const unsigned n = (static_cast<unsigned>(v[0]) << 18) | (static_cast<unsigned>(v[1]) << 12) |
                           (static_cast<unsigned>(v[2]) << 6) | static_cast<unsigned>(v[3]);
        if ((pad == 2 && (n & 0xFFFF)) || (pad == 1 && (n & 0xFF))) {
            why = "not base64: the pad bits at offset " + std::to_string(i) + " are not zero";
            return false;
        }
        out += static_cast<char>((n >> 16) & 0xFF);
        if (pad < 2) out += static_cast<char>((n >> 8) & 0xFF);
        if (pad < 1) out += static_cast<char>(n & 0xFF);
    }
    return true;
}

} // namespace cli_base64
