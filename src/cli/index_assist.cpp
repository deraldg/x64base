// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the shared index probe (one copy of the tag gate, key walks and C-key rule)
// project: project.x64base.runtime
// lane: rushmore_style_selection
// owner: member.derald
// status: experimental
//
// Index-assisted selection step S1: see include/cli/index_assist.hpp. The
// technique follows Rushmore (Fox Software, FoxPro 2.0; later Microsoft).
// Moved verbatim from sqlsel_statement.cpp (plan_where_seek_terms,
// read_source_by_keys, c_tag_holds_leading_space, restore_index_tag), and in
// DQ-0209 the RelTalk hop's character-key walk (set_relations.cpp).

#include "cli/index_assist.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace cli::index_assist {

std::string number_key_text(double v) {
    if (!std::isfinite(v) || std::fabs(v) >= 1e15) return {};
    char buf[64];
    for (int decimals = 0; decimals <= 15; ++decimals) {
        std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
        if (std::strtod(buf, nullptr) == v) {
            std::string t = buf;
            if (t == "-0") t = "0";
            return t;
        }
    }
    return {};
}

} // namespace cli::index_assist

#if DOTTALK_HAS_XINDEX

#include <algorithm>
#include <utility>

#include "textio.hpp"
#include "xbase.hpp"
#include "xindex/attach.hpp"
#include "xindex/index_manager.hpp"
#include "cdx/cdx_meta.hpp"        // DELETED_ROWS_KEYED (step 4c)
#ifndef SQLSEL_CORE_ONLY
#include "cli/index_upkeep.hpp"
#endif

namespace cli::index_assist {

namespace {
std::string up(std::string s) { return textio::up(std::move(s)); }
} // namespace

xindex::IndexManager* self_maintaining_cdx(xbase::DbArea& area, std::vector<std::string>* tags) noexcept {
    try {
        xindex::IndexManager* im = xindex::manager_if_attached(area);
        if (!im || !im->isCdx() || !im->maintainsIncrementally()) return nullptr;
        if (tags) *tags = im->listTags();
        return im;
    } catch (...) {
        return nullptr;
    }
}

bool holds_deleted_rows(const xindex::IndexManager& im) noexcept {
    try {
        const std::string& container = im.containerPath();
        if (container.empty()) return false;
        const auto meta = xindex::cdxmeta::read_meta(container);
        return meta.has_value() && meta->deleted_rows_keyed;
    } catch (...) {
        return false;
    }
}

bool use_tag_for_field(xindex::IndexManager& im, const std::string& tag, int field1) {
    return im.setTag(tag) && im.activeTagMatchesField(field1);
}

bool append_equal_key(xindex::IndexManager& im, const std::string& key_text,
                      std::vector<std::uint64_t>& out) {
    const xindex::Key key = im.buildActiveTagBaseKeyFromString(key_text);
    if (key.empty()) return false;
    auto cursor = im.seek(key);
    if (!cursor) return false;
    xindex::Key landed;
    xindex::RecNo rec = 0;
    bool found = cursor->first(landed, rec);
    while (found && landed == key) {
        if (rec >= 1) out.push_back(static_cast<std::uint64_t>(rec));
        found = cursor->next(landed, rec);
    }
    return true;
}

RangeWalk append_key_range(xindex::IndexManager& im,
                           const std::string* lo, const std::string* hi,
                           std::size_t limit, std::vector<std::uint64_t>& out) {
    xindex::Key low, high;
    if (lo) low = im.buildActiveTagBaseKeyFromString(*lo);
    if (hi) high = im.buildActiveTagBaseKeyFromString(*hi);
    if ((lo && low.empty()) || (hi && high.empty())) return RangeWalk::Unusable;
    auto cursor = im.scan(low, high);
    if (!cursor) return RangeWalk::Unusable;
    xindex::Key landed;
    xindex::RecNo rec = 0;
    bool found = cursor->first(landed, rec);
    while (found) {
        if (rec >= 1) out.push_back(static_cast<std::uint64_t>(rec));
        if (out.size() > limit) return RangeWalk::TooMany;
        found = cursor->next(landed, rec);
    }
    return RangeWalk::Ok;
}

RangeWalk append_char_key_trimmed(xindex::IndexManager& im, const std::string& needle,
                                  std::size_t field_len, std::size_t step_cap,
                                  std::vector<std::uint64_t>& out) {
    const xindex::Key key = im.buildActiveTagBaseKeyFromString(needle);
    if (key.empty() || key.size() < field_len) return RangeWalk::Unusable;
    const std::size_t prefix = key.size() - field_len;   // the NULL class byte, when the field carries it
    const std::size_t n = prefix + std::min(needle.size(), field_len);
    const xindex::Key lo(key.begin(), key.begin() + static_cast<std::ptrdiff_t>(n));
    auto cursor = im.seek(lo);
    if (!cursor) return RangeWalk::Unusable;
    xindex::Key landed;
    xindex::RecNo rec = 0;
    std::size_t stepped = 0;
    bool found = cursor->first(landed, rec);
    while (found && landed.size() == key.size() &&
           std::equal(lo.begin(), lo.end(), landed.begin())) {
        bool tail_blank = true;
        for (std::size_t i = n; i < landed.size(); ++i) {
            if (!textio::is_space(static_cast<unsigned char>(landed[i]))) { tail_blank = false; break; }
        }
        if (tail_blank) {
            out.push_back(static_cast<std::uint64_t>(rec));
        } else if (static_cast<unsigned char>(landed[n]) > 0x20) {
            break;                                         // no whitespace-only tail past here
        } else if (++stepped > step_cap) {
            return RangeWalk::TooMany;                     // too many near misses
        }
        found = cursor->next(landed, rec);
    }
    return RangeWalk::Ok;
}

void sort_unique(std::vector<std::uint64_t>& v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
}

bool c_tag_holds_leading_space(xindex::IndexManager* im, std::size_t len) {
    const auto any_key = [&](const std::string& lo_raw, const std::string& hi_raw) -> bool {
        const xindex::Key low = im->buildActiveTagBaseKeyFromString(lo_raw);
        const xindex::Key high = im->buildActiveTagBaseKeyFromString(hi_raw);
        if (low.empty() || high.empty() || high < low) return false;
        auto cursor = im->scan(low, high);
        if (!cursor) return true;   // cannot tell: treat as present
        xindex::Key landed;
        xindex::RecNo rec = 0;
        return cursor->first(landed, rec);
    };
    if (len == 0) return true;
    if (any_key(std::string(len, '\0'), std::string(len - 1, ' ') + "\x1f")) return true;
    if (len >= 2 && any_key(std::string(len - 1, ' ') + "!", " " + std::string(len - 1, '\xff')))
        return true;
    return false;
}

void restore_tag(xbase::DbArea& area, xindex::IndexManager& im, const std::string& saved_tag) noexcept {
#ifndef SQLSEL_CORE_ONLY
    try {
        if (!saved_tag.empty()) {
            if (up(saved_tag) != up(im.activeTag())) (void)im.setTag(saved_tag);
        } else if (!im.activeTag().empty()) {
            const std::string container = im.containerPath();
            std::string reopen_err;
            if (!im.openCdx(container, std::string(), &reopen_err))
                (void)cli::index_upkeep::attach_for_upkeep(area);
        }
    } catch (...) {}
#else
    (void)area;
    if (!saved_tag.empty()) {
        try { if (up(saved_tag) != up(im.activeTag())) (void)im.setTag(saved_tag); } catch (...) {}
    }
#endif
}

} // namespace cli::index_assist

#endif // DOTTALK_HAS_XINDEX
