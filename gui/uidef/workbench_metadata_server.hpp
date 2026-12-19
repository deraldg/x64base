// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: the Metadata page's server source: the schema model read over XWP META (metadata viewer M5b, DQ-0095)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
//
// The Workbench Metadata page shows a harvest snapshot through
// dottalk::datadict::inspect_metadata. This builds the SAME model from a
// running x64base_sqld instead, so every tab (Fields, Indexes, Relations,
// Display, Provenance, Changes, Anomalies) works over the server too. One
// connection, read-only, metadata only (ruling V-a: no master-data rows; the
// row count is one SELECT COUNT(*) per table, as the harvest measures it).
//
// What comes from where (XWP 1.4, server contract 9i):
//   tables     META kind 1      fields, display  META kind 6 (types, widths,
//   primary    META kind 3                       stored captions/formats/...)
//   tags       META kind 4      relations        META kind 7
// Rules are not served over XWP (no META kind): a server model has none.
//
// Connection settings are the ones the Cascade app's server mode reads
// (uidef_data_server.cpp): UIDEF_SERVER=host:port/database,
// UIDEF_SERVER_MEMBER, UIDEF_SERVER_TOKEN_FILE. The token is read from the
// file, sent once and never kept.
#pragma once
#include <cstdint>
#include <string>

#include "workbench_metadata.hpp"

namespace dottalk::workbench {

struct ServerSpec {
    std::string host;
    std::uint16_t port{};
    std::string database, member, token_file;
    std::string text() const { return host + ":" + std::to_string(port) + "/" + database; }
};

// host:port/database. False + err on any other shape.
bool parse_server_spec(const std::string& spec, ServerSpec& out, std::string& err);
// From UIDEF_SERVER / UIDEF_SERVER_MEMBER / UIDEF_SERVER_TOKEN_FILE. False
// when UIDEF_SERVER is not set (err empty) or the settings are incomplete
// (err says what is missing).
bool server_spec_from_env(ServerSpec& out, std::string& err);

// The model of one database on a server: one family named for the server
// ("server <host:port/db>"), its tables as the server lists them. On failure
// the model's error says why (connect, login, a server below XWP 1.4).
MetadataModel inspect_metadata_server(const ServerSpec& spec);

// Of `m`'s families, the one whose table names overlap `tables` most (names
// compared ignoring case; ties: the first). npos when none shares a name.
// Lets the page compare a server database with the harvested family that
// describes the same folder.
std::size_t best_family_match(const MetadataModel& m, const MetaFamily& with, const MetadataModel& with_model);

}  // namespace dottalk::workbench
