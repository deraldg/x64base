// @dottalk.file v1
// subsystem: dottalk
// layer: header
// owns: workspace posture files: writes DTSCHEMA 4 + KIND, reads DTSCHEMA 4 and DTSHEMA 1-3, CNX index engine pin
// project: project.x64base.runtime
// lane: AIF-120
// owner: member.derald
// status: supported

#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

// AIF-120. DTSHEMA writes the literal word "none" to mean "this AREA line has
// no index" or "no active tag". The sentinel is the format, not a typo:
// src/cli/cmd_workspace.cpp:1569-1575 substitutes it whenever the underlying
// value is empty --
//
//     << " | index="     << (idxOut.empty() ? "none" : idxOut)
//     << " | indextype=" << (indexType.empty() ? "NONE" : indexType)
//     << " | tag="       << (tag.empty() ? "none" : tag);
//
// -- so a reader that tests only for emptiness accepts "none" as data. That is
// what made a tool-written schema ask the CDX backend for a tag literally named
// NONE, which it correctly refused (src/xindex/cdx_backend.cpp:592).
//
// Note the case is NOT uniform: `indextype` is written uppercase NONE while
// `index` and `tag` are written lowercase none. Compare case-insensitively or
// you will fix half of it.
//
// This predicate lives in a shared header rather than beside either reader
// because the format has two independent parsers -- the CLI in
// src/cli/cmd_workspace.cpp and the GUI in src/gui/core/session.cpp
// (load_dtschema2_areas). The CLI already honors the sentinel in six places,
// two of them purpose-built helpers (setActiveTagSafe, infer_index_type_from_path).
// Retire those onto this predicate rather than adding a seventh copy.

namespace dottalk::dtschema {

// True when a DTSHEMA field carries no value: empty, whitespace-only, or the
// writer's "none" sentinel in any casing.
//
// There is deliberately NO std::filesystem::path overload. path converts
// implicitly to its native string_type, which is std::string on POSIX and
// std::wstring on Windows, so a path overload would either be ambiguous with
// this one or silently change behaviour between platforms. Callers holding a
// path pass value.string() and the asymmetry stays visible at the call site.
inline bool is_absent(std::string_view value) noexcept {
    auto is_space = [](char c) noexcept {
        return std::isspace(static_cast<unsigned char>(c)) != 0;
    };

    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && is_space(value[begin])) {
        ++begin;
    }
    while (end > begin && is_space(value[end - 1])) {
        --end;
    }

    const std::string_view trimmed = value.substr(begin, end - begin);
    if (trimmed.empty()) {
        return true;
    }

    constexpr std::string_view kNone = "none";
    if (trimmed.size() != kNone.size()) {
        return false;
    }
    for (std::size_t i = 0; i < kNone.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(trimmed[i])) != kNone[i]) {
            return false;
        }
    }
    return true;
}


// ---- The posture header: DTSCHEMA 4, and the old DTSHEMA spelling ----------
//
// Line one of every posture names its format and version. Versions 1-3 were
// written as "DTSHEMA n" -- a misspelling of DTSCHEMA ("DotTalk schema") that
// shipped in every posture and catalog row from 2026-07 to 2026-12. Owner
// ruled 2026-12-13 (DTSCHEMA4_PLAN_V1, rulings S-a..S-g):
//
//   S-a  one version, DTSCHEMA 4, whose line two names the kind:
//            DTSCHEMA 4
//            KIND DEFINITION      (what v2 was: portable, the one to commit)
//            KIND SESSION         (what v3 was: roots + cursor, this machine)
//        so the kind stops hiding inside the version number.
//   S-b  readers accept DTSHEMA 1/2/3 (every file already on disk keeps
//        opening), DTSCHEMA 1/2/3 (harmless, covers hand-written files) and
//        DTSCHEMA 4. "DTSHEMA 4" never existed and is refused, as is any
//        version above 4: a newer file is never half-read by an older engine.
//   S-d  v4 readers ignore AREA fields they do not know, so an optional field
//        with a safe default lands inside v4 without another bump.
//
// One parser for the header, shared by the CLI, the GUI and the SQLSEL
// container sniff, because the format already has three independent readers.

constexpr int kCurrentVersion = 4;
constexpr std::string_view kHeaderToken = "DTSCHEMA";        // the right spelling
constexpr std::string_view kLegacyHeaderToken = "DTSHEMA";   // versions 1-3 only

enum class Kind { None, Definition, Session, Unknown };

namespace detail {
inline std::string_view trim(std::string_view v) noexcept {
    auto sp = [](char c) noexcept { return std::isspace(static_cast<unsigned char>(c)) != 0; };
    std::size_t b = 0, e = v.size();
    while (b < e && sp(v[b])) ++b;
    while (e > b && sp(v[e - 1])) --e;
    return v.substr(b, e - b);
}
inline bool iequal(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::toupper(static_cast<unsigned char>(a[i])) !=
            std::toupper(static_cast<unsigned char>(b[i]))) return false;
    return true;
}
// Splits "<WORD> <rest>" on the first run of blanks; rest is trimmed.
inline bool split_word(std::string_view line, std::string_view& word, std::string_view& rest) noexcept {
    line = trim(line);
    std::size_t i = 0;
    while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i]))) ++i;
    if (i == 0 || i == line.size()) return false;
    word = line.substr(0, i);
    rest = trim(line.substr(i));
    return !rest.empty();
}
} // namespace detail

// The version a header line declares, or 0 when the line is not a posture
// header this reader supports. Case-insensitive, surrounding blanks ignored.
inline int header_version(std::string_view line) noexcept {
    std::string_view word, rest;
    if (!detail::split_word(line, word, rest)) return 0;
    if (rest.size() != 1 || rest[0] < '1' || rest[0] > '9') return 0;
    const int v = rest[0] - '0';
    if (detail::iequal(word, kHeaderToken)) return v <= kCurrentVersion ? v : 0;
    if (detail::iequal(word, kLegacyHeaderToken)) return v <= 3 ? v : 0;
    return 0;
}

// True when the header uses the old DTSHEMA spelling (a version 1-3 file).
inline bool header_is_legacy_spelling(std::string_view line) noexcept {
    std::string_view word, rest;
    return detail::split_word(line, word, rest) &&
           detail::iequal(word, kLegacyHeaderToken) && header_version(line) != 0;
}

// Kind::None when the line is not a KIND line; Unknown for "KIND <other>".
inline Kind parse_kind_line(std::string_view line) noexcept {
    std::string_view word, rest;
    if (!detail::split_word(line, word, rest) || !detail::iequal(word, "KIND")) return Kind::None;
    if (detail::iequal(rest, "DEFINITION")) return Kind::Definition;
    if (detail::iequal(rest, "SESSION")) return Kind::Session;
    return Kind::Unknown;
}

// The header's version and, for v4, its kind, read from the start of a
// posture's text. Versions 1-3 carry their kind in the number (2 = DEFINITION,
// 3 = SESSION, 1 = the pre-v2 definition). A v4 text whose second non-blank
// line is not a known KIND line is NOT a supported posture: version 0.
struct Header { int version = 0; Kind kind = Kind::None; bool legacy_spelling = false; };

inline Header read_header(std::string_view text) noexcept {
    Header h;
    auto next_line = [&text]() -> std::string_view {
        while (!text.empty()) {
            const auto nl = text.find('\n');
            std::string_view l = text.substr(0, nl);
            text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
            if (!detail::trim(l).empty()) return l;
        }
        return {};
    };
    const auto first = next_line();
    h.version = header_version(first);
    if (!h.version) return h;
    h.legacy_spelling = header_is_legacy_spelling(first);
    if (h.version < 4) {
        h.kind = h.version == 3 ? Kind::Session : Kind::Definition;
        return h;
    }
    h.kind = parse_kind_line(next_line());
    if (h.kind != Kind::Definition && h.kind != Kind::Session) h = Header{};
    return h;
}

// Where a writer may insert lines right under the header: just past line one,
// and past line two as well when it is a KIND line. A v4 reader requires KIND
// as line two, so WSID / DBFROOT / IDXROOT lines go AFTER it, never between.
// Returns text.size() when there is no line break.
inline std::size_t header_block_end(std::string_view text) noexcept {
    const auto nl = text.find('\n');
    if (nl == std::string_view::npos) return text.size();
    const auto next = text.find('\n', nl + 1);
    const auto line2 = text.substr(nl + 1, next == std::string_view::npos
                                               ? std::string_view::npos : next - nl - 1);
    if (parse_kind_line(line2) != Kind::None)
        return next == std::string_view::npos ? text.size() : next + 1;
    return nl + 1;
}

// A session posture: what v3 was, now also DTSCHEMA 4 / KIND SESSION.
inline bool is_session_posture(std::string_view text) noexcept {
    const auto h = read_header(text);
    return h.version != 0 && h.kind == Kind::Session;
}

} // namespace dottalk::dtschema
