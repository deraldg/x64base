// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the import report of rounded datetimes (DQ-0250 step 4, ruling MS-c)
// project: project.x64base.runtime
// lane: AIF-211
// owner: member.derald
// status: supported
//
// A T field holds milliseconds. SQL warns 01S07 when it rounds a finer value;
// IMPORT and IMPORTSQL count them and say so once per field after the load.

#pragma once

#include "xbase/field_codec.hpp"

#include <cstddef>
#include <map>
#include <string>

namespace dottalk::importing {

class RoundedDatetimes {
public:
    // `value` is the text about to be stored in T field `field0`.
    void look(std::size_t field0, const std::string& value) {
        if (value.find('.') == std::string::npos) return;   // most values
        std::string stored;
        bool rounded = false;
        if (xbase::fieldcodec::normalize_datetime_text(value, stored, &rounded) && rounded) ++count_[field0];
    }

    // One line per field: `name_of(field0)` names it.
    template <typename NameOf, typename Line>
    void report(NameOf name_of, Line line) const {
        for (const auto& [field0, n] : count_)
            line("IMPORT: " + std::to_string(n) + " value(s) rounded to the nearest millisecond in " +
                 std::string(name_of(field0)));
    }

private:
    std::map<std::size_t, std::size_t> count_;
};

} // namespace dottalk::importing
