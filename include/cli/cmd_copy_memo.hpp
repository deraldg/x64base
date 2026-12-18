// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental

#pragma once

#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace cli {
// COPY MEMO <field> TO <file> [RAW]; tok starts at MEMO. See cmd_copy_memo.cpp.
void copy_memo(xbase::DbArea& a, const std::vector<std::string>& tok, bool overwrite);
// APPEND MEMO <field> FROM <file> [OVERWRITE]; tok starts at MEMO. x64 BLOB
// (W) fields only (DQ-0084 B1). See cmd_copy_memo.cpp.
void append_memo(xbase::DbArea& a, const std::vector<std::string>& tok);
// DQ-0084 B2b: BLOB bytes -> the W slot text (new Binary object id, "" = empty).
bool blob_object_for_bytes(xbase::DbArea& a, int field1, const std::string& bytes,
                           std::string& stored_out, std::string& err_out);
}
