// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-169
// owner: member.derald
// status: supported
#pragma once

// FIELD SPECS FOR A REWRITE (AIF-169, 2026-11-29).
//
// A verb that builds a NEW table shaped like an open one -- COPY TO ... AS,
// and SORT TO since SORT learned to keep its source's format -- needs the same
// FieldSpec list: types the target flavor supports, memo width, the NULL
// declaration where the target can carry it, the x64 descriptor-name fallback
// and the free-table 10-byte name policy with its collision refusal. This code
// lived in cmd_copy.cpp; it moved here unchanged so SORT does not grow a second
// copy of the rules. `verb` only names the command in warnings and errors
// ("COPY TO AS" reproduces COPY's exact text). `fields1` selects and orders
// the source fields (1-based); empty means every field in order.

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"
#include "textio.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

namespace xbase::rewrite_specs {

using Flavor = xbase::dbf_create::Flavor;
using FieldSpec = xbase::dbf_create::FieldSpec;

inline constexpr std::size_t FREE_TABLE_FIELD_TOKEN_BYTES = 10;

inline std::string free_table_descriptor_token(const std::string& name) {
    if (name.size() <= FREE_TABLE_FIELD_TOKEN_BYTES) return name;
    return name.substr(0, FREE_TABLE_FIELD_TOKEN_BYTES);
}

inline std::string field_token_key(std::string s) {
    s = textio::trim(std::move(s));
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c){ return static_cast<char>(std::toupper(c)); });
    return s;
}

inline bool is_free_table_target(Flavor flavor) noexcept {
    return flavor == Flavor::MSDOS ||
           flavor == Flavor::FOX26 ||
           flavor == Flavor::VFP;
}

inline bool apply_free_table_name_policy(const std::string& verb,
                                         Flavor flavor,
                                         std::vector<FieldSpec>& specs,
                                         std::vector<std::string>& warnings,
                                         std::string& err) {
    if (!is_free_table_target(flavor)) return true;

    struct SeenName {
        std::string key;
        std::string original;
        std::string token;
        std::size_t index = 0;
    };

    std::vector<SeenName> seen;

    for (std::size_t i = 0; i < specs.size(); ++i) {
        const std::string original = specs[i].name;
        const std::string token = free_table_descriptor_token(original);
        const std::string key = field_token_key(token);

        if (original.size() > FREE_TABLE_FIELD_TOKEN_BYTES) {
            warnings.push_back(
                verb + " " + xbase::dbf_create::flavor_name(flavor) +
                " WARNING: field name '" + original +
                "' exceeds free-table descriptor length 10; stored descriptor name will be '" +
                token + "'.");
        }

        for (const auto& s : seen) {
            if (s.key == key) {
                err = verb + " " + xbase::dbf_create::flavor_name(flavor) +
                      ": field name collision after 10-byte descriptor mapping: '" +
                      original + "' and earlier field '" + s.original +
                      "' both map to '" + token +
                      "'. Target free tables have no x64 metadata authority; "
                      "copy AS X64 VECTOR or rename fields first.";
                return false;
            }
        }

        specs[i].name = token;
        seen.push_back(SeenName{key, original, token, i});
    }

    return true;
}

inline void apply_x64_descriptor_name_policy(const std::string& verb,
                                             Flavor flavor,
                                             std::vector<FieldSpec>& specs,
                                             std::vector<std::string>& warnings) {
    if (flavor != Flavor::X64) return;

    std::vector<std::string> names;
    names.reserve(specs.size());
    for (const auto& s : specs) names.push_back(s.name);

    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);

    for (std::size_t i = 0; i < specs.size(); ++i) {
        specs[i].descriptor_name = plans[i].descriptor_name;

        const bool metadata_fits = xbase::x64_field_name_fits(plans[i].logical_name.size());

        if (!metadata_fits) {
            std::string msg =
                verb + " X64 WARNING: field name '" + plans[i].logical_name +
                "' exceeds current x64 logical field-name length " +
                std::to_string(xbase::X64_FIELD_NAME_LENGTH) +
                "; it will not be stored as an authoritative x64 metadata name; "
                "descriptor fallback token is '" + plans[i].descriptor_name + "'";

            if (plans[i].mangled) {
                msg += "; token was mangled to avoid a fallback collision";
            }
            if (plans[i].sanitized) {
                msg += "; token was normalized for DBF descriptor safety";
            }
            msg += ".";
            warnings.push_back(std::move(msg));
            continue;
        }

        if (plans[i].truncated || plans[i].mangled || plans[i].sanitized) {
            std::string msg =
                verb + " X64 WARNING: field name '" + plans[i].logical_name +
                "' uses DBF/VFP descriptor fallback token '" +
                plans[i].descriptor_name +
                "'; authoritative x64 metadata name is preserved";

            if (plans[i].mangled) {
                msg += "; token was mangled to avoid a fallback collision";
            }
            if (plans[i].sanitized) {
                msg += "; token was normalized for DBF descriptor safety";
            }
            msg += ".";
            warnings.push_back(std::move(msg));
        }
    }
}

inline bool build_field_specs(const std::string& verb,
                              const xbase::DbArea& src,
                              const std::vector<int>& fields1,
                              Flavor flavor,
                              std::vector<FieldSpec>& out,
                              std::vector<std::string>& warnings,
                              std::string& err) {
    out.clear();
    warnings.clear();
    std::vector<int> want = fields1;
    if (want.empty()) {
        for (int i = 1; i <= static_cast<int>(src.fields().size()); ++i) want.push_back(i);
    }
    for (const int f1 : want) {
        if (f1 < 1 || static_cast<std::size_t>(f1) > src.fields().size()) {
            err = verb + ": field " + std::to_string(f1) + " is out of range.";
            return false;
        }
        const auto& fd = src.fields()[static_cast<std::size_t>(f1 - 1)];
        const char T = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));

        if (!xbase::dbf_create::supports_type_now(T, flavor)) {
            err = verb + ": field type '" + std::string(1, T) +
                  "' is not implemented for target flavor " + xbase::dbf_create::flavor_name(flavor) + ".";
            return false;
        }

        FieldSpec fs;
        fs.name = fd.name;
        fs.type = T;
        fs.dec  = fd.decimals;
        fs.len  = fd.length;

        // Preserve CREATE semantics for memo width.
        if (T == 'M') {
            // VFP: 4-byte binary pointer; dBASE / Fox 2.x: 10 ASCII digits
            // (AIF-070 W0).
            fs.len = (flavor == Flavor::X64) ? 8 : (flavor == Flavor::VFP) ? 4 : 10;
            fs.dec = 0;
        }

        // AIF-169 P2: a field declared NULL stays declared NULL in a target
        // that can say so (VFP `_NullFlags`, the x64 null bitmap). An x32
        // target cannot; logical_copy_to_as() refuses that copy when a NULL
        // cell would be lost, before anything is written.
        fs.nullable = (flavor == Flavor::VFP || flavor == Flavor::X64) &&
                      src.fieldIsNullable(f1);

        out.push_back(fs);
    }

    if (out.empty()) {
        err = verb + ": source table has no fields.";
        return false;
    }

    apply_x64_descriptor_name_policy(verb, flavor, out, warnings);

    if (!apply_free_table_name_policy(verb, flavor, out, warnings, err)) {
        return false;
    }

    return true;
}

} // namespace xbase::rewrite_specs
