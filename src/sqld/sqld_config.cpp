// @dottalk.file v1
// subsystem: sqld
// layer: source
// owns: x64base_sqld configuration (sqld.json) -- read, check, canonicalize
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
#include "sqld_config.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

namespace sqld {
namespace fs = std::filesystem;
using nlohmann::json;

bool is_loopback_host(const std::string& host) {
    return host == "127.0.0.1" || host == "::1" || host == "localhost";
}

namespace {

bool read_int(const json& obj, const char* key, int lo, int hi, int& out, std::string& error,
              const std::string& where) {
    if (!obj.contains(key)) return true;
    const auto& v = obj.at(key);
    if (!v.is_number_integer()) { error = where + "." + key + " must be a whole number"; return false; }
    const auto n = v.get<long long>();
    if (n < lo || n > hi) {
        error = where + "." + key + " must be " + std::to_string(lo) + ".." + std::to_string(hi);
        return false;
    }
    out = static_cast<int>(n);
    return true;
}

bool valid_db_key(const std::string& k) {
    if (k.empty() || k.size() > 64) return false;
    for (unsigned char c : k)
        if (!(std::isalnum(c) || c == '_' || c == '-')) return false;
    return true;
}

}  // namespace

bool load_config(const fs::path& path, Config& out, std::string& error) {
    out = Config{};
    out.source = path;
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "cannot read config " + path.string(); return false; }
    std::stringstream ss; ss << in.rdbuf();
    json j;
    try {
        j = json::parse(ss.str(), nullptr, true, /*ignore_comments=*/true);
    } catch (const std::exception& e) {
        error = "config " + path.string() + " is not valid JSON: " + e.what();
        return false;
    }
    if (!j.is_object()) { error = "config must be a JSON object"; return false; }

    static const std::set<std::string> known = {"listen", "limits", "databases", "access", "log", "data_root",
                                                "member_limits"};
    for (auto it = j.begin(); it != j.end(); ++it)
        if (!known.count(it.key())) { error = "unknown config key '" + it.key() + "'"; return false; }

    if (j.contains("listen")) {
        const auto& l = j.at("listen");
        if (!l.is_object()) { error = "listen must be an object"; return false; }
        if (l.contains("host")) {
            if (!l.at("host").is_string()) { error = "listen.host must be text"; return false; }
            out.host = l.at("host").get<std::string>();
        }
        int port = out.port;
        if (!read_int(l, "port", 1, 65535, port, error, "listen")) return false;
        out.port = static_cast<std::uint16_t>(port);
    }
    if (!is_loopback_host(out.host)) {
        error = "listen.host " + out.host + " is not loopback; remote access waits for phase J4 (TLS and the security review)";
        return false;
    }
    if (j.contains("limits")) {
        const auto& l = j.at("limits");
        if (!l.is_object()) { error = "limits must be an object"; return false; }
        if (!read_int(l, "max_connections", 1, 1024, out.max_connections, error, "limits")) return false;
        if (!read_int(l, "statement_timeout_s", 1, 86400, out.statement_timeout_s, error, "limits")) return false;
        if (!read_int(l, "idle_timeout_s", 1, 86400, out.idle_timeout_s, error, "limits")) return false;
        if (!read_int(l, "max_batch_rows", 1, 5000, out.max_batch_rows, error, "limits")) return false;
    }
    if (j.contains("member_limits")) {
        const auto& m = j.at("member_limits");
        if (!m.is_object()) { error = "member_limits must be an object: { \"member.key\": { ... } }"; return false; }
        for (auto it = m.begin(); it != m.end(); ++it) {
            const std::string where = "member_limits." + it.key();
            if (it.key().rfind("member.", 0) != 0) { error = where + ": a member key starts with \"member.\""; return false; }
            if (!it.value().is_object() || it.value().empty()) {
                error = where + " must be an object with statement_timeout_s, memory_mb or both";
                return false;
            }
            for (auto k = it.value().begin(); k != it.value().end(); ++k)
                if (k.key() != "statement_timeout_s" && k.key() != "memory_mb") {
                    error = where + ": unknown key '" + k.key() + "' (statement_timeout_s, memory_mb)";
                    return false;
                }
            MemberLimits lim;
            // Never above the server's own: a member's limit can only be lower.
            if (!read_int(it.value(), "statement_timeout_s", 1, out.statement_timeout_s, lim.statement_timeout_s, error, where)) return false;
            if (!read_int(it.value(), "memory_mb", 128, 1048576, lim.memory_mb, error, where)) return false;
            out.member_limits[it.key()] = lim;
        }
    }
    if (!j.contains("databases") || !j.at("databases").is_object() || j.at("databases").empty()) {
        error = "databases must name at least one database: { \"key\": \"folder holding its tables\" }";
        return false;
    }
    // Top-level default first: a database entry may override it (J5).
    if (j.contains("access")) {
        if (!j.at("access").is_string()) { error = "access must be text"; return false; }
        out.access = j.at("access").get<std::string>();
    }
    auto valid_access = [](const std::string& a) { return a == "read_only" || a == "read_write"; };
    if (!valid_access(out.access)) {
        error = "access '" + out.access + "' must be read_only or read_write";
        return false;
    }
    for (auto it = j.at("databases").begin(); it != j.at("databases").end(); ++it) {
        if (!valid_db_key(it.key())) {
            error = "database key '" + it.key() + "' must be 1..64 letters, digits, '_' or '-'";
            return false;
        }
        // "key": "folder"  or  "key": { "path": "folder", "access": "read_write" }
        std::string folder, access = out.access;
        if (it.value().is_string()) {
            folder = it.value().get<std::string>();
        } else if (it.value().is_object() && it.value().contains("path") && it.value().at("path").is_string()) {
            folder = it.value().at("path").get<std::string>();
            for (auto k = it.value().begin(); k != it.value().end(); ++k)
                if (k.key() != "path" && k.key() != "access" && k.key() != "lmdb") {
                    error = "databases." + it.key() + ": unknown key '" + k.key() + "' (path, access, lmdb)";
                    return false;
                }
            if (it.value().contains("access")) {
                if (!it.value().at("access").is_string()) { error = "databases." + it.key() + ".access must be text"; return false; }
                access = it.value().at("access").get<std::string>();
            }
            if (it.value().contains("lmdb")) {
                if (!it.value().at("lmdb").is_string()) { error = "databases." + it.key() + ".lmdb must be a folder path"; return false; }
                std::error_code le;
                const fs::path lp = it.value().at("lmdb").get<std::string>();
                if (!fs::is_directory(lp, le)) {
                    error = "databases." + it.key() + ".lmdb: folder " + lp.string() + " does not exist";
                    return false;
                }
                out.db_lmdb[it.key()] = fs::canonical(lp, le);
            }
        } else {
            error = "databases." + it.key() + " must be a folder path or { \"path\": ..., \"access\": ... }";
            return false;
        }
        if (!valid_access(access)) {
            error = "databases." + it.key() + ".access '" + access + "' must be read_only or read_write";
            return false;
        }
        std::error_code ec;
        fs::path p = folder;
        if (!fs::is_directory(p, ec)) {
            error = "databases." + it.key() + ": folder " + p.string() + " does not exist";
            return false;
        }
        out.databases[it.key()] = fs::canonical(p, ec);
        if (ec) { error = "databases." + it.key() + ": cannot resolve " + p.string(); return false; }
        out.db_access[it.key()] = access;
    }
    if (j.contains("log")) {
        if (!j.at("log").is_string()) { error = "log must be a file path"; return false; }
        out.log = j.at("log").get<std::string>();
    }
    if (!j.contains("data_root") || !j.at("data_root").is_string()) {
        error = "data_root must name the DATA folder that holds metadata/identity (the CLI's data root)";
        return false;
    }
    {
        std::error_code ec;
        fs::path p = j.at("data_root").get<std::string>();
        if (!fs::is_directory(p / "metadata" / "identity", ec)) {
            error = "data_root " + p.string() + " has no metadata/identity catalog";
            return false;
        }
        out.data_root = fs::canonical(p, ec);
    }
    return true;
}

}  // namespace sqld
