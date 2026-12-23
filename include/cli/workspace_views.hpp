// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the views of each workspace: named SELECT texts, held in memory, read by SQLSEL
// project: project.x64base.runtime
// lane: AIF-120
// owner: member.derald
// status: experimental
#pragma once

#include <cctype>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// DQ-0263 (owner 2026-12-22 PT, choices V-a..V-i in
// docs/maintenance/WORKSPACE_VIEWS_SCOPING_V1.md). A view is a SELECT saved
// under a name. It holds no rows. It belongs to ONE workspace, as a relation
// does, and is keyed the same way: by the workspace handle.
//
// Header-only, so SQLsel's CLI adapter needs no new source in any build list.
namespace cli::views {

struct View {
    std::string name;   // as typed; compared without regard to case
    std::string text;   // the SELECT, one line, no trailing ';'
};

inline std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

namespace detail {
inline std::unordered_map<std::uint64_t, std::vector<View>>& stores() {
    static std::unordered_map<std::uint64_t, std::vector<View>> s;
    return s;
}
} // namespace detail

// The workspace's views in the order they were added.
inline const std::vector<View>& list(std::uint64_t ws) {
    static const std::vector<View> none;
    const auto it = detail::stores().find(ws);
    return it == detail::stores().end() ? none : it->second;
}

inline const View* find(std::uint64_t ws, const std::string& name) {
    const std::string want = upper(name);
    for (const View& v : list(ws)) if (upper(v.name) == want) return &v;
    return nullptr;
}

// False when the workspace already has a view of that name.
inline bool add(std::uint64_t ws, View view) {
    if (find(ws, view.name)) return false;
    detail::stores()[ws].push_back(std::move(view));
    return true;
}

inline bool drop(std::uint64_t ws, const std::string& name) {
    const auto it = detail::stores().find(ws);
    if (it == detail::stores().end()) return false;
    const std::string want = upper(name);
    auto& views = it->second;
    for (auto v = views.begin(); v != views.end(); ++v)
        if (upper(v->name) == want) { views.erase(v); return true; }
    return false;
}

// Reads "<name> AS SELECT ...", the text after VIEW ADD and after VIEW in a
// workspace file, so both apply the same rules. On false, `why` is the reason.
// Defined in src/cli/cmd_view.cpp.
bool parse(const std::string& body, View& view, std::string& why);

inline void clear(std::uint64_t ws) { detail::stores().erase(ws); }
inline void clear_all() { detail::stores().clear(); }

} // namespace cli::views
