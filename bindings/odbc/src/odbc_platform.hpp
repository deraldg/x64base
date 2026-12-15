// @dottalk.file v1
// subsystem: bindings
// layer: header
// owns: the ODBC driver's few operating-system calls (trace file, DSN keys, clock)
// project: project.x64base.odbc
// lane: AIF-203
// owner: member.derald
// status: experimental
//
// AIF-203 L2. Everything else in driver.cpp is standard C++20; the calls that
// differ between Windows and Linux are here, each in one place. Include after
// <sql.h> / <odbcinst.h> (SQLWCHAR and SQLGetPrivateProfileStringW).
#pragma once
#include "odbc_text.hpp"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

namespace x64odbc_platform {

// The developer trace file named by X64BASE_ODBC_TRACE, opened for append, or
// null when the variable is unset. Same variable name on every platform.
inline FILE* open_trace() noexcept {
#ifdef _WIN32
    wchar_t path[32768]{};
    const auto n = GetEnvironmentVariableW(L"X64BASE_ODBC_TRACE", path, 32768);
    if (!n || n >= 32768) return nullptr;
    FILE* out{};
    return _wfopen_s(&out, path, L"a") == 0 ? out : nullptr;
#else
    const char* path = std::getenv("X64BASE_ODBC_TRACE");
    if (!path || !*path) return nullptr;
    return std::fopen(path, "a");
#endif
}

// One key of a named DSN from ODBC.INI (the registry on Windows, odbc.ini on
// unixODBC), through the installer API both Driver Managers ship. Returns the
// count the API returns; `out` holds the value (empty when the key is absent).
inline int dsn_key(const x64text::wtext& dsn, const char16_t* key, x64text::wtext& out) {
    const auto section = x64text::to_sql<SQLWCHAR>(dsn);
    const auto entry = x64text::to_sql<SQLWCHAR>(x64text::wtext(key));
    const auto empty = x64text::to_sql<SQLWCHAR>(x64text::wtext());
    const auto file = x64text::to_sql<SQLWCHAR>(x64text::wtext(u"ODBC.INI"));
    SQLWCHAR buf[4096]{};
    const int n = SQLGetPrivateProfileStringW(section.c_str(), entry.c_str(), empty.c_str(), buf, 4096, file.c_str());
    out = x64text::from_sql(buf, n > 0 ? static_cast<std::size_t>(n) : 0);
    return n;
}

// Narrow engine text (names, C fields in messages, engine diagnostics) as
// driver text: the process ANSI code page, ruling MW1 (2026-12-06 PT), fixed
// in 0.3.6 (LX-m). Windows asks MultiByteToWideChar(CP_ACP); Linux has no
// ANSI code page and uses Windows-1252, the code page the engine's tables are
// written in on Windows (a documented platform row, AIF-203). ASCII is
// copied as is.
inline x64text::wtext ansi_to_utf16(std::string_view s) {
    bool ascii = true;
    for (const char c : s) if (static_cast<unsigned char>(c) > 0x7F) { ascii = false; break; }
    if (ascii) return x64text::wtext(s.begin(), s.end());
#ifdef _WIN32
    if (s.size() <= 0x7FFFFFFF) {
        const int n = MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        if (n > 0) {
            std::wstring w(static_cast<std::size_t>(n), L'\0');
            MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
            return x64text::wtext(w.begin(), w.end());   // wchar_t is 2 bytes here: unit for unit
        }
    }
#endif
    return x64text::cp1252_to_utf16(s);
}

// Bits of a monotonic clock, to mix into a random seed.
inline std::uint64_t clock_bits() noexcept {
    return static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
}

} // namespace x64odbc_platform
