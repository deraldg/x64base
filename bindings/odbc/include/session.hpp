// @dottalk.file v1
// subsystem: bindings
// layer: header
// owns: ODBC native session feasibility adapter
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#pragma once
#include <cstdint>
#include "sqlsel/select_context.hpp"
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace x64odbc {
enum class Code { closed, invalid_handle, invalid_path, unsupported, io, conversion };
struct Error : std::runtime_error {
    Code code;
    Error(Code c, const std::string& message) : std::runtime_error(message), code(c) {}
};
using Cell = std::variant<std::monostate, std::int64_t, std::string>;
struct Row { std::uint64_t record; std::vector<Cell> cells; };
using Cursor = std::uint64_t;

// Experimental native seam only, NOT an ODBC API or SQL executor. No mutations
// are exposed. Owns cursors; callers cannot access the underlying DbArea.
// Serialized calls only. Current fixtures use ASCII C and integral N fields.
class Session final {
public:
    explicit Session(const std::filesystem::path& root);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    sqlsel::SelectResult execute_select(const std::string& sql);
    Cursor open_table(const std::string& name);
    bool fetch(Cursor cursor, Row& row);
    void close_cursor(Cursor cursor);
    void disconnect() noexcept;
private:
    Cursor open_table_impl(const std::string& name, bool sql_types);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
