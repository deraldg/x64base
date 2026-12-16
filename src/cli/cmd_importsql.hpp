// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <sstream>

namespace xbase
{
    class DbArea;
}

void cmd_IMPORTSQL(xbase::DbArea& area, std::istringstream& iss);
// True when the last cmd_IMPORTSQL call was a FILE import that ended in
// "IMPORT: OK" (AIF-206; read by DDL CREATE ... SEED CSV).
bool importsql_last_file_ok();
void cmd_EXPORTSQL(xbase::DbArea& area, std::istringstream& iss);