// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/expr/function_catalog.cpp
#include "cli/expr/function_catalog.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace dottalk::expr {
namespace {

std::string upcopy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

// -----------------------------------------------------------------------------
// STRING / SEARCH / CONSTRUCTION / CONVERSION / LOGICAL
// -----------------------------------------------------------------------------

const std::vector<FunctionDoc>& all_docs_storage()
{
    static const std::vector<FunctionDoc> docs = {
FunctionDoc{
    "UPPER",
    {},
    FunctionCategory::String,
    1, 1,
    "Convert text to uppercase.",
    { "UPPER(<expr>)" },
    { "UPPER(LNAME)", "UPPER(\"smith\")" },
    {
        "Input is coerced through the expression engine string path."
    },
    {}
},

FunctionDoc{
    "LOWER",
    {},
    FunctionCategory::String,
    1, 1,
    "Convert text to lowercase.",
    { "LOWER(<expr>)" },
    { "LOWER(FNAME)", "LOWER(\"SMITH\")" },
    {
        "Input is coerced through the expression engine string path."
    },
    {}
},

FunctionDoc{
    "ALLTRIM",
    {},
    FunctionCategory::String,
    1, 1,
    "Trim leading and trailing spaces from a string value.",
    { "ALLTRIM(<expr>)" },
    { "ALLTRIM(NAME)", "ALLTRIM(\"  SMITH  \")" },
    {
        "Useful for normalization before comparison or display."
    },
    {}
},

FunctionDoc{
    "LTRIM",
    {},
    FunctionCategory::String,
    1, 1,
    "Trim leading spaces from a string value.",
    { "LTRIM(<expr>)" },
    { "LTRIM(NAME)", "LTRIM(\"  SMITH\")" },
    {},
    {}
},

FunctionDoc{
    "PROPER",
    {},
    FunctionCategory::String,
    1, 1,
    "Convert text to proper case: capitalize the first letter of each word and lowercase the rest.",
    { "PROPER(<expr>)" },
    { "PROPER(NAME)", "PROPER(\"john smith\")" },
    {
        "FoxPro-compatible string helper; input is coerced through the expression engine string path."
    },
    {}
},

FunctionDoc{
    "PADL",
    {},
    FunctionCategory::String,
    2, 3,
    "Pad a string on the left to a given length, optionally with a specified pad character.",
    { "PADL(<expr>, <length>)", "PADL(<expr>, <length>, <pad>)" },
    { "PADL(NAME, 10)", "PADL(\"7\", 4, \"0\")" },
    {
        "FoxPro-compatible string helper; the default pad character is a space."
    },
    {}
},

FunctionDoc{
    "PADR",
    {},
    FunctionCategory::String,
    2, 3,
    "Pad a string on the right to a given length, optionally with a specified pad character.",
    { "PADR(<expr>, <length>)", "PADR(<expr>, <length>, <pad>)" },
    { "PADR(NAME, 10)", "PADR(\"7\", 4, \"0\")" },
    {
        "FoxPro-compatible string helper; the default pad character is a space."
    },
    {}
},

FunctionDoc{
    "PADC",
    {},
    FunctionCategory::String,
    2, 3,
    "Pad a string on both sides to center it within a given length, optionally with a specified pad character.",
    { "PADC(<expr>, <length>)", "PADC(<expr>, <length>, <pad>)" },
    { "PADC(NAME, 10)", "PADC(\"AB\", 6)" },
    {
        "FoxPro-compatible string helper; the default pad character is a space."
    },
    {}
},

FunctionDoc{
    "STUFF",
    {},
    FunctionCategory::String,
    4, 4,
    "Replace part of a string: remove <length> characters starting at <start> and insert the replacement text.",
    { "STUFF(<expr>, <start>, <length>, <replacement>)" },
    { "STUFF(\"abcDE\", 4, 0, \"xy\")", "STUFF(NAME, 1, 3, \"XXX\")" },
    {
        "FoxPro-compatible string helper; positions are 1-based and a <length> of 0 inserts without deleting."
    },
    {}
},

FunctionDoc{
    "RTRIM",
    { "TRIM" },
    FunctionCategory::String,
    1, 1,
    "Trim trailing spaces from a string value.",
    { "RTRIM(<expr>)", "TRIM(<expr>)" },
    { "RTRIM(NAME)", "TRIM(NAME)" },
    {
        "TRIM is treated as an alias of RTRIM."
    },
    {}
},

FunctionDoc{
    "LEFT",
    {},
    FunctionCategory::String,
    2, 2,
    "Return the leftmost characters of a string.",
    { "LEFT(<expr>, <n>)" },
    { "LEFT(LNAME, 3)", "LEFT(\"SMITH\", 2)" },
    {
        "If n <= 0, returns an empty string.",
        "If n exceeds the string length, returns the whole string."
    },
    {
        "Non-numeric length arguments currently rely on integer parsing in the implementation."
    }
},

FunctionDoc{
    "RIGHT",
    {},
    FunctionCategory::String,
    2, 2,
    "Return the rightmost characters of a string.",
    { "RIGHT(<expr>, <n>)" },
    { "RIGHT(LNAME, 3)", "RIGHT(\"SMITH\", 2)" },
    {
        "If n <= 0, returns an empty string.",
        "If n exceeds the string length, returns the whole string."
    },
    {
        "Non-numeric length arguments currently rely on integer parsing in the implementation."
    }
},

FunctionDoc{
    "SUBSTR",
    {},
    FunctionCategory::String,
    2, 3,
    "Return a substring starting at a 1-based position.",
    {
        "SUBSTR(<expr>, <start>)",
        "SUBSTR(<expr>, <start>, <length>)"
    },
    { "SUBSTR(LNAME, 1, 3)", "SUBSTR(NAME, 5)" },
    {
        "Start position is 1-based.",
        "Start values <= 0 are treated as 1."
    },
    {
        "Non-numeric start/length arguments currently rely on integer parsing in the implementation."
    }
},

FunctionDoc{
    "LEN",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the length of a string value.",
    { "LEN(<expr>)" },
    { "LEN(LNAME)", "LEN(\"SMITH\")" },
    {
        "Returns a numeric value represented through the expression engine's string result path."
    },
    {}
},

FunctionDoc{
    "SOUNDEX",
    {},
    FunctionCategory::Search,
    1, 1,
    "Return a four-character phonetic Soundex code for a character expression.",
    { "SOUNDEX(<expr>)" },
    {
        "SOUNDEX(\"WHITE\")",
        "SOUNDEX(\"WHYTE\")",
        "SOUNDEX(LNAME)"
    },
    {
        "Classic Soundex keeps the first alphabetic letter, encodes following consonant classes, removes duplicate adjacent codes, and pads to four characters.",
        "Useful for phonetic matching in LOCATE, SMARTLIST, and future computed index tags."
    },
    {
        "SOUNDEX is phonetic matching, not SET NEAR. SET NEAR controls ordered-key navigation; SOUNDEX computes a comparable value.",
        "Current implementation ignores non-alphabetic characters and uppercases internally. SETCASE does not change SOUNDEX output."
    }
},

FunctionDoc{
    "AT",
    {},
    FunctionCategory::Search,
    2, 3,
    "Return the 1-based position of a substring occurrence.",
    {
        "AT(<needle>, <haystack>)",
        "AT(<needle>, <haystack>, <occurrence>)"
    },
    { "AT(\"IT\", \"SMITH\")", "AT(\"A\", \"BANANA\", 2)" },
    {
        "Returns 0 if the substring is not found.",
        "Occurrence defaults to 1."
    },
    {
        "Search is case-sensitive."
    }
},

FunctionDoc{
    "ATC",
    {},
    FunctionCategory::Search,
    2, 3,
    "Return the 1-based position of a substring occurrence, case-insensitive.",
    {
        "ATC(<needle>, <haystack>)",
        "ATC(<needle>, <haystack>, <occurrence>)"
    },
    { "ATC(\"it\", \"SMITH\")", "ATC(\"a\", \"BANANA\", 2)" },
    {
        "Returns 0 if the substring is not found.",
        "Occurrence defaults to 1."
    },
    {}
},

FunctionDoc{
    "LIKE",
    {},
    FunctionCategory::Logical,
    2, 2,
    "Match a value against a wildcard pattern.",
    { "LIKE(<value>, <pattern>)" },
    { "LIKE(LNAME, \"SM*\")", "LIKE(NAME, \"A_%\")" },
    {
        "The implementation normalizes SQL wildcards: % becomes * and _ becomes ?.",
        "Matching is case-insensitive."
    },
    {
        "Returns .T. or .F. as logical strings."
    }
},

FunctionDoc{
    "STR",
    {},
    FunctionCategory::Conversion,
    1, 3,
    "Convert a numeric value to a formatted string.",
    {
        "STR(<value>)",
        "STR(<value>, <length>)",
        "STR(<value>, <length>, <decimals>)"
    },
    { "STR(123.45)", "STR(123.45, 8, 2)" },
    {
        "Defaults to length 10 and 0 decimals.",
        "If the formatted value does not fit, the function returns a field of asterisks."
    },
    {
        "Non-numeric input currently relies on numeric parsing in the implementation."
    }
},

FunctionDoc{
    "VAL",
    {},
    FunctionCategory::Conversion,
    1, 1,
    "Extract the leading numeric portion of a string.",
    { "VAL(<expr>)" },
    { "VAL(\"123.45\")", "VAL(\"  -10ABC\")" },
    {
        "Returns 0 when no numeric prefix is present.",
        "Result is returned through the expression engine's string path."
    },
    {}
},

FunctionDoc{
    "CONCAT",
    { "STRCAT" },
    FunctionCategory::Construction,
    1, 32,
    "Concatenate all arguments into a single string.",
    {
        "CONCAT(<expr1>, <expr2>, ...)",
        "STRCAT(<expr1>, <expr2>, ...)"
    },
    { "CONCAT(FNAME, \" \", LNAME)", "STRCAT(\"A\", \"B\", \"C\")" },
    {
        "Accepts between 1 and 32 arguments.",
        "STRCAT is treated as an alias of CONCAT."
    },
    {}
},

FunctionDoc{
    "ASC",
    {},
    FunctionCategory::String,
    1, 1,
    "Return the character code of the first character in a string.",
    { "ASC(<expr>)" },
    { "ASC(\"A\")", "ASC(code_value)" },
    {
        "Only the first character is considered."
    },
    {
        "Empty-string behavior should remain explicit and stable."
    }
},

FunctionDoc{
    "CHR",
    {},
    FunctionCategory::String,
    1, 1,
    "Return the single-character string for a numeric character code.",
    { "CHR(<code>)" },
    { "CHR(65)", "CHR(ascii_code)" },
    {
        "Useful as the inverse of ASC for basic character conversion."
    },
    {
        "Out-of-range behavior should remain explicit and stable."
    }
},

FunctionDoc{
    "CHRTRAN",
    {},
    FunctionCategory::String,
    3, 3,
    "Replace characters in a string by position-mapped translation.",
    { "CHRTRAN(<expr>, <search_chars>, <replace_chars>)" },
    { "CHRTRAN(\"ABC\", \"AC\", \"XZ\")", "CHRTRAN(code, old_chars, new_chars)" },
    {
        "Applies character-by-character substitution based on search and replacement sets."
    },
    {
        "Length mismatch behavior between search and replacement sets should remain documented."
    }
},

FunctionDoc{
    "EMPTY",
    {},
    FunctionCategory::Logical,
    1, 1,
    "Return whether a value is empty according to expression-engine rules.",
    { "EMPTY(<expr>)" },
    { "EMPTY(NAME)", "EMPTY(\"\")" },
    {
        "Useful for validation and filters."
    },
    {
        "Exact emptiness rules for strings, numerics, dates, and logicals should remain explicit."
    }
},

FunctionDoc{
    "LENGTH",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the length of a value in bytes (the SQL name; same as LEN).",
    { "LENGTH(<expr>)" },
    { "LENGTH(NAME)", "LENGTH(PIC)" },
    {
        "DQ-0084 B2b (ruling B-h): a BLOB field's value is its bytes, so LENGTH(<blob>) is its byte count; NULL gives NULL in SQLSEL.",
        "Registered in kStringFns (fn_string.cpp) and here in the same commit."
    },
    {}
},

FunctionDoc{
    "OCTET_LENGTH",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the length of a value in bytes (SQL OCTET_LENGTH; same as LEN).",
    { "OCTET_LENGTH(<expr>)" },
    { "OCTET_LENGTH(PIC)" },
    {
        "DQ-0084 B2b (ruling B-h): counts a BLOB's bytes; allowed on a BLOB in any SQLSEL clause.",
        "Registered in kStringFns (fn_string.cpp) and here in the same commit."
    },
    {}
},

FunctionDoc{
    "SHA256",
    {},
    FunctionCategory::Conversion,
    1, 1,
    "Return the SHA-256 of a value's bytes as 64 lowercase hex digits.",
    { "SHA256(<expr>)" },
    { "SHA256(PIC)", "SHA256(\"abc\")" },
    {
        "DQ-0084 B2b (ruling B-h): compare or deduplicate BLOBs by hash, since a BLOB is never compared directly.",
        "libsodium, as DDL SEED, COPY MEMO and APPEND MEMO use. CLI and CLI SQLSEL only: the SQL core the ODBC driver links has no libsodium.",
        "Registered in kStringFns (fn_string.cpp) and here in the same commit."
    },
    {}
},

FunctionDoc{
    "AGENT",
    {},
    FunctionCategory::Misc,
    1, 2,
    "Run a read-only agent object and return the path of what it wrote.",
    { "AGENT(<agent> [, <arguments>])" },
    { "m = AGENT(\"MERMAID\", \"STUDENTS\")", "? AGENT(\"MERMAID\", \"STUDENTS BY MAJOR PIE\")" },
    {
        "AIF-204 phase A4 (ruling A-f): the function form of AGENT <name> <arguments>, in-line class, for PRODUCE agents only. An agent that changes files (CLEANUP) is refused here; call it as a command with APPLY.",
        "Prints nothing: the agent's own lines are dropped while it runs. Returns the output path, or an empty string when it was refused or failed; AGENTMSG() then says why.",
        "Every call is one SYSAGENTRUN row with CLASS FUNCTION.",
        "Registered by the program at start (cli/agents.cpp, register_host_fn), so DEFFN and UNDEFFN treat it as a builtin."
    },
    {}
},

FunctionDoc{
    "ERROR_STATE",
    {},
    FunctionCategory::Misc,
    0, 1,
    "Read the current thread-local error state without mutating it.",
    { "ERROR_STATE()", "ERROR_STATE(<part>)" },
    { "? ERROR_STATE()", "IF ERROR_STATE() <> \"OK\"", "? ERROR_STATE(\"CODE\")", "? ERROR_STATE(\"MESSAGE\")" },
    {
        "AIF-219 M5 (D5, E4a): read-only probe over the existing canonical error state in xbase_error_context.hpp.",
        "With no argument (or \"SEVERITY\"), returns \"OK\", \"WARNING\", or \"ERROR\".",
        "Optional part (case-insensitive): \"OK\" (\".T.\" or \".F.\"), \"CODE\" / \"HRESULT\" (\"0x00000000\" or \"0xXXXXXXXX\"), \"FACILITY\" (empty when OK), \"NUMBER\" (decimal, \"0\" when OK), or \"MESSAGE\".",
        "An unrecognized part returns an empty string without changing the last error or generation counter.",
        "Only failures recorded through the canonical error path appear here; E4a does not widen which failures are recorded."
    },
    {}
},

FunctionDoc{
    "ERROR_GEN",
    {},
    FunctionCategory::Misc,
    0, 0,
    "Read the monotonic thread-local error generation counter.",
    { "ERROR_GEN()" },
    { "VAR g = ERROR_GEN()", "IF ERROR_GEN() > $g" },
    {
        "AIF-219 M5 (D5, E4a): read-only probe over xbase::error::error_generation().",
        "Increments by 1 each time a canonical error is recorded; ERROR_CLEAR resets ERROR_STATE() to OK without resetting ERROR_GEN().",
        "Capture ERROR_GEN() before an operation and compare after to detect whether a new recorded error occurred even if a prior error was sticky."
    },
    {}
},

FunctionDoc{
    "AGENTMSG",
    {},
    FunctionCategory::Misc,
    0, 0,
    "The verdict and sentence of the last AGENT() call in this session.",
    { "AGENTMSG()" },
    { "? AGENTMSG()" },
    {
        "AIF-204 phase A4. OK, DRYRUN, REFUSED or FAILED, a colon, then the agent's one plain sentence (empty for a quiet OK). Empty before the first AGENT() call."
    },
    {}
},

FunctionDoc{
    "FILETOBLOB",
    {},
    FunctionCategory::Construction,
    1, 1,
    "Return a file's bytes, exactly, as a BLOB value.",
    { "FILETOBLOB(<path>)" },
    { "REPLACE PIC WITH FILETOBLOB(\"tmp/logo.png\")" },
    {
        "DQ-0084 B2b (ruling B-j): the VFP FILETOSTR idea under a name that says what comes back. REPLACE <blob> WITH FILETOBLOB(...) stores the bytes as a new Binary object.",
        "Paths resolve as FILE() does: a bare name in the DBF slot, a path with a separator under DATA.",
        "Refuses a missing file and a file over SET BLOBMAX by name; reads nothing then.",
        "Registered in kStringFns (fn_string.cpp) and here in the same commit."
    },
    {}
},

FunctionDoc{
    "BLOBTOFILE",
    {},
    FunctionCategory::Construction,
    2, 3,
    "Write a value's bytes to a file, exactly, and return the byte count.",
    { "BLOBTOFILE(<value>, <path> [, <overwrite>])" },
    { "BLOBTOFILE(PIC, \"tmp/logo.png\", .T.)" },
    {
        "DQ-0084 B2b (ruling B-j): the VFP STRTOFILE idea for BLOBs. An existing file is refused unless <overwrite> is .T.",
        "The bytes go to a side file renamed into place, so a failed write leaves no half file.",
        "Registered in kStringFns (fn_string.cpp) and here in the same commit."
    },
    {}
},

FunctionDoc{
    "FILE",
    {},
    FunctionCategory::Logical,
    1, 1,
    "Return whether a file or directory exists at the given path.",
    { "FILE(<path>)" },
    { "FILE(\"DBF/wbabort/STUDENTS.dbf\")", "FILE(\"tmp/probe.txt\")" },
    {
        "Added 2026-08-12 with the WORKSPACE WRITEBACK refusal arms (WB_T5/WB_T6): an absence proof needs a by-value read of the filesystem.",
        "Deliberately broader than VFP's files-only FILE(): returns .T. for any filesystem entry, directories included -- 'nothing means nothing' fails on a leftover empty directory too.",
        "Relative paths resolve through paths::resolve_in_slot, the engine's standard rule: absolute stays absolute, a token containing separators is DATA-root-relative, a bare name sits in the DBF slot.",
        "Corrected 2026-08-12, the same day it was added. The first cut resolved against the process working directory and this note claimed that 'matched' WORKSPACE WRITEBACK and ERASE -- all three were wrong together, and agreeing is not the same as being right. SET PATH resolved the same spelling against DATA, so an absence proof probed a different directory than the writeback it audited.",
        "Registered in kStringFns (fn_string.cpp) and here in the same commit, per the kDateFns rule."
    },
    {
        "Not a raw filesystem probe: FILE() reads where the engine's path slots point, not where the process happens to stand. To probe an arbitrary location outside the DATA tree, pass an absolute path."
    }
},

FunctionDoc{
    "RAT",
    {},
    FunctionCategory::Search,
    2, 2,
    "Return the 1-based position of the last occurrence of a substring.",
    { "RAT(<needle>, <haystack>)" },
    { "RAT(\"A\", \"BANANA\")", "RAT(\"/\", path_value)" },
    {
        "Useful when searching from the end of a string."
    },
    {
        "Returns 0 when the substring is not found."
    }
},

FunctionDoc{
    "REPLICATE",
    {},
    FunctionCategory::Construction,
    2, 2,
    "Repeat a string value a specified number of times.",
    { "REPLICATE(<expr>, <count>)" },
    { "REPLICATE(\"-\", 10)", "REPLICATE(fill_char, width)" },
    {
        "Useful for padding and simple formatting."
    },
    {
        "Negative or invalid counts should remain explicitly handled."
    }
},

FunctionDoc{
    "SPACE",
    {},
    FunctionCategory::Construction,
    1, 1,
    "Return a string containing the requested number of spaces.",
    { "SPACE(<count>)" },
    { "SPACE(5)", "SPACE(pad_width)" },
    {
        "Useful for fixed-width formatting and output padding."
    },
    {
        "Negative counts should remain explicitly handled."
    }
},

FunctionDoc{
    "STRTRAN",
    {},
    FunctionCategory::String,
    3, 3,
    "Replace occurrences of a substring within a string.",
    { "STRTRAN(<expr>, <search>, <replace>)" },
    { "STRTRAN(\"ABCABC\", \"AB\", \"XY\")", "STRTRAN(text_value, old_part, new_part)" },
    {
        "Useful for substring replacement rather than character-by-character translation."
    },
    {}
},

FunctionDoc{
    "TRANSFORM",
    {},
    FunctionCategory::Conversion,
    1, 2,
    "Convert a value to display-oriented character form.",
    {
        "TRANSFORM(<expr>)",
        "TRANSFORM(<expr>, <picture>)"
    },
    { "TRANSFORM(total)", "TRANSFORM(total, \"999,999.99\")", "TRANSFORM(code, \"@R !!-999\")" },
    {
        "With no picture the value is returned unchanged.",
        "Function codes: @! uppercase, @Z blank a zero, @B left-justify, @J right-justify, @I centre, @R insert template literals, @$ currency sign, @D a date (YYYYMMDD or YYYY-MM-DD) as YYYY-MM-DD.",
        "Template: 9 # digit, * digit with leading * fill, . decimal point, , group separator; X any character, ! uppercase, A N L pass through; anything else is a literal.",
        "Numbers round half away from zero; a number too wide for the template shows as asterisks."
    },
    {
        "Partial picture support (AIF-201 U2): every other function code (@K @T @S @E @L @X @C @^) and the template characters $ and Y are refused by name.",
        "TRANSFORM formats for display; it does not validate a value against the template.",
        "The expression engine carries no type, so a value that reads as a number under a numeric-only template is formatted as a number."
    }
},

// -----------------------------------------------------------------------------
// DATE
// -----------------------------------------------------------------------------

FunctionDoc{
    "DATE",
    {},
    FunctionCategory::Date,
    0, 1,
    "Return the current system date, local by default or in a named zone.",
    { "DATE()", "DATE(\"UTC\")" },
    { "DATE()", "DATE() = TODAY()", "DATE(\"UTC\")", "DATE(\"LOCAL\")" },
    {
        "No argument returns local wall-clock date -- the xBase default, unchanged.",
        "Optional zone argument accepts UTC/GMT/Z/ZULU or LOCAL/L, case-insensitive.",
        "An unrecognised zone token returns EMPTY -- never a silent fallback to local.",
        "In COMMAND position the parenthesised form is not valid: use DATE UTC."
    },
    {
        "Results depend on system clock accuracy.",
        "DBF type D is 8 bytes YYYYMMDD and cannot store a zone; a UTC value "
        "loses its frame on write. See docs/maintenance/UTC_CLOCK_AND_ZONE_SELECTION_V1.md."
    }
},

// -----------------------------------------------------------------------------
// UTC aliases -- added 2026-07-26 with the zone argument (commit 72a847ec4).
//
// REGISTERED HERE BECAUSE kDateFns IS NOT ENOUGH. fn_date.cpp's kDateFns is the
// EXECUTION table; this file is the DOCUMENTATION table, and it is maintained by
// hand. A function added only to kDateFns runs correctly at the prompt and is
// invisible to every documentation surface downstream -- SYSFUNC, dotref, HELP,
// the manual -- because metacollect harvests all_function_docs() from here.
//
// That is exactly what happened: these four were added to kDateFns in 72a847ec4
// and omitted here, so the SYSFUNC seed built on 2026-07-26 was stale on arrival
// by precisely these four names. Same defect class as AIF-065 (a thing declared
// in one place and not honoured in another, with nothing comparing the two).
//
// If you add a function to kDateFns, ADD IT HERE IN THE SAME COMMIT.
// -----------------------------------------------------------------------------

FunctionDoc{
    "UDATE",
    {},
    FunctionCategory::Date,
    0, 0,
    "Return the current UTC date. Zero-argument alias for DATE(\"UTC\").",
    { "UDATE()" },
    { "UDATE()", "UDATE() = DATE(\"UTC\")" },
    {
        "Zero-argument by design so it works in command position as UDATE.",
        "Provided because DATE(\"UTC\") is expression syntax only."
    },
    {
        "Results depend on system clock accuracy.",
        "Crossing midnight UTC, UDATE() and DATE() report different days."
    }
},

FunctionDoc{
    "UTIME",
    {},
    FunctionCategory::Date,
    0, 0,
    "Return the current UTC time. Zero-argument alias for TIME(\"UTC\").",
    { "UTIME()" },
    { "UTIME()", "UTIME() = TIME(\"UTC\")" },
    {
        "Zero-argument by design so it works in command position as UTIME."
    },
    {
        "Results depend on system clock accuracy.",
        "SECONDS() has NO UTC variant: elapsed-since-midnight is a local-day concept."
    }
},

FunctionDoc{
    "UNOW",
    {},
    FunctionCategory::Date,
    0, 1,
    "Return the current UTC date and time. Zero-argument alias for NOW(\"UTC\").",
    { "UNOW()", "UNOW(<digits>)" },
    { "UNOW()", "UNOW() = NOW(\"UTC\")", "UNOW(3)" },
    {
        "Zero-argument by design so it works in command position as UNOW.",
        "UNOW(3) adds the milliseconds, as in 20240115120000.250; a zero fraction is left off. UNOW() stays at whole seconds.",
        "SQLSEL: CURRENT_TIMESTAMP(3) is UNOW(3).",
        "Preferred for any timestamp written into evidence another process compares."
    },
    {
        "Results depend on system clock accuracy."
    }
},

FunctionDoc{
    "UDATETIME",
    {},
    FunctionCategory::Date,
    0, 1,
    "Return the current UTC date and time. Alias of UNOW().",
    { "UDATETIME()", "UDATETIME(<digits>)" },
    { "UDATETIME()", "UDATETIME() = UNOW()" },
    {
        "Shares the UNOW implementation; provided for symmetry with DATETIME()."
    },
    {
        "Results depend on system clock accuracy."
    }
},

FunctionDoc{
    "TODAY",
    {},
    FunctionCategory::Date,
    0, 1,
    "Return the current system date, local by default or in a named zone.",
    { "TODAY()" },
    { "TODAY()", "TODAY() = DATE()" },
    {
        "Functionally equivalent to DATE() unless the engine later distinguishes them."
    },
    {
        "Results depend on system clock accuracy."
    }
},

FunctionDoc{
    "NOW",
    {},
    FunctionCategory::Date,
    0, 1,
    "Return the current date/time value, local by default or in a named zone.",
    { "NOW()" },
    { "NOW()" },
    {
        "Intended as the current timestamp-style function.",
        "Use when both date and time matter."
    },
    {
        "Exact formatting and representation should remain consistent across the expression engine."
    }
},

FunctionDoc{
    "DATETIME",
    {},
    FunctionCategory::Date,
    0, 1,
    "Return the current date/time value, local by default or in a named zone.",
    { "DATETIME()" },
    { "DATETIME()" },
    {
        "Current zero-argument timestamp-style function.",
        "May overlap conceptually with NOW(); keep both documented if both are supported."
    },
    {
        "If NOW() and DATETIME() differ later, document the distinction explicitly."
    }
},

FunctionDoc{
    "TIME",
    {},
    FunctionCategory::Date,
    0, 1,
    "Return the current system time, local by default or in a named zone.",
    { "TIME()" },
    { "TIME()" },
    {
        "Intended to return current clock time without date."
    },
    {
        "Representation format should be documented consistently."
    }
},

FunctionDoc{
    "SECONDS",
    {},
    FunctionCategory::Date,
    0, 0,
    "Return the current time expressed as seconds-of-day or equivalent engine-specific seconds value.",
    { "SECONDS()" },
    { "SECONDS()" },
    {
        "Useful for elapsed-time comparisons and lightweight timing logic."
    },
    {
        "Exact semantics should be documented clearly if they differ from classic seconds-of-day behavior."
    }
},

FunctionDoc{
    "CTOD",
    {},
    FunctionCategory::Date,
    1, 1,
    "Convert a character string to a date value.",
    { "CTOD(<expr>)" },
    { "CTOD(\"2025-01-01\")", "CTOD(order_date_text)" },
    {
        "Input must match one of the accepted date formats supported by the engine.",
        "Common bridge from text import into date logic."
    },
    {
        "Invalid or ambiguous date text should raise an error or return a clearly documented failure value.",
        "Accepted formats should remain explicit and stable."
    }
},

FunctionDoc{
    "DTOC",
    {},
    FunctionCategory::Date,
    1, 2,
    "Convert a date value to character form.",
    { "DTOC(<date>)", "DTOC(<date>, <style>)" },
    { "DTOC(DATE())", "DTOC(invoice_date)" },
    {
        "Used for display-oriented date formatting.",
        "Second argument, if supported, should remain clearly documented."
    },
    {
        "Output format should not drift unpredictably across environments."
    }
},

FunctionDoc{
    "DTOS",
    {},
    FunctionCategory::Date,
    1, 1,
    "Convert a date value to sortable character form.",
    { "DTOS(<date>)" },
    { "DTOS(DATE())", "DTOS(invoice_date)" },
    {
        "Intended for stable lexicographic sorting and comparison.",
        "Commonly used for key-building and normalized date strings."
    },
    {
        "Output format should stay invariant and machine-friendly."
    }
},

FunctionDoc{
    "DAY",
    {},
    FunctionCategory::Date,
    1, 1,
    "Return the day-of-month component of a date.",
    { "DAY(<date>)" },
    { "DAY(DATE())", "DAY(birth_date)" },
    {
        "Returns the calendar day number within the month."
    },
    {
        "Input must be a valid date value."
    }
},

FunctionDoc{
    "MONTH",
    {},
    FunctionCategory::Date,
    1, 1,
    "Return the month component of a date.",
    { "MONTH(<date>)" },
    { "MONTH(DATE())", "MONTH(invoice_date)" },
    {
        "Returns the month number."
    },
    {
        "Input must be a valid date value."
    }
},

FunctionDoc{
    "YEAR",
    {},
    FunctionCategory::Date,
    1, 1,
    "Return the year component of a date.",
    { "YEAR(<date>)" },
    { "YEAR(DATE())", "YEAR(hire_date)" },
    {
        "Returns the full year value."
    },
    {
        "Input must be a valid date value."
    }
},

FunctionDoc{
    "DOW",
    {},
    FunctionCategory::Date,
    1, 1,
    "Return the day-of-week number for a date.",
    { "DOW(<date>)" },
    { "DOW(DATE())", "DOW(order_date)" },
    {
        "Numeric day-of-week function.",
        "The numbering convention should be documented explicitly."
    },
    {
        "Day numbering must remain stable and clearly defined."
    }
},

FunctionDoc{
    "CDOW",
    {},
    FunctionCategory::Date,
    1, 1,
    "Return the day-of-week name for a date.",
    { "CDOW(<date>)" },
    { "CDOW(DATE())", "CDOW(order_date)" },
    {
        "Character day-of-week function.",
        "Useful for reports and formatted output."
    },
    {
        "Language/localization behavior should be documented if it ever becomes configurable."
    }
},

FunctionDoc{
    "CMONTH",
    {},
    FunctionCategory::Date,
    1, 1,
    "Return the month name for a date.",
    { "CMONTH(<date>)" },
    { "CMONTH(DATE())", "CMONTH(invoice_date)" },
    {
        "Character month-name function.",
        "Useful for display and reporting."
    },
    {
        "Language/localization behavior should be documented if it changes from fixed English output."
    }
},

FunctionDoc{
    "DATEADD",
    {},
    FunctionCategory::Date,
    2, 2,
    "Return a new date shifted by a specified interval.",
    { "DATEADD(<date>, <delta>)" },
    { "DATEADD(DATE(), 7)", "DATEADD(start_date, 30)" },
    {
        "Current reflected signature is two arguments.",
        "Use for forward/backward date offset logic."
    },
    {
        "The unit implied by <delta> must be explicit in implementation and docs.",
        "If only days are supported, say so clearly."
    }
},

FunctionDoc{
    "DATEDIFF",
    {},
    FunctionCategory::Date,
    2, 2,
    "Return the difference between two date values.",
    { "DATEDIFF(<date1>, <date2>)" },
    { "DATEDIFF(DATE(), DATE())", "DATEDIFF(start_date, end_date)" },
    {
        "Current reflected signature is two arguments.",
        "Commonly used for elapsed-day comparisons."
    },
    {
        "Result sign/order should be documented clearly.",
        "If units are fixed to days, say so explicitly."
    }
},

FunctionDoc{
    "GOMONTH",
    {},
    FunctionCategory::Date,
    2, 2,
    "Return a date shifted by a specified number of months.",
    { "GOMONTH(<date>, <months>)" },
    { "GOMONTH(DATE(), 1)", "GOMONTH(invoice_date, -3)" },
    {
        "Month-aware shifting function.",
        "Prefer this over day arithmetic when month boundaries matter."
    },
    {
        "End-of-month rollover behavior should be explicitly documented."
    }
},

// -----------------------------------------------------------------------------
// NUMERIC
// -----------------------------------------------------------------------------

FunctionDoc{
    "ABS",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the absolute value of a numeric expression.",
    { "ABS(<n>)" },
    { "ABS(-5)", "ABS(balance)" },
    {
        "Positive values remain unchanged."
    },
    {
        "Non-numeric input should be treated as an evaluation/type error unless explicitly coerced."
    }
},

FunctionDoc{
    "INT",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the integer portion of a numeric value.",
    { "INT(<n>)" },
    { "INT(12.9)", "INT(-3.2)" },
    {
        "Intended as integer truncation/floor-style numeric reduction depending on implementation contract.",
        "Verify negative-number behavior if exact FoxPro compatibility matters."
    },
    {
        "INT(-3.2) should be explicitly tested to confirm whether behavior is truncation toward zero or floor toward negative infinity."
    }
},

FunctionDoc{
    "ROUND",
    {},
    FunctionCategory::Numeric,
    1, 2,
    "Round a numeric value to a specified number of decimal places.",
    {
        "ROUND(<n>)",
        "ROUND(<n>, <decimals>)"
    },
    { "ROUND(12.3456)", "ROUND(12.3456, 2)" },
    {
        "One-argument form rounds using the engine's default integer-style behavior."
    },
    {
        "Half-boundary behavior should be documented explicitly if financial use becomes important."
    }
},

FunctionDoc{
    "MIN",
    {},
    FunctionCategory::Numeric,
    2, 32,
    "Return the smallest value from two or more numeric expressions.",
    {
        "MIN(<a>, <b>)",
        "MIN(<a>, <b>, ...)"
    },
    { "MIN(4, 9)", "MIN(price1, price2, price3)" },
    {
        "Accepts two or more arguments.",
        "Useful for upper-bound clamping when paired with MAX."
    },
    {
        "Mixed-type argument behavior should remain explicit if coercion is permitted."
    }
},

FunctionDoc{
    "MAX",
    {},
    FunctionCategory::Numeric,
    2, 32,
    "Return the largest value from two or more numeric expressions.",
    {
        "MAX(<a>, <b>)",
        "MAX(<a>, <b>, ...)"
    },
    { "MAX(4, 9)", "MAX(score1, score2, score3)" },
    {
        "Accepts two or more arguments.",
        "Useful for lower-bound clamping when paired with MIN."
    },
    {
        "Mixed-type argument behavior should remain explicit if coercion is permitted."
    }
},

FunctionDoc{
    "MOD",
    {},
    FunctionCategory::Numeric,
    2, 2,
    "Return the remainder from dividing one numeric value by another.",
    { "MOD(<dividend>, <divisor>)" },
    { "MOD(10, 3)", "MOD(counter, 2)", "MOD(day_index, 7)" },
    {
        "Useful for parity checks, cycle logic, and repeating patterns.",
        "Common in date math and rotational indexing."
    },
    {
        "Division by zero must be treated as an error.",
        "Negative-operand remainder behavior should be documented if strict compatibility matters."
    }
},

FunctionDoc{
    "SQRT",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the square root of a numeric value.",
    { "SQRT(<n>)" },
    { "SQRT(9)", "SQRT(area)", "SQRT(distance_squared)" },
    {
        "Intended for non-negative numeric inputs.",
        "Common in geometry and distance calculations."
    },
    {
        "Negative inputs should raise an error unless complex-number support is intentionally added."
    }
},

FunctionDoc{
    "LOG",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the natural logarithm of a numeric value.",
    { "LOG(<n>)" },
    { "LOG(1)", "LOG(value)", "LOG(total)" },
    {
        "Natural logarithm uses base e.",
        "Often paired with EXP."
    },
    {
        "Input must be greater than zero.",
        "Zero or negative inputs should raise an error."
    }
},

FunctionDoc{
    "LOG10",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the base-10 logarithm of a numeric value.",
    { "LOG10(<n>)" },
    { "LOG10(10)", "LOG10(1000)", "LOG10(measurement)" },
    {
        "Useful for scale, magnitude, and scientific/logarithmic reporting."
    },
    {
        "Input must be greater than zero.",
        "Zero or negative inputs should raise an error."
    }
},

FunctionDoc{
    "EXP",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return e raised to the power of the supplied numeric value.",
    { "EXP(<n>)" },
    { "EXP(1)", "EXP(rate)", "EXP(growth_factor)" },
    {
        "Natural exponential function.",
        "Often paired with LOG."
    },
    {
        "Large positive values may overflow depending on numeric backend limits."
    }
},

FunctionDoc{
    "SIN",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the sine of an angle expressed in radians.",
    { "SIN(<radians>)" },
    { "SIN(0)", "SIN(angle)", "SIN(3.14159 / 2)" },
    {
        "Input is assumed to be radians, not degrees.",
        "Part of the trigonometric family with COS and TAN."
    },
    {
        "Degree-based expectations should not be silently assumed."
    }
},

FunctionDoc{
    "COS",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the cosine of an angle expressed in radians.",
    { "COS(<radians>)" },
    { "COS(0)", "COS(3.14159)" },
    {
        "Input is assumed to be radians.",
        "Common for periodic and geometric calculations."
    },
    {}
},

FunctionDoc{
    "TAN",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the tangent of an angle expressed in radians.",
    { "TAN(<radians>)" },
    { "TAN(0)", "TAN(angle)", "TAN(3.14159 / 4)" },
    {
        "Input is assumed to be radians.",
        "Complements SIN and COS in the trig family."
    },
    {
        "Values near odd multiples of pi/2 can grow very large and may expose floating-point instability."
    }
},

FunctionDoc{
    "ASIN",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the arc-sine of a numeric value.",
    { "ASIN(<n>)" },
    { "ASIN(0)", "ASIN(1)", "ASIN(ratio)" },
    {
        "Inverse sine function.",
        "Result is expected in radians."
    },
    {
        "Input domain should be limited to [-1, 1].",
        "Out-of-range values should raise an error."
    }
},

FunctionDoc{
    "ACOS",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the arc-cosine of a numeric value.",
    { "ACOS(<n>)" },
    { "ACOS(0)", "ACOS(1)", "ACOS(ratio)" },
    {
        "Inverse cosine function.",
        "Result is expected in radians."
    },
    {
        "Input domain should be limited to [-1, 1].",
        "Out-of-range values should raise an error."
    }
},

FunctionDoc{
    "ATAN",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the arc-tangent of a numeric value.",
    { "ATAN(<n>)" },
    { "ATAN(0)", "ATAN(1)", "ATAN(slope)" },
    {
        "Inverse tangent function.",
        "Result is expected in radians."
    },
    {
        "Very large magnitudes may compress toward asymptotic output values, which is mathematically expected."
    }
},

FunctionDoc{
    "CEILING",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the smallest integer greater than or equal to the numeric value.",
    { "CEILING(<n>)" },
    { "CEILING(3.1)", "CEILING(9.0)", "CEILING(rate)" },
    {
        "Moves fractional positive values up to the next integer boundary.",
        "Values already integral remain unchanged."
    },
    {
        "Negative-number behavior should still follow the mathematical ceiling definition, not truncation."
    }
},

FunctionDoc{
    "FLOOR",
    {},
    FunctionCategory::Numeric,
    1, 1,
    "Return the largest integer less than or equal to the numeric value.",
    { "FLOOR(<n>)" },
    { "FLOOR(3.9)", "FLOOR(9.0)", "FLOOR(rate)" },
    {
        "Moves fractional positive values down to the prior integer boundary.",
        "Values already integral remain unchanged."
    },
    {
        "Negative-number behavior should still follow the mathematical floor definition, not truncation toward zero."
    }
},

FunctionDoc{
    "BETWEEN",
    {},
    FunctionCategory::Numeric,
    3, 3,
    "Return whether a numeric value lies within an inclusive lower and upper bound.",
    { "BETWEEN(<value>, <low>, <high>)" },
    { "BETWEEN(age, 18, 65)", "BETWEEN(score, 0, 100)", "BETWEEN(x, min_x, max_x)" },
    {
        "Useful for range validation and filter predicates.",
        "Should be treated as logical output even if grouped among numeric-oriented helpers."
    },
    {
        "Bound ordering behavior should be explicit; if <low> > <high>, either document the behavior or normalize it consistently."
    }
},

FunctionDoc{
    "RAND",
    {},
    FunctionCategory::Numeric,
    0, 0,
    "Return a pseudo-random numeric value.",
    { "RAND()" },
    { "RAND()" },
    {
        "Current implementation returns a random value on each call."
    },
    {
        "Distribution and seeding behavior should be documented more precisely if stability matters."
    }
},

// -----------------------------------------------------------------------------
// CURSOR STATE
//
// THESE FOUR ARE DOCUMENTED HERE BUT ARE NOT FUNCTION SPECS, and the difference
// is deliberate. tools/fullstack_docs/normcheck_v1.py scrapes implemented
// functions with FN_SPEC_RE -- `{"NAME", min, max, &fn}` -- so a spec is an entry
// with an EVALUATOR POINTER. None of these have one: they are handled in
// FunctionCall::evalString() before the builtin lookup, because none can be
// expressed as a function over evaluated arguments.
//
// So documenting them moves NEITHER normcheck lane. FN_IDENTITY(fail) is
// SYSFUNC-rows-minus-implementations and these add no SYSFUNC rows;
// FN_COVERAGE(warn) is implementations-minus-SYSFUNC and these add no
// implementations. Measured against the checker's own regex, not assumed.
//
// ===========================================================================
// THE PARAGRAPH ABOVE IS WRONG AND IS LEFT STANDING BECAUSE IT IS INSTRUCTIVE.
// Corrected 2026-09-05, on the run of the commit that introduced it.
//
// MEASURED: IMPLEMENTED went 75 -> 79 and FN_COVERAGE(warn) went 0 -> 4, naming
// exactly DELETED, ISNULL, RECCOUNT and RECNO. FN_IDENTITY(fail) did stay 0, so
// the gate passed and the reading was half right -- which is how it survived
// being written down.
//
// WHY: normcheck_v1.py::implemented_functions() uses BOTH regexes, not one.
//
//     out |= FN_SPEC_RE.finditer(text)                    # every *.cpp
//     if p.name == "function_catalog.cpp":
//         out |= FUNCDOC_RE.finditer(text)                # THIS FILE, extra
//
// A FunctionDoc in THIS FILE counts as implemented. Its docstring says so in
// English -- "runtime BuiltinFnSpec arrays PLUS the FunctionDoc entries defined
// directly in function_catalog.cpp (e.g. ATC, LIKE)" -- three lines above the
// code.
//
// HOW THE ERROR WAS MADE, because it is the transferable part: I READ THE REGEX
// AND NOT THE FUNCTION THAT CALLS IT. FN_SPEC_RE and FUNCDOC_RE are defined in
// two different files, so they looked like two separate scrapers with two
// separate purposes. One of them uses both. A definition tells you what a thing
// IS; only the call site tells you what it DOES.
//
// The claim also asserted it had been "measured", which made it read stronger
// than the reading behind it. That is the same defect this lane has recorded in
// cmd_append_blank.cpp ("when routed by the dispatcher", and nothing routed it)
// and in the WSLADDER spec entry -- a document describing a belief in the
// grammatical mood of a fact.
//
// WHAT IS ACTUALLY TRUE: these four ARE implemented and ARE absent from SYSFUNC,
// so FN_COVERAGE naming them is CORRECT REPORTING rather than a defect. The lane
// is warn-severity precisely because that state is tolerable. SYSFUNC.dbf lives
// under dottalkpp/data/metadata/, which is untracked and absent in every fresh
// clone, so the four cannot usefully be added there today -- see the note below.
//
// ===========================================================================
// THIRD CORRECTION, 2026-09-05, owner-directed ("fix it all"). THE CLAUSE ABOVE
// IS STALE AND IS LEFT STANDING BECAUSE IT WAS TRUE WHEN IT WAS WRITTEN. Both
// of its halves have to go, and they fail for different reasons.
//
// (a) THE TRACKING CLAIM IS OUT OF DATE. `git ls-files dottalkpp/data/metadata/`
//     returns SIXTEEN TRACKED FILES and SYSFUNC.dbf is one of them (20 on disk,
//     16 in git). It is inherited from normcheck_v1.py::sysfunc_state()'s
//     docstring, which said the same thing and has been corrected in place.
//     A stale MOTIVATION outlived its conclusion, which is the harder half of
//     this shape to catch: the sentence still parses, still sounds measured,
//     and the number in it was even right once.
//
// (b) THE CONCLUSION WAS NEVER LOAD-BEARING, because SYSFUNC IS GENERATED AND
//     THESE FOUR ARE ALREADY IN THE GENERATOR'S INPUT. metacollect's
//     build_sysfunc_seed_rows() (src/meta/metacollect.cpp:178) opens by walking
//     dottalk::expr::all_function_docs() -- EVERY FunctionDoc, these four
//     included -- and emits a complete row per doc, taking FUNC_CAT straight
//     from to_string(doc->category), which already yields "Cursor". The three
//     BuiltinFnSpec tables are applied AFTERWARDS as an OVERLAY that refines
//     min/max args and src_file. A FunctionDoc alone therefore produces a full
//     catalogue row and needs no spec table and no source file of its own.
//
//     SO THE FOUR ARE NOT UNADDABLE. THE CATALOGUE IS SIMPLY STALE: SYSFUNC.dbf
//     was seeded before these FunctionDocs existed, and re-running metacollect
//     with --sysfunc-import-out emits them. FN_COVERAGE is reporting a stale
//     artifact, not an unreachable state.
//
// AND THE REGENERATION WOULD HAVE WRITTEN SOMETHING FALSE, which is why the
// generator was fixed in the same change rather than after. build_sysfunc_seed_rows
// set row.calc_call = true for EVERY FunctionDoc unconditionally, so a regenerated
// SYSFUNC would have asserted that these four are reachable from the CALC / `?`
// path -- the one claim this lane has disproved four separate ways, including by
// running NL_P2 and watching `? "NAME:" + ISNULL(f)` print a bare `0` with the
// label swallowed. calc_call is now derived from the category.
//
// COULD THEY BE THEIR OWN SOURCE FILE, e.g. an fn_cursor.cpp beside fn_string /
// fn_date / fn_numeric? NOT UNDER THE CURRENT CONTRACT, and it is one line:
//
//     using BuiltinFnEval = std::string (*)(const std::vector<std::string>& argv);
//
// A raw function pointer over ALREADY-EVALUATED arguments: no area, no cursor,
// no row. THE FOUR SPLIT INTO TWO CLASSES AGAINST IT. DELETED, RECNO and
// RECCOUNT take no arguments and are answered straight off the row
// (`return rv.get_field_str(fn);` in FunctionCall::evalString) -- they need only
// CONTEXT, so a spec contract carrying an area could hold them in a table.
// ISNULL needs context AND AN UNEVALUATED ARGUMENT: it takes a bare field
// reference and refuses ISNULL("x"), ISNULL(1+2) and ISNULL(UPPER(f)) because
// only a stored cell has a null bit, and any argv-shaped spec has evaluated that
// away before the callee sees it. A context parameter alone would reach three of
// the four.
//
// THE SHAPE THAT COULD CARRY CONTEXT ALREADY EXISTS IN THIS TREE, and it is not
// in this file: include/cli/expr/fn_custom.hpp uses
// std::function<std::string(const std::vector<std::string>&)> rather than a raw
// pointer, EXPLICITLY so a body can CAPTURE -- and a capture can hold the area.
// That is the RUNTIME_DEF_FAMILY seam (AIF-155). So "should the cursor functions
// be their own source file" is really "should the function-spec contract carry
// context", and the lane that already built a context-carrying contract is the
// one chartered the same day. Recorded here because nothing else connects them.
// ===========================================================================
// -----------------------------------------------------------------------------

FunctionDoc{
    "DELETED",
    {},
    FunctionCategory::Cursor,
    0, 0,
    "Is the current record flagged deleted?",
    { "DELETED()" },
    { "LIST FOR DELETED()", "COUNT FOR .NOT. DELETED()" },
    {
        "Reads the record the area is parked on; takes no argument.",
        "Requires an open table."
    },
    {}
},

FunctionDoc{
    "RECNO",
    {},
    FunctionCategory::Cursor,
    0, 0,
    "Record number of the current record.",
    { "RECNO()" },
    { "LIST FOR RECNO() > 100" },
    {
        "Reads the cursor; takes no argument.",
        "Until 2026-11-29 RECNO() rendered EMPTY in a '?' marker inside a .dts "
        "script (measured over cnx_persist_proof, cnx_realtime_buffer_proof, "
        "cnx_realtime_index_proof, index_maintenance_failure_proof), so older "
        "specs compare FIELD VALUES. The '?' scalar evaluator now reads it from "
        "the open table; FORMULA_MARKERS FM_4 checks it (AIF-169 marker line)."
    },
    {}
},

FunctionDoc{
    "RECCOUNT",
    {},
    FunctionCategory::Cursor,
    0, 0,
    "Number of records in the current table.",
    { "RECCOUNT()" },
    { "? RECCOUNT()" },
    {
        "About the TABLE rather than the row, but still needs an open area and "
        "still takes no argument, which is why it sits in this category.",
        "Until 2026-11-29 it served only the predicate path and rendered empty "
        "in a '?' marker; the scalar evaluator now reads it too "
        "(FORMULA_MARKERS FM_5)."
    },
    {}
},

FunctionDoc{
    "EOF",
    {},
    FunctionCategory::Cursor,
    0, 0,
    "Is the area at the end-of-file position?",
    { "EOF()" },
    { "? EOF()", "LOCATE FOR ID = 9", "? EOF()" },
    {
        "Since 2026-12-09 the end-of-file position is a real place, as in dBASE "
        "and VFP: RECNO() = RECCOUNT()+1, every field blank, nothing writable. "
        "SKIP past the last record and a missed LOCATE, CONTINUE or SEEK park "
        "there. Before that EOF() was .T. only on an empty table "
        "(EOF_SEMANTICS)."
    },
    {}
},

FunctionDoc{
    "BOF",
    {},
    FunctionCategory::Cursor,
    0, 0,
    "Did the last move try to go before the first record?",
    { "BOF()" },
    { "SKIP -1", "? BOF()" },
    {
        "SKIP before the first record leaves the pointer ON record 1 with BOF() "
        ".T.; any positioning clears it. .T. on an empty table."
    },
    {}
},

FunctionDoc{
    "FOUND",
    {},
    FunctionCategory::Cursor,
    0, 0,
    "Did the last LOCATE, CONTINUE or SEEK in this area find a record?",
    { "FOUND()" },
    { "SEEK \"SMITH\"", "? FOUND()" },
    {
        "Per area, set by LOCATE, CONTINUE and SEEK (and FIND, which is SEEK). "
        "A SET NEAR landing positions on the next key with FOUND() .F., as VFP "
        "does. New 2026-12-09 (EOF_SEMANTICS)."
    },
    {}
},

FunctionDoc{
    "ISNULL",
    {},
    FunctionCategory::Cursor,
    1, 1,
    "Is this field NULL in the current record?",
    { "ISNULL(<field>)" },
    { "LIST FOR ISNULL(VNAME)", "COUNT FOR ISNULL(ID)", "? ISNULL(VNAME)" },
    {
        "THE ARGUMENT IS A FIELD NAME AND IS NOT EVALUATED. A null cell and a "
        "blank cell both evaluate to the empty string, so a function handed an "
        "evaluated argument could not tell them apart -- the one question this "
        "answers. min_args/max_args count a TOKEN here, not a value.",
        "ISNULL(\"x\") and ISNULL(1+2) are refused: only a stored cell has a "
        "null bit.",
        "A field that CANNOT be null answers .F. rather than erroring -- that is "
        "the true answer. An unknown field name is an error, as it is anywhere.",
        "Only VFP-flavour tables carrying a _NullFlags column can hold a null."
    },
    {}
},

// -----------------------------------------------------------------------------
// ALL DOCS
// -----------------------------------------------------------------------------

    };

    return docs;
}

} // anonymous namespace

const FunctionDoc* get_function_doc(const std::string& name)
{
    const std::string want = upcopy(name);
    const auto& docs = all_docs_storage();

    for (const auto& doc : docs) {
        if (doc.name == want) {
            return &doc;
        }
        for (const auto& alias : doc.aliases) {
            if (alias == want) {
                return &doc;
            }
        }
    }

    return nullptr;
}

std::vector<const FunctionDoc*> all_function_docs()
{
    static const std::vector<const FunctionDoc*> ptrs = [] {
        std::vector<const FunctionDoc*> out;
        const auto& docs = all_docs_storage();
        out.reserve(docs.size());
        for (const auto& doc : docs) {
            out.push_back(&doc);
        }
        return out;
    }();

    return ptrs;
}

const char* to_string(FunctionCategory cat)
{
    switch (cat) {
        case FunctionCategory::String:       return "String";
        case FunctionCategory::Search:       return "Search";
        case FunctionCategory::Construction: return "Construction";
        case FunctionCategory::Conversion:   return "Conversion";
        case FunctionCategory::Logical:      return "Logical";
        case FunctionCategory::Numeric:      return "Numeric";
        case FunctionCategory::Date:         return "Date";
        case FunctionCategory::Cursor:       return "Cursor";
        case FunctionCategory::Misc:
        default:                             return "Misc";
    }
}

} // namespace dottalk::expr
