// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_setcnx.cpp
// SET CNX [<name-or-path>]
// Resolve CNX using SET PATH INDEXES slot via cli/path_resolver.

// @dottalk.usage.voluntary v1
// NOT UNDER CONTRACT -- voluntary description, offered not promised.
// Nothing verifies this block and nothing may fail because of it.
// The binding identity for this surface is the @dottalk.subusage
// contract on its ladder arm in src/cli/cmd_set.cpp.
// owner: DOT|SET CNX
// documents: SET CNX
// category: index
// status: supported
// noargs: mutate
// effect: attach
// mutates: order-state
// usage-access: SET CNX USAGE
// summary:
//   Attach a CNX index container to the current area order state, using an explicit
//   name/path or the current table default.
//
// usage:
//   SET CNX USAGE
//   SET CNX
//   SET CNX <name-or-path>
//   SETCNX
//   SETCNX USAGE
//   SETCNX <name-or-path>
//
// notes:
//   SET CNX with no arguments resolves the default <table>.cnx container.
//   Relative names resolve through the INDEXES path slot.
//   The target file must exist.
//   Attachment is owned by the order subsystem.
//   This mutates order/session state but not table records.
//
// risk:
//   mutates_order_state: yes
//   reads_filesystem: yes
//   mutates_table_data: no
//
// related:
//   SET INDEX
//   SET ORDER
//   CNX
//

#include "xbase.hpp"
#include "cli/command_output.hpp"
#include "cli/order_state.hpp"
#include "cli/path_resolver.hpp"
#include "xbase/ramfs.hpp"

#include <cctype>
#include <filesystem>
#include <sstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

using MessageId = dottalk::helpdata::MessageId;

static fs::path resolve_cnx_token(const std::string& tok)
{
    // Reuse existing INDEX slot resolver.
    // If no extension was provided, default to .cnx.
    fs::path p = dottalk::paths::resolve_index(tok);
    if (!p.has_extension()) p.replace_extension(".cnx");
    return p;
}

static fs::path default_cnx_for(const xbase::DbArea& A)
{
    // Area-aware default: if a DBF is open, use its basename; otherwise fallback.
    std::string stem;

    // If your DbArea lacks these accessors, replace with what you actually have.
    // Common choices in your tree: logicalName(), name(), dbfBasename(), etc.
    if (A.isOpen()) {
        // name() in your tree prints the open filename/path-ish identifier.
        // Convert to stem safely.
        fs::path n(A.name());
        stem = n.stem().string();
        if (stem.empty()) stem = "table";
    } else {
        stem = "table";
    }

    return resolve_cnx_token(stem);
}


static bool is_setcnx_usage_request(const std::string& raw)
{
    std::string t = raw;
    for (char& ch : t) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
    if (t.rfind("SET CNX ", 0) == 0) {
        t = t.substr(8);
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
    }
    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_setcnx_usage()
{
    cli::cmdout::print_message(MessageId::SetCnxUsageText);
}

void cmd_SETCNX(xbase::DbArea& A, std::istringstream& in)
{
    const std::string raw_args = in.str();

    std::string arg;
    fs::path p;

    if (in >> arg) {
        if (is_setcnx_usage_request(arg) || is_setcnx_usage_request(raw_args)) {
            print_setcnx_usage();
            return;
        }
        p = resolve_cnx_token(arg);
    } else {
        p = default_cnx_for(A);
    }

    // F7 (2026-12-08): ramfs-aware, so a vdisk .cnx is found (see cmd_cnx.cpp).
    const bool present = xbase::ramfs::is_virtual(p.string())
        ? xbase::ramfs::exists(p.string())
        : [&] { std::error_code ec; return fs::exists(p, ec); }();
    if (!present) {
        cli::cmdout::print_prefixed_message(
            "SET CNX",
            MessageId::SetOrderFileNotFoundText,
            {{"path", p.string()}});
        return;
    }

    try {
        // CNX attachment/state is owned by order subsystem in your architecture.
        orderstate::setOrder(A, p.string());
        cli::cmdout::print_prefixed_message(
            "SET CNX",
            MessageId::SetCnxAttachedText,
            {{"path", p.string()}});
    }
    catch (const std::exception& ex) {
        cli::cmdout::print_prefixed_message(
            "SET CNX",
            MessageId::SetCnxFailedText,
            {{"detail", ex.what()}});
    }
}
