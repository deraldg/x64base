// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/expr/fn_string.cpp
// FoxPro-style string builtins for DotTalk++
//
// Notes:
// - Functions operate on string-based argument/return model (current engine).
// - EMPTY() implements practical FoxPro semantics over string inputs.
// - TRANSFORM(x) returns x; TRANSFORM(x, picture) formats through
//   cli::picture (AIF-201 U2): a stated VFP-style subset, the rest refused.

#include "xbase/table_protect.hpp"
#include "cli/expr/fn_string.hpp"
#include "cli/picture.hpp"
#include "cli/path_resolver.hpp"
#include "cli/text_match.hpp"
#include "common/path_state.hpp"

#include "xbase/x64_blob_limits.hpp"   // DQ-0084 B2b: FILETOBLOB honours SET BLOBMAX
#include "security/sha256.hpp"         // DQ-0084 B2c: SHA256() in the CLI and the ODBC driver
#ifndef SQLSEL_CORE_ONLY
#endif

#include <algorithm>
#include <cctype>
#include <fstream>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace dottalk::expr {

// --------------------------------------------------
// Core helpers
// --------------------------------------------------

static std::string dt_upper(const std::vector<std::string>& args) {
    if (args.empty()) return {};
    std::string s = args[0];
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

static std::string dt_lower(const std::vector<std::string>& args) {
    if (args.empty()) return {};
    std::string s = args[0];
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

static std::string dt_alltrim(const std::vector<std::string>& args) {
    if (args.empty()) return {};
    const std::string& s = args[0];
    auto start = s.find_first_not_of(" \t");
    if (start == std::string::npos) return {};
    auto end = s.find_last_not_of(" \t");
    return s.substr(start, end - start + 1);
}

static std::string dt_ltrim(const std::vector<std::string>& args) {
    if (args.empty()) return {};
    const std::string& s = args[0];
    auto start = s.find_first_not_of(" \t");
    return (start == std::string::npos) ? std::string{} : s.substr(start);
}

static std::string dt_rtrim(const std::vector<std::string>& args) {
    if (args.empty()) return {};
    const std::string& s = args[0];
    auto end = s.find_last_not_of(" \t");
    return (end == std::string::npos) ? std::string{} : s.substr(0, end + 1);
}

static std::string dt_left(const std::vector<std::string>& args) {
    if (args.size() < 2) return {};
    const std::string& s = args[0];
    int n = std::stoi(args[1]);
    if (n <= 0) return {};
    return s.substr(0, std::min<std::size_t>(n, s.size()));
}

static std::string dt_right(const std::vector<std::string>& args) {
    if (args.size() < 2) return {};
    const std::string& s = args[0];
    int n = std::stoi(args[1]);
    if (n <= 0) return {};
    return (n >= static_cast<int>(s.size())) ? s : s.substr(s.size() - n);
}

static std::string dt_substr(const std::vector<std::string>& args) {
    if (args.size() < 2) return {};
    const std::string& s = args[0];
    int start = std::stoi(args[1]);
    if (start <= 0) start = 1;
    std::size_t pos = static_cast<std::size_t>(start - 1);
    if (pos >= s.size()) return {};
    std::size_t len = s.size() - pos;
    if (args.size() >= 3) len = std::stoi(args[2]);
    return s.substr(pos, len);
}

static std::string dt_len(const std::vector<std::string>& args) {
    return args.empty() ? "0" : std::to_string(args[0].size());
}

// DQ-0084 B2b (ruling B-h/B-l): the SQL names for a value's length in bytes.
// A BLOB field's value is its bytes, so these (and LEN) count BLOB bytes.
static std::string dt_octet_length(const std::vector<std::string>& args) {
    return dt_len(args);
}

static std::string dt_concat(const std::vector<std::string>& args) {
    std::string out;
    std::size_t total = 0;
    for (const auto& arg : args) total += arg.size();
    out.reserve(total);
    for (const auto& arg : args) out += arg;
    return out;
}

// --------------------------------------------------
// EMPTY() -- corrected implementation
// --------------------------------------------------

static std::string dt_empty(const std::vector<std::string>& args) {
    if (args.empty()) return ".T.";

    std::string s = args[0];

    // Strip quotes if present
    if (s.size() >= 2) {
        if ((s.front() == '"' && s.back() == '"') ||
            (s.front() == '\'' && s.back() == '\'')) {
            s = s.substr(1, s.size() - 2);
        }
    }

    // Blank / whitespace
    if (s.find_first_not_of(" \t\r\n") == std::string::npos)
        return ".T.";

    // Logical false
    if (s == ".F." || s == "F" || s == "false" || s == "FALSE")
        return ".T.";

    // Numeric zero
    try {
        double v = std::stod(s);
        if (v == 0.0) return ".T.";
    } catch (...) {}

    return ".F.";
}

// --------------------------------------------------
// FILE() -- filesystem existence probe (FoxPro-compatible name)
// --------------------------------------------------
// Added 2026-08-12 for the WORKSPACE WRITEBACK refusal arms (WB_T5/WB_T6):
// "the aborted target does not exist afterward" needs a by-value read of the
// filesystem, and the catalog had no such probe. Deliberately broader than
// VFP (which is files-only): returns .T. for ANY filesystem entry, directory
// included, because an absence proof wants the widest possible detector --
// "nothing means nothing" fails on a leftover empty directory too.
// Relative paths resolve through paths::resolve_in_slot, the same rule every
// other path token in the engine uses: absolute stays absolute, a token with
// separators is DATA-root-relative, a bare name sits in the DBF slot.
//
// Corrected 2026-08-12, same day it was added. The first cut resolved against
// the process CWD and this comment claimed that "matched" WORKSPACE WRITEBACK
// and ERASE. It did -- all three were wrong together, and being wrong in
// unison is not a specification. SET PATH resolved the same spelling against
// DATA, so a marker of the form FILE("DBF/wbabort/STUDENTS.dbf") probed a
// different directory than the writeback it was auditing. It agreed only
// because datarun.ps1 runs with cwd = DATA. An absence proof that reads the
// wrong directory always reports absence.
//
// Registered here AND in function_catalog.cpp in the same commit, per the
// kDateFns rule (execution table and documentation table must not drift).

#ifndef SQLSEL_CORE_ONLY
static std::string dt_file(const std::vector<std::string>& args) {
    if (args.empty()) return ".F.";

    std::string s = args[0];

    // Strip quotes if present (same convention as dt_empty)
    if (s.size() >= 2) {
        if ((s.front() == '"' && s.back() == '"') ||
            (s.front() == '\'' && s.back() == '\'')) {
            s = s.substr(1, s.size() - 2);
        }
    }

    // Trim surrounding whitespace; a blank path is not a path
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return ".F.";
    const auto e = s.find_last_not_of(" \t\r\n");
    s = s.substr(b, e - b + 1);

    // Cross-OS: scripts spell paths either way; POSIX does not treat '\' as
    // a separator (house pattern, see shell.cpp / cmd_setorder.cpp).
    std::replace(s.begin(), s.end(), '\\', '/');

    std::error_code ec;
    const std::filesystem::path probe = dottalk::paths::resolve_in_slot(
        dottalk::paths::get_slot(dottalk::paths::Slot::DBF), s);
    const bool present = std::filesystem::exists(probe, ec) && !ec;
    return present ? ".T." : ".F.";
}

// DQ-0084 B2b: the path rule FILE() uses (quotes stripped, '\' as '/', a bare
// name in the DBF slot, a relative path under DATA), for the two file functions.
static std::filesystem::path function_file_path(std::string s, const char* fn) {
    if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') ||
                          (s.front() == '\'' && s.back() == '\'')))
        s = s.substr(1, s.size() - 2);
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) throw std::runtime_error(std::string(fn) + ": a file path is required");
    s = s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
    std::replace(s.begin(), s.end(), '\\', '/');
    return dottalk::paths::resolve_in_slot(dottalk::paths::get_slot(dottalk::paths::Slot::DBF), s);
}

// FILETOBLOB(<path>) -- a file's bytes, exactly, as a BLOB value (VFP's
// FILETOSTR idea, under a name that says what comes back). Refuses a missing
// file and one over SET BLOBMAX by name; reads nothing then.
static std::string dt_filetoblob(const std::vector<std::string>& args) {
    if (args.empty()) throw std::runtime_error("FILETOBLOB: a file path is required");
    const auto path = function_file_path(args[0], "FILETOBLOB");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec))
        throw std::runtime_error("FILETOBLOB: file not found: " + args[0]);
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) throw std::runtime_error("FILETOBLOB: cannot size " + args[0]);
    if (size > xbase::x64_blob_max_bytes())
        throw std::runtime_error("FILETOBLOB: " + args[0] + " is " + std::to_string(size) +
                                 " bytes, over the BLOB limit of " +
                                 std::to_string(xbase::x64_blob_max_bytes()) + " bytes (SET BLOBMAX)");
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("FILETOBLOB: cannot open " + args[0]);
    std::string out(static_cast<std::size_t>(size), '\0');
    if (size && !in.read(out.data(), static_cast<std::streamsize>(size)))
        throw std::runtime_error("FILETOBLOB: cannot read " + args[0]);
    return out;
}

// BLOBTOFILE(<value>, <path> [, <overwrite>]) -- writes the value's bytes to a
// file, exactly, and returns the byte count. An existing file is refused
// unless the third argument is true (.T.); the bytes go to a side file that is
// renamed into place, so a failed write leaves no half file.
static std::string dt_blobtofile(const std::vector<std::string>& args) {
    if (args.size() < 2) throw std::runtime_error("BLOBTOFILE: a value and a file path are required");
    const auto path = function_file_path(args[1], "BLOBTOFILE");
    bool overwrite = false;
    if (args.size() >= 3) {
        std::string f = args[2];
        for (char& c : f) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        overwrite = f == ".T." || f == "T" || f == "TRUE" || f == "1";
    }
    std::error_code ec;
    if (std::filesystem::exists(path, ec) && !overwrite)
        throw std::runtime_error("BLOBTOFILE: " + args[1] + " exists; pass .T. as the third argument to overwrite it");
    if (std::string why; !xbase::protect::may_overwrite(path, why)) throw std::runtime_error("BLOBTOFILE: " + why);
    const auto side = std::filesystem::path(path.string() + ".blobtofile.part");
    {
        std::ofstream out(side, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("BLOBTOFILE: cannot write " + args[1]);
        out.write(args[0].data(), static_cast<std::streamsize>(args[0].size()));
        if (!out) { out.close(); std::filesystem::remove(side, ec);
                    throw std::runtime_error("BLOBTOFILE: cannot write " + args[1]); }
    }
    std::filesystem::rename(side, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        std::filesystem::rename(side, path, ec);
        if (ec) { std::filesystem::remove(side, ec);
                  throw std::runtime_error("BLOBTOFILE: cannot replace " + args[1]); }
    }
    return std::to_string(args[0].size());
}

#endif

// SHA256(<value>) -- the SHA-256 of a value's bytes, 64 lowercase hex digits
// (ruling B-h: compare or deduplicate BLOBs by hash). DQ-0084 B2c: the
// dependency-free FIPS 180-4 implementation in security/sha256.hpp, so the
// SQL core the ODBC driver links has it too; pinned to libsodium (which COPY
// MEMO and APPEND MEMO print) by dottalkpp_sha256_crosscheck_test.
static std::string dt_sha256(const std::vector<std::string>& args) {
    return dottalk::security::sha256_hex_core(args.empty() ? std::string_view() : std::string_view(args[0]));
}


// --------------------------------------------------
// SOUNDEX() -- classic 4-character phonetic code
// --------------------------------------------------

static std::string dt_soundex(const std::vector<std::string>& args) {
    if (args.empty()) return {};
    // Canonical Soundex lives in cli/text_match.hpp (shared with HELP did-you-mean).
    // Preserves classic examples (ASHCRAFT -> A261, TYMCZAK -> T522, PFISTER -> P236).
    return dottalk::text::soundex(args[0]);
}

// --------------------------------------------------
// Search functions
// --------------------------------------------------

// An EMPTY search string is found nowhere: AT("", x) and RAT("", x) are 0, as in
// Visual FoxPro, so `"" $ x` is .F. (2026-12-15 PT, with the $ operator, which
// is AT(a, b) > 0). std::string::find("") would answer 1.
static std::string dt_at(const std::vector<std::string>& args) {
    if (args.size() < 2 || args[0].empty()) return "0";
    auto pos = args[1].find(args[0]);
    return (pos == std::string::npos) ? "0" : std::to_string(pos + 1);
}

static std::string dt_rat(const std::vector<std::string>& args) {
    if (args.size() < 2 || args[0].empty()) return "0";
    auto pos = args[1].rfind(args[0]);
    return (pos == std::string::npos) ? "0" : std::to_string(pos + 1);
}

// --------------------------------------------------
// Replace / transform
// --------------------------------------------------

static std::string dt_strtran(const std::vector<std::string>& args) {
    if (args.size() < 3) return args.empty() ? "" : args[0];

    std::string out = args[0];
    const std::string& find = args[1];
    const std::string& repl = args[2];

    std::size_t pos = 0;
    while ((pos = out.find(find, pos)) != std::string::npos) {
        out.replace(pos, find.length(), repl);
        pos += repl.length();
    }
    return out;
}

static std::string dt_chrtran(const std::vector<std::string>& args) {
    if (args.size() < 3) return args.empty() ? "" : args[0];

    std::string out = args[0];
    const std::string& from = args[1];
    const std::string& to = args[2];

    for (char& c : out) {
        auto pos = from.find(c);
        if (pos != std::string::npos) {
            if (pos < to.size())
                c = to[pos];
            else
                c = '\0';
        }
    }

    out.erase(std::remove(out.begin(), out.end(), '\0'), out.end());
    return out;
}

// --------------------------------------------------
// Other utilities
// --------------------------------------------------

static std::string dt_chr(const std::vector<std::string>& args) {
    return args.empty() ? "" : std::string(1, static_cast<char>(std::stoi(args[0])));
}

static std::string dt_asc(const std::vector<std::string>& args) {
    return args.empty() ? "0" : std::to_string(static_cast<unsigned char>(args[0][0]));
}

static std::string dt_space(const std::vector<std::string>& args) {
    return args.empty() ? "" : std::string(std::stoi(args[0]), ' ');
}

static std::string dt_replicate(const std::vector<std::string>& args) {
    if (args.size() < 2) return "";
    std::string out;
    for (int i = 0; i < std::stoi(args[1]); ++i)
        out += args[0];
    return out;
}

static std::string dt_val(const std::vector<std::string>& args) {
    if (args.empty()) return "0";
    try { return std::to_string(std::stod(args[0])); }
    catch (...) { return "0"; }
}

static std::string dt_str(const std::vector<std::string>& args) {
    if (args.empty()) return "";

    double value = 0.0;
    try {
        value = std::stod(args[0]);
    } catch (...) {
        return "";
    }

    int width = 10;
    int decimals = 0;
    try {
        if (args.size() >= 2) width = std::stoi(args[1]);
        if (args.size() >= 3) decimals = std::stoi(args[2]);
    } catch (...) {
        return "";
    }

    if (width <= 0) return "";
    if (decimals < 0) decimals = 0;

    std::ostringstream oss;
    oss.imbue(std::locale::classic());   // AIF-031: no thousands grouping in STR() output
    oss << std::fixed << std::setprecision(decimals) << value;
    const std::string rendered = oss.str();

    if (static_cast<int>(rendered.size()) > width) {
        return std::string(static_cast<std::size_t>(width), '*');
    }

    return std::string(static_cast<std::size_t>(width - static_cast<int>(rendered.size())), ' ')
         + rendered;
}

// TRANSFORM(x) returns x unchanged (no picture, nothing to apply).
// TRANSFORM(x, picture) formats x through the engine's one picture formatter,
// cli::picture (AIF-201 phase U2, rulings U-c/U-d); a picture outside its
// stated subset is refused by name, not passed through.
static std::string dt_transform(const std::vector<std::string>& args) {
    if (args.empty()) return "";
    if (args.size() < 2) return args[0];
    try {
        return cli::picture::apply(args[0], args[1]);
    } catch (const std::invalid_argument& e) {
        throw std::runtime_error(std::string("TRANSFORM(): ") + e.what());
    }
}

// STUFF(cExpr, nStart, nLen, cRepl): replace nLen chars of cExpr at 1-based nStart
// with cRepl (nLen 0 inserts).
static std::string dt_stuff(const std::vector<std::string>& args) {
    if (args.size() < 4) return args.empty() ? "" : args[0];
    std::string s = args[0];
    int start = 0, len = 0;
    try { start = std::stoi(args[1]); len = std::stoi(args[2]); }
    catch (...) { return s; }
    const std::string& repl = args[3];
    if (start < 1) start = 1;
    std::size_t pos = static_cast<std::size_t>(start - 1);
    if (pos > s.size()) pos = s.size();
    if (len < 0) len = 0;
    std::size_t n = static_cast<std::size_t>(len);
    if (pos + n > s.size()) n = s.size() - pos;
    s.replace(pos, n, repl);
    return s;
}

// Pad helpers: cExpr to nLen with cFill (default space); truncate to nLen if longer.
static std::string dt_padl(const std::vector<std::string>& args) {
    if (args.size() < 2) return args.empty() ? "" : args[0];
    std::string s = args[0];
    int len = 0;
    try { len = std::stoi(args[1]); } catch (...) { return s; }
    char fill = (args.size() >= 3 && !args[2].empty()) ? args[2][0] : ' ';
    if (len < 0) len = 0;
    std::size_t L = static_cast<std::size_t>(len);
    if (s.size() >= L) return s.substr(0, L);
    return std::string(L - s.size(), fill) + s;
}

static std::string dt_padr(const std::vector<std::string>& args) {
    if (args.size() < 2) return args.empty() ? "" : args[0];
    std::string s = args[0];
    int len = 0;
    try { len = std::stoi(args[1]); } catch (...) { return s; }
    char fill = (args.size() >= 3 && !args[2].empty()) ? args[2][0] : ' ';
    if (len < 0) len = 0;
    std::size_t L = static_cast<std::size_t>(len);
    if (s.size() >= L) return s.substr(0, L);
    return s + std::string(L - s.size(), fill);
}

static std::string dt_padc(const std::vector<std::string>& args) {
    if (args.size() < 2) return args.empty() ? "" : args[0];
    std::string s = args[0];
    int len = 0;
    try { len = std::stoi(args[1]); } catch (...) { return s; }
    char fill = (args.size() >= 3 && !args[2].empty()) ? args[2][0] : ' ';
    if (len < 0) len = 0;
    std::size_t L = static_cast<std::size_t>(len);
    if (s.size() >= L) return s.substr(0, L);
    std::size_t total = L - s.size();
    std::size_t left = total / 2;
    return std::string(left, fill) + s + std::string(total - left, fill);
}

// PROPER(cExpr): title-case -- first letter of each word up, rest down.
static std::string dt_proper(const std::vector<std::string>& args) {
    if (args.empty()) return {};
    std::string s = args[0];
    bool at_start = true;
    for (char& c : s) {
        unsigned char u = static_cast<unsigned char>(c);
        if (std::isalpha(u)) {
            c = at_start ? static_cast<char>(std::toupper(u))
                         : static_cast<char>(std::tolower(u));
            at_start = false;
        } else {
            at_start = true;
        }
    }
    return s;
}

// --------------------------------------------------
// Registry
// --------------------------------------------------

static const BuiltinFnSpec kStringFns[] = {
    { "UPPER",1,1,&dt_upper },
    { "LOWER",1,1,&dt_lower },
    { "ALLTRIM",1,1,&dt_alltrim },
    { "LTRIM",1,1,&dt_ltrim },
    { "RTRIM",1,1,&dt_rtrim },
    { "TRIM",1,1,&dt_rtrim },
    { "LEFT",2,2,&dt_left },
    { "RIGHT",2,2,&dt_right },
    { "SUBSTR",2,3,&dt_substr },
    { "LEN",1,1,&dt_len },
    { "LENGTH",1,1,&dt_octet_length },        // DQ-0084 B2b
    { "OCTET_LENGTH",1,1,&dt_octet_length },  // DQ-0084 B2b
    { "CONCAT",1,32,&dt_concat },
    { "STRCAT",1,32,&dt_concat },
    { "EMPTY",1,1,&dt_empty },
#ifndef SQLSEL_CORE_ONLY
    { "FILE",1,1,&dt_file },
    { "FILETOBLOB",1,1,&dt_filetoblob },      // DQ-0084 B2b
    { "BLOBTOFILE",2,3,&dt_blobtofile },      // DQ-0084 B2b
#endif
    { "SHA256",1,1,&dt_sha256 },              // DQ-0084 B2b; in the SQL core since B2c
    { "SOUNDEX",1,1,&dt_soundex },
    { "AT",2,2,&dt_at },
    { "RAT",2,2,&dt_rat },
    { "STRTRAN",3,3,&dt_strtran },
    { "CHRTRAN",3,3,&dt_chrtran },
    { "STUFF",4,4,&dt_stuff },
    { "PADL",2,3,&dt_padl },
    { "PADR",2,3,&dt_padr },
    { "PADC",2,3,&dt_padc },
    { "PROPER",1,1,&dt_proper },
    { "CHR",1,1,&dt_chr },
    { "ASC",1,1,&dt_asc },
    { "SPACE",1,1,&dt_space },
    { "REPLICATE",2,2,&dt_replicate },
    { "VAL",1,1,&dt_val },
    { "STR",1,3,&dt_str },
    { "TRANSFORM",1,2,&dt_transform }
};

const BuiltinFnSpec* string_fn_specs() { return kStringFns; }
std::size_t string_fn_specs_count() { return sizeof(kStringFns)/sizeof(kStringFns[0]); }

} // namespace
