// @dottalk.file v1
// subsystem: sqld
// layer: header
// owns: x64base_sqld configuration (sqld.json) -- read, check, canonicalize
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// Contract section 6.1 (S-f amended 2026-12-17: JSON, comments allowed). Every problem is
// a start-up error with a sentence naming the key, never a runtime surprise.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

namespace sqld {

// member_limits (AIF-215): what one member's connections may use. 0 = as the server.
struct MemberLimits {
    int statement_timeout_s = 0;
    int memory_mb = 0;
};

struct Config {
    std::string host = "127.0.0.1";
    std::uint16_t port = 8766;
    int max_connections = 16;          // S-g
    int statement_timeout_s = 300;     // per statement; 0 = none; 57014 at a check point (contract 9h)
    int idle_timeout_s = 1800;
    int max_batch_rows = 5000;
    std::map<std::string, MemberLimits> member_limits;   // member key -> its own, lower limits (9l)
    std::map<std::string, std::filesystem::path> databases;   // key -> folder holding the tables
    std::string access = "read_only";  // default for every database: read_only or read_write (J5)
    std::map<std::string, std::string> db_access;   // key -> read_only | read_write
    // key -> the folder holding that database's LMDB index envs (<table>.cdx.d);
    // absent = the session derives <data root>/lmdb (Session::set_lmdb_root)
    std::map<std::string, std::filesystem::path> db_lmdb;
    std::filesystem::path log;         // empty = stderr
    std::filesystem::path data_root;   // identity catalog home (DATA slot); required
    std::filesystem::path source;      // the file this came from
};

// Reads and checks `path`. On failure returns false and `error` is one sentence.
bool load_config(const std::filesystem::path& path, Config& out, std::string& error);

// True for 127.0.0.1, ::1 and localhost. J1-J3 bind loopback only (J-f, J-h).
bool is_loopback_host(const std::string& host);

}  // namespace sqld
