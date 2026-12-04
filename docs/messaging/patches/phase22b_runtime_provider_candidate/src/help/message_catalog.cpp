// ============================================================================
// File: src/help/message_catalog.cpp
// Purpose: Runtime Messaging catalog provider boundary.
// Phase: MSG-022B candidate; apply only via guarded Phase 22C.
// ============================================================================

#include "message_catalog.hpp"

#include "helpdata_messages.hpp"

#include <filesystem>

namespace dottalk::helpdata {
namespace {

std::string repo_relative_active_dbf_dir()
{
    return "dottalkpp/data/messaging";
}

std::string repo_relative_active_indexes_dir()
{
    return "dottalkpp/data/indexes/messaging";
}

std::string repo_relative_active_lmdb_dir()
{
    return "dottalkpp/data/lmdb/messaging";
}

std::string apply_vars(std::string out,
                       const std::unordered_map<std::string, std::string>& vars)
{
    for (const auto& kv : vars) {
        const std::string needle = "{" + kv.first + "}";
        std::string::size_type pos = 0;
        while ((pos = out.find(needle, pos)) != std::string::npos) {
            out.replace(pos, needle.size(), kv.second);
            pos += kv.second.size();
        }
    }
    return out;
}

} // namespace

MessageCatalogStatus active_message_catalog_status()
{
    MessageCatalogStatus status;
    status.mode = MessageCatalogMode::CompiledFallback;
    status.active_dbf_dir = repo_relative_active_dbf_dir();
    status.active_indexes_dir = repo_relative_active_indexes_dir();
    status.active_lmdb_dir = repo_relative_active_lmdb_dir();

    // Phase 22C first integration target:
    // prove active artifact presence without replacing compiled fallback.
    const std::filesystem::path dbf_dir(status.active_dbf_dir);
    const bool messages = std::filesystem::exists(dbf_dir / "SYSTEM_MESSAGES.dbf");
    const bool text_dbf = std::filesystem::exists(dbf_dir / "SYSTEM_MESSAGE_TEXT.dbf");
    const bool text_dtx = std::filesystem::exists(dbf_dir / "SYSTEM_MESSAGE_TEXT.dtx");

    status.active_catalog_present = messages && text_dbf && text_dtx;
    status.active_catalog_loaded = false;
    status.message_count = static_cast<int>(all_messages().size());
    status.text_row_count = 0;
    status.detail = status.active_catalog_present
        ? "active Messaging DBF artifacts present; compiled fallback still active"
        : "active Messaging DBF artifacts not found; compiled fallback active";
    return status;
}

std::string format_message_catalog(const std::string& /*locale*/,
                                   const std::string& symbol,
                                   const std::unordered_map<std::string, std::string>& vars)
{
    // Candidate Phase 22C behavior:
    // compiled/static fallback first; active DBF row loading is Phase 22D after
    // the runtime DBF read API is selected and smoke-tested.
    const MessageDef* message = find_message_by_key(symbol);
    if (!message || !message->text) {
        return {};
    }
    return apply_vars(message->text, vars);
}

} // namespace dottalk::helpdata
