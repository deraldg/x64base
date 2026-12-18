// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: native x64 BLOB (W) over the ODBC session seam: read, write, refusals
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
// DQ-0084 B2a. A native BLOB column (x64 W) reads as its bytes, takes bytes
// from a binary parameter (the driver's WM-10b byte-value route) or a hex
// literal X'..', refuses text, and refuses every use but select, store,
// IS [NOT] NULL and COUNT (ruling B-h).
#include "security/sha256.hpp"
#include "session/session.hpp"
#include "sqlsel/dml_context.hpp"
#include "sqlsel/blob_sql.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/x64_blob_limits.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
static void require(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static bool refused(const sqlsel::StatementResult& r, sqlsel::DiagnosticCode code) {
    if (!r.has_error()) return false;
    for (const auto& d : r.diagnostics) if (d.code == code) return true;
    return false;
}
static std::string all_text(const sqlsel::StatementResult& r) {
    std::string s; for (const auto& d : r.diagnostics) s += d.text + "\n"; return s;
}
static std::string pic_of(x64odbc::Session& s, int id) {
    auto r = s.execute_select("SELECT PIC FROM blq WHERE ID=" + std::to_string(id));
    require(r.rows.ok && r.rows.rows.size() == 1, "select PIC of ID " + std::to_string(id));
    require(r.rows.columns[0].ftype == 'W', "PIC not reported as W");
    require(r.rows.rows[0].cell_kind(0) == dottalk::TupleCellKind::Present, "PIC of ID " + std::to_string(id) + " is NULL");
    return r.rows.rows[0].values[0];
}
int main() {
    const fs::path root = fs::temp_directory_path() /
        ("odbc-blob-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    int rc = 0;
    try {
        std::string error;
        require(xbase::dbf_create::create_dbf((root / "blq.dbf").string(),
                {{"ID", 'N', 4, 0}, {"PIC", 'W', 8, 0, "", true}}, xbase::dbf_create::Flavor::X64, error),
                "create blq: " + error);
        std::string bytes;
        for (int i = 0; i < 256; ++i) bytes.push_back(static_cast<char>(i));
        bytes += std::string("\r\n\x1a", 3);
        {
            x64odbc::Session s(root, true);
            // Binary parameter: what the driver does for SQL_C_BINARY.
            {
                const std::string prefix = "\x1Fx64bytes:test:";
                sqlsel::ByteValueScope scope(prefix, {bytes});
                auto r = s.execute_dml("INSERT INTO blq (ID, PIC) VALUES (1, " +
                                       sqlsel::blobsql::text_expression(sqlsel::byte_value_token(prefix, 0)) + ")");
                require(!r.has_error() && r.affected == 1, "binary parameter insert: " + all_text(r));
            }
            // Zero bytes = the empty BLOB, not NULL.
            {
                const std::string prefix = "\x1Fx64bytes:test2:";
                sqlsel::ByteValueScope scope(prefix, {std::string()});
                auto r = s.execute_dml("INSERT INTO blq (ID, PIC) VALUES (2, " +
                                       sqlsel::blobsql::text_expression(sqlsel::byte_value_token(prefix, 0)) + ")");
                require(!r.has_error() && r.affected == 1, "empty binary insert: " + all_text(r));
            }
            auto r3 = s.execute_dml("INSERT INTO blq (ID, PIC) VALUES (3, X'00FF0D0A')");
            require(!r3.has_error() && r3.affected == 1, "hex insert: " + all_text(r3));
            auto r4 = s.execute_dml("INSERT INTO blq (ID, PIC) VALUES (4, NULL)");
            require(!r4.has_error(), "NULL insert: " + all_text(r4));
            auto u = s.execute_dml("UPDATE blq SET PIC = X'414243' WHERE ID = 2");
            require(!u.has_error() && u.affected == 1, "hex update: " + all_text(u));

            // Refusals: text, malformed and misplaced literals, B-h uses.
            auto text = s.execute_dml("INSERT INTO blq (ID, PIC) VALUES (9, 'abc')");
            require(text.has_error() && all_text(text).find("text is not bytes") != std::string::npos,
                    "text into BLOB not refused: " + all_text(text));
            require(refused(s.execute_dml("INSERT INTO blq (ID, PIC) VALUES (9, X'123')"), sqlsel::DiagnosticCode::Syntax), "odd hex not refused");
            require(refused(s.execute_dml("INSERT INTO blq (ID, PIC) VALUES (9, X'GG')"), sqlsel::DiagnosticCode::Syntax), "bad hex not refused");
            require(refused(s.execute_dml("UPDATE blq SET ID = 9 WHERE PIC = X'00'"), sqlsel::DiagnosticCode::Syntax), "hex in WHERE not refused");
            require(refused(s.execute_dml("DELETE FROM blq WHERE PIC = 'x'"), sqlsel::DiagnosticCode::Unsupported), "BLOB compare in DELETE not refused");
            for (const char* q : {"SELECT ID FROM blq WHERE PIC = 'x'", "SELECT ID FROM blq ORDER BY PIC",
                                  "SELECT PIC, COUNT(*) FROM blq GROUP BY PIC", "SELECT DISTINCT PIC FROM blq",
                                  "SELECT MAX(PIC) FROM blq", "SELECT ID FROM blq WHERE ID = X'01'"}) {
                auto sr = s.execute_select(q);
                bool unsupported = false;
                for (const auto& d : sr.diagnostics) if (d.code == sqlsel::DiagnosticCode::Unsupported) unsupported = true;
                require(!sr.rows.ok && unsupported, std::string("not refused: ") + q);
            }
            // Allowed: IS [NOT] NULL and COUNT.
            auto nn = s.execute_select("SELECT ID FROM blq WHERE PIC IS NULL");
            require(nn.rows.ok && nn.rows.rows.size() == 1 && nn.rows.rows[0].values[0] == "4", "IS NULL");
            auto cnt = s.execute_select("SELECT COUNT(PIC) FROM blq");
            require(cnt.rows.ok && cnt.rows.rows.size() == 1 && cnt.rows.rows[0].values[0] == "3", "COUNT(PIC)");
            // SET BLOBMAX applies to SQL writes too.
            xbase::set_x64_blob_max_bytes(2);
            auto big = s.execute_dml("UPDATE blq SET PIC = X'010203' WHERE ID = 3");
            xbase::reset_x64_blob_max_bytes();
            require(refused(big, sqlsel::DiagnosticCode::ConstraintViolation), "BLOBMAX not applied: " + all_text(big));
        }
        {   // A fresh session reads the committed bytes back exactly.
            x64odbc::Session s(root);
            require(pic_of(s, 1) == bytes, "binary parameter bytes changed");
            require(pic_of(s, 2) == "ABC", "hex update bytes");
            require(pic_of(s, 3) == std::string("\x00\xff\r\n", 4), "hex insert bytes");
            // DQ-0084 B2b: LENGTH / OCTET_LENGTH count a BLOB's bytes over ODBC.
            auto len = s.execute_select("SELECT ID, OCTET_LENGTH(PIC), LENGTH(PIC) FROM blq ORDER BY ID");
            require(len.rows.ok && len.rows.rows.size() == 4, "OCTET_LENGTH select");
            require(len.rows.rows[0].values[1] == std::to_string(bytes.size()) && len.rows.rows[0].values[2] == std::to_string(bytes.size()),
                    "OCTET_LENGTH of the binary parameter: " + len.rows.rows[0].values[1]);
            require(len.rows.rows[1].values[1] == "3" && len.rows.rows[2].values[1] == "4", "OCTET_LENGTH of the hex values");
            require(dottalk::is_null_cell(len.rows.rows[3].cell_kind(1)), "OCTET_LENGTH of NULL is not NULL");
            auto where = s.execute_select("SELECT ID FROM blq WHERE LENGTH(PIC) > 3 ORDER BY ID");
            require(where.rows.ok && where.rows.rows.size() == 2, "LENGTH in WHERE");
            // DQ-0084 B2c: SHA256 over ODBC, the same digest the CLI gives.
            auto sha = s.execute_select("SELECT ID, SHA256(PIC) FROM blq ORDER BY ID");
            require(sha.rows.ok && sha.rows.rows.size() == 4, "SHA256 select: " + std::string(sha.rows.ok ? "" : "refused"));
            require(sha.rows.rows[1].values[1] == "b5d4045c3f466fa91fe2cc6abe79232a1a57cdf104f7a26e716e0a1e2789df78",
                    "SHA256 of ABC: " + sha.rows.rows[1].values[1]);
            require(sha.rows.rows[2].values[1] == dottalk::security::sha256_hex_core(std::string("\x00\xff\r\n", 4)),
                    "SHA256 of the hex insert");
            require(dottalk::is_null_cell(sha.rows.rows[3].cell_kind(1)), "SHA256 of NULL is not NULL");
            auto shaw = s.execute_select("SELECT ID FROM blq WHERE SHA256(PIC) = 'b5d4045c3f466fa91fe2cc6abe79232a1a57cdf104f7a26e716e0a1e2789df78'");
            require(shaw.rows.ok && shaw.rows.rows.size() == 1 && shaw.rows.rows[0].values[0] == "2", "SHA256 in WHERE");
            auto all = s.execute_select("SELECT ID FROM blq ORDER BY ID");
            require(all.rows.ok && all.rows.rows.size() == 4, "refused statements left rows behind");
        }
        std::cout << "odbc_blob_test: PASS\n";
    } catch (const std::exception& e) {
        std::cerr << "odbc_blob_test: FAIL: " << e.what() << "\n";
        rc = 1;
    }
    std::error_code ec; fs::remove_all(root, ec);
    return rc;
}
