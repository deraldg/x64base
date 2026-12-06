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
}
