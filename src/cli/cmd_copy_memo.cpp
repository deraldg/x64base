// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the COPY MEMO body, called by cmd_COPY; its usage contract is COPY's (cmd_copy.cpp)
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental

// COPY MEMO <field> TO <file> [RAW] [OVERWRITE]   (current record)
//
// Owner ruling G-d, 2026-12-04; design in
// docs/maintenance/GENERAL_FIELD_FPT_READS_SCOPING_V1.md section 8b.
// FoxPro/VFP tables with an .fpt only, this step:
//   M  -> the memo bytes as stored
//   G  -> the file inside the OLE object: PBrush -> BMP, Package -> the
//         original file; any other class refuses and names it
//   RAW -> the stored block exactly (G, P or M)
// Refuses an existing target unless OVERWRITE, as COPY FILE does. Writes the
// target only; never the table or the .fpt.

#include "cli/cmd_copy_memo.hpp"

#include "cli/command_output.hpp"
#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/fpt_reader.hpp"
#include "xbase/ole_unwrap.hpp"
#include "xbase_field_getters.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

std::string up(std::string s) {
    for (auto& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

void say(const std::string& detail) {
    ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopyDetailText,
                                 {{"detail", "COPY MEMO: " + detail}});
}

} // namespace

namespace cli {

void copy_memo(xbase::DbArea& a, const std::vector<std::string>& tok, bool overwrite)
{
    // tok = MEMO <field> TO <file> [RAW]
    bool raw = false;
    std::vector<std::string> t;
    for (const auto& s : tok) {
        if (up(s) == "RAW") raw = true;
        else t.push_back(s);
    }
    if (t.size() != 4 || up(t[2]) != "TO") {
        say("usage: COPY MEMO <field> TO <file> [RAW] [OVERWRITE]");
        return;
    }
    if (!a.isOpen()) { say("no table is open"); return; }
    if (a.recno64() == 0 || a.recno64() > a.recCount64()) {
        say("no current record");
        return;
    }
    if (a.versionByte() == xbase::DBF_VERSION_64) {
        say("x64 tables are not supported yet; this reads FoxPro/VFP .fpt memos");
        return;
    }

    const int idx0 = xfg::resolve_field_index_std(a, t[1]);
    if (idx0 < 0) { say("unknown field '" + t[1] + "'"); return; }
    const auto& f = a.fields().at(static_cast<std::size_t>(idx0));
    const char type = char(std::toupper(static_cast<unsigned char>(f.type)));
    if (type != 'M' && type != 'G' && type != 'P') {
        say("field '" + f.name + "' is not a memo, General or Picture field");
        return;
    }
    if (type == 'P' && !raw) {
        say("Picture fields copy only with RAW");
        return;
    }
    if (a.memoKind() != xbase::DbArea::MemoKind::FPT) {
        say("no FoxPro/VFP .fpt memo file beside the table");
        return;
    }

    const auto r = xbase::fpt::read_memo(a.memoPath(), type, f.length, a.get(idx0 + 1));
    if (r.status == xbase::fpt::ReadStatus::Error) { say("refused: " + r.error); return; }
    if (r.status == xbase::fpt::ReadStatus::Null) {
        say("field '" + f.name + "' is empty in this record; nothing written");
        return;
    }

    std::string out = r.bytes;
    std::string what = raw ? "stored block" : (type == 'M' ? "memo text" : "");
    if (type == 'G' && !raw) {
        const auto u = xbase::ole::unwrap_general(r.bytes);
        if (!u.ok) { say("refused: " + u.error); return; }
        out = u.bytes;
        what = u.kind + " from " + u.class_name +
               (u.file_name.empty() ? std::string() : " (" + u.file_name + ")");
    }

    const std::filesystem::path dst = t[3];
    std::error_code ec;
    if (std::filesystem::exists(dst, ec) && !overwrite) {
        say("destination exists (use OVERWRITE): " + dst.string());
        return;
    }
    if (dst.has_parent_path()) std::filesystem::create_directories(dst.parent_path(), ec);
    std::ofstream o(dst, std::ios::binary | std::ios::trunc);
    o.write(out.data(), static_cast<std::streamsize>(out.size()));
    o.close();
    if (!o) { say("could not write " + dst.string()); return; }
    say("wrote " + std::to_string(out.size()) + " bytes, " + what + ", to " + dst.string());
}

} // namespace cli
