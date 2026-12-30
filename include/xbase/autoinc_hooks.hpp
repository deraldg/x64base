// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: the seam between a classic table and the catalog that keeps its AUTOINC counter
// project: project.x64base.runtime
// lane: AIF-156
// owner: member.derald
// status: supported

#pragma once

// AUTOINC plan, classic step (A3, 2026-12-30 PT; ruling A-b). A dBASE or
// FoxPro 2.6 file has no room for an autoincrement mark or a counter, so both
// live in the table's own database, in its key catalog. xbase does not know
// catalogs: an upper layer installs these functions, shaped like index_hooks
// and write_hooks. With nothing installed a classic table numbers no field.

#include <string>

namespace xbase {

class DbArea;

namespace autoinc_hooks {

struct Counter {
    std::string field;     // upper case
    long long next = 0;
    int step = 1;
};

// Read and advance: every program that adds rows needs these two.
struct Reader {
    // The live row of A's table, read from disk now. False: it has none.
    bool (*find)(const DbArea&, Counter& out) = nullptr;
    // The caller holds the data table's lock, which is what serializes this.
    bool (*store)(DbArea&, long long next) = nullptr;
    // True when A has a database to keep a counter in.
    bool (*available)(const DbArea&) = nullptr;
};

// Declare and retire: the CLI's catalog writer.
struct Writer {
    bool (*declare)(DbArea&, const Counter&, std::string* err) = nullptr;
    // Retire the row of the table at this path, if there is one.
    bool (*retire)(const std::string& dbf_path, std::string* err) = nullptr;
};

void install(Reader r) noexcept;
void install(Writer w) noexcept;

bool find(const DbArea& a, Counter& out);
bool store(DbArea& a, long long next);
bool available(const DbArea& a);
bool declare(DbArea& a, const Counter& c, std::string* err);
// A new classic table at `dbf_path`, or one that was just erased: the counter
// of an older table of the same name is not its own.
bool retire(const std::string& dbf_path, std::string* err = nullptr);

} // namespace autoinc_hooks
} // namespace xbase
