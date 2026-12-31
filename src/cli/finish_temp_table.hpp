// Finish the temporary DBF before any backup or replacement is attempted.
#pragma once

#include <filesystem>

namespace cli {

template<class Output>
bool finish_temp_table(Output& out, const std::filesystem::path& temp) {
    out.flush();
    const bool flushed = static_cast<bool>(out);
    out.close();
    if (flushed && out) return true;

    std::error_code ec;
    std::filesystem::remove(temp, ec);
    return false;
}

enum class PairCloseResult { Ok, DbfFailed, DtxFailed, BothFailed };

// Both outputs have been flushed. Always release both before cleanup or rename.
template<class Output, class Memo>
PairCloseResult close_flushed_pair(Output& out, Memo& memo,
                                   const std::filesystem::path& dbf,
                                   const std::filesystem::path& dtx) {
    out.close();
    const bool dbf_ok = static_cast<bool>(out);
    const bool dtx_ok = memo.close_after_flush();
    if (dbf_ok && dtx_ok) return PairCloseResult::Ok;

    std::error_code ec;
    std::filesystem::remove(dbf, ec);
    std::filesystem::remove(dtx, ec);
    if (dbf_ok) return PairCloseResult::DtxFailed;
    return dtx_ok ? PairCloseResult::DbfFailed : PairCloseResult::BothFailed;
}

} // namespace cli
