// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "browse_format.hpp"
#include "xbase.hpp"
#include "cli/memo_display.hpp"   // x64_blob_marker (DQ-0084 B-i)
#include "cli/text_cells.hpp"
#include "cli/text_show.hpp"   // DQ-0243

#include <sstream>
#include <string>

namespace dottalk::browse::format {

static std::string pad(std::string s, size_t width, bool right_align){
    return cli::cells::fit(std::move(s), static_cast<int>(width), right_align);
}

std::string tuple_pretty(::xbase::DbArea& db){
    const auto& defs = db.fields();
    std::ostringstream line; line << "; TUPLE: ";
    for (size_t i = 0; i < defs.size(); ++i){
        const auto& f = defs[i];
        std::string v = cli::shown_field(db, (int)i + 1, db.get((int)i + 1));   // DQ-0243
        if (!v.empty() && (v == "<NULL>" || v == "(null)")) v.clear();
        (void)cli_memo::x64_blob_marker(db, (int)i + 1, v, v);   // a BLOB shows its size, never its id

        size_t width = 10; bool right = false;
        switch (f.type){
            case 'C': width = f.length > 0 ? (size_t)f.length : cli::cells::width(v); right = false; break;
            case 'N':
            case 'F': width = f.length > 0 ? (size_t)f.length : (v.empty() ? 1 : cli::cells::width(v)); right = true; break;
            case 'D': width = f.length > 0 ? (size_t)f.length : 8; right = true; break;
            case 'L': width = 1; right = true; if (!v.empty()) v = v.substr(0,1); break;
            case 'W': width = 23; right = false; break;   // "<blob N bytes>"
            case 'M':
            default:  width = f.length > 0 ? (size_t)f.length : 10; right = false; break;
        }

        line << pad(v, width, right);
        if (i + 1 < defs.size()) line << " | ";
    }
    return line.str();
}

std::string tuple_raw(::xbase::DbArea& db){
    const auto& defs = db.fields();
    std::ostringstream line;
    for (size_t i = 0; i < defs.size(); ++i) line << cli::shown_field(db, (int)i + 1, db.get((int)i + 1));
    return line.str();
}

} // namespace dottalk::browse::format
