// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: CMDHELP REGISTRY report
// project: project.x64base.runtime
// lane: AIF-201
// owner: member.derald
// status: supported
#pragma once

#include <iosfwd>
#include <string>
#include <vector>

namespace cmdhelp {

// CMDHELP REGISTRY [AS JSON | CHECK [<syscmd-dbf>]] (DQ-0096). `words` is the
// whole CMDHELP argument list, words[0] being REGISTRY.
void registry_report(std::ostream& os, const std::vector<std::string>& words);

} // namespace cmdhelp
