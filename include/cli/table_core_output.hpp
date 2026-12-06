// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: where the shell-free commit and rollback bodies print their catalogue lines
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental

#pragma once

#include <iosfwd>
#include <string>
#include <unordered_map>

#include "help/helpdata_messages.hpp"

// WM-3e-2b (AIF-177). The commit and rollback bodies are compiled by the CLI and
// by the ODBC driver (cmake/X64baseSqlselCore.cmake). Their catalogue lines went
// through cli::cmdout, which is the CLI's output router and its SET LANGUAGE
// locale, neither of which the driver has. They now go through here:
//
//   a sink given      the line goes to that stream (CommitOptions::out)
//   no sink, a host   the host prints it -- the CLI registers cmdout, so the
//                     CLI prints exactly what it printed before
//   neither           std::cout, in the catalogue's default locale
//
// The CLI registers its host in cmd_commit.cpp.
namespace cli { namespace coreout {

using Vars = std::unordered_map<std::string, std::string>;

struct Host {
    void (*print_prefixed)(const char* cmd, dottalk::helpdata::MessageId id,
                           const Vars& vars) = nullptr;
    std::string (*message_text)(dottalk::helpdata::MessageId id,
                                const Vars& vars) = nullptr;
};

void set_host(const Host& host);

// The text of one catalogue line, in the host's locale when there is one.
std::string message_text(dottalk::helpdata::MessageId id, const Vars& vars = {});

// "CMD: text" -- to `sink` when given, else as above.
void prefixed_message(std::ostream* sink, const char* cmd,
                      dottalk::helpdata::MessageId id, const Vars& vars = {});

}} // namespace cli::coreout
