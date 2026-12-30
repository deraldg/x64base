// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include "xbase.hpp"  // xbase::XBaseEngine, xbase::DbArea
#include <string>
#include "block_run.hpp"

namespace dottalk {

inline bool is_match(const std::string& u, const char* a, const char* b) {
    return u == a || u == b;
}

bool handle_buffers_if_active(xbase::XBaseEngine& eng,
                              const std::string& U,
                              const std::string& line_for_scan,
                              const std::string& line_for_loop,
                              blocks::NestCounter* nest = nullptr);

} // namespace dottalk