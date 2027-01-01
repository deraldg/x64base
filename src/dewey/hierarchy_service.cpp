// @dottalk.file v1
// subsystem: dewey
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/append_fence.hpp"
#include "hierarchy_service.hpp"

#include "xbase_cli.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr int kSegWidth = 3;
constexpr int kSegStep  = 10;

std::string trim_copy(const std::string& s)
{
    std::size_t b = 0;
    std::size_t e = s.size();

    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;

    return s.substr(b, e - b);
}

std::string upper_copy(std::string s)
{
    for (char& ch : s)
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

int find_field(const xbase::DbArea& area, const std::string& name)
{
    const auto& fields = area.fields();
    const std::string want = upper_copy(name);

    for (std::size_t i = 0; i < fields.size(); ++i)
    {
        if (upper_copy(fields[i].name) == want)
            return static_cast<int>(i + 1); // 1-based
    }

    return 0;
}

std::string field_get(xbase::DbArea& area, int fld)
{
    if (fld <= 0) return "";
    return trim_copy(area.get(fld));
}

// EVERY RETURN HERE WAS DISCARDED BY EVERY CALLER UNTIL 2026-09-09, and that
// was survivable only because these writes COULD NOT FAIL for a policy reason:
// area.replaceFieldStored() is the engine primitive and asks no constraint
// gate. Routing this file to the funnel makes a write REFUSABLE, and a
// refusable write whose result is dropped is worse than an ungated one -- the
// record keeps its other fields and silently loses the refused one, which for
// a hierarchy means a node with no path_key or no node_id.
//
// So [[nodiscard]] lands FIRST and the compiler names all seventeen sites.
// Making the failure visible is not a tidy-up that accompanies the gate; it is
// the precondition for the gate being an improvement at all.
[[nodiscard]] bool field_set(xbase::DbArea& area, int fld, const std::string& value)
{
    if (fld <= 0) return false;
    return area.replaceFieldStored(fld, value);
}

// field_set_bool() was REMOVED here, not left unused. Its only three callers
// wrote the `active` flag, and those are now rows built by gate_row(), which
// carries {f.active, in.active ? "T" : "F"} as an ordinary pair -- the same
// two characters it always produced. An unused function in an anonymous
// namespace is a warning, and in a -Werror build it is a broken build.

// ASK THE GATE ABOUT EVERY FIELD OF A ROW BEFORE WRITING ANY OF THEM.
//
// This file writes ROWS -- create_root, add_child and insert_between each set
// up to seven fields under one appendBlank() and one writeCurrent(). Routing
// those through the single-field funnel would be a REGRESSION and the funnel's
// own header says why: N locks instead of one, N physical writes, N index
// snapshot pairs, and -- worse -- NOT ATOMIC, because a refusal on the third
// field leaves the first two already on disk. xbase::cli::gateFieldWrites()
// exists for exactly this caller shape: one definition of "may this field be
// written", two legitimate write strategies.
//
// Fields the schema does not carry (fld <= 0) are dropped before asking, the
// same test field_set() makes, so the gate is never asked about slot 0.
//
// THE GATE IS ASKED BEFORE appendBlank(), not after, matching cmd_sql_insert.
// It answers a question about the SCHEMA -- may this field be written -- and
// not about the row, so it needs no record to exist. A row that names a
// declared PRIMARY field is refused here, which is the policy working: the key
// is the generator's to mint, not a caller's to supply.
bool gate_row(const xbase::DbArea& area,
              const std::vector<std::pair<int, std::string>>& writes)
{
    std::vector<std::pair<int, std::string>> live;
    live.reserve(writes.size());
    for (const auto& w : writes)
    {
        if (w.first <= 0) continue;
        const auto& field = area.fields()[w.first - 1];
        const auto extra = field.type == 'N' && field.decimals ? field.decimals + 1 : 0;
        if (w.second.size() + extra > field.length)
        {
            const auto name = upper_copy(field.name);
            if (name == "NAME" || name == "SORT_HINT")
                throw std::invalid_argument(std::string(name == "NAME" ? "NAME" : "SORT") +
                    " exceeds " + name + " field width " + std::to_string(field.length));
            if (field.type == 'C') return false;
        }
        live.push_back(w);
    }
    if (live.empty()) return true;
    return xbase::cli::gateFieldWrites(area, live);
}

// Write a row that gate_row() has already cleared. Kept beside it so the two
// are read together: nothing calls this without the gate above it.
bool write_row(xbase::DbArea& area,
               const std::vector<std::pair<int, std::string>>& writes)
{
    for (const auto& w : writes)
        if (w.first > 0 && !field_set(area, w.first, w.second)) return false;
    return true;
}

std::vector<std::string> split_path(const std::string& path)
{
    std::vector<std::string> out;
    std::string cur;

    for (char ch : path)
    {
        if (ch == '.')
        {
            out.push_back(cur);
            cur.clear();
        }
        else
        {
            cur.push_back(ch);
        }
    }

    if (!cur.empty() || !path.empty())
        out.push_back(cur);

    return out;
}

std::string parent_path(const std::string& path)
{
    const std::size_t pos = path.rfind('.');
    if (pos == std::string::npos) return "";
    return path.substr(0, pos);
}

std::string last_segment(const std::string& path)
{
    const std::size_t pos = path.rfind('.');
    if (pos == std::string::npos) return path;
    return path.substr(pos + 1);
}

bool starts_with_path(const std::string& path, const std::string& root)
{
    if (path == root) return true;
    if (path.size() <= root.size()) return false;
    if (path.compare(0, root.size(), root) != 0) return false;
    return path[root.size()] == '.';
}

std::string format_segment(int n)
{
    std::ostringstream oss;
    oss.width(kSegWidth);
    oss.fill('0');
    oss << n;
    return oss.str();
}

std::string join_path(const std::string& parent, const std::string& seg)
{
    if (parent.empty()) return seg;
    return parent + "." + seg;
}

int parse_int_safe(const std::string& s, int fallback = 0)
{
    try
    {
        if (s.empty()) return fallback;
        return std::stoi(s);
    }
    catch (...)
    {
        return fallback;
    }
}

bool choose_gap(int left_seg, int right_seg, int& mid_out)
{
    if (right_seg - left_seg <= 1) return false;

    mid_out = left_seg + ((right_seg - left_seg) / 2);

    if (mid_out <= left_seg || mid_out >= right_seg)
        return false;

    return true;
}

bool node_sort_less(const HierNode& a, const HierNode& b)
{
    if (a.sort_hint != b.sort_hint) return a.sort_hint < b.sort_hint;
    if (a.name != b.name) return a.name < b.name;
    return a.node_id < b.node_id;
}

struct FieldMap
{
    int node_id   = 0;
    int parent_id = 0;
    int path_key  = 0;
    int name      = 0;
    int type      = 0;
    int sort_hint = 0;
    int active    = 0;
};

FieldMap get_fields(const xbase::DbArea& area)
{
    FieldMap f;
    f.node_id   = find_field(area, "NODE_ID");
    f.parent_id = find_field(area, "PARENT_ID");
    f.path_key  = find_field(area, "PATH_KEY");
    f.name      = find_field(area, "NAME");
    f.type      = find_field(area, "TYPE");
    f.sort_hint = find_field(area, "SORT_HINT");
    f.active    = find_field(area, "ACTIVE");
    return f;
}

void require_core_fields(const FieldMap& f)
{
    if (f.node_id <= 0 || f.parent_id <= 0 || f.path_key <= 0)
        throw std::runtime_error("HierarchyService: required fields NODE_ID / PARENT_ID / PATH_KEY not found");
}

void read_node(xbase::DbArea& area, const FieldMap& f, HierNode& out)
{

    out.recno      = area.recno64();
    out.node_id    = field_get(area, f.node_id);
    out.parent_id  = field_get(area, f.parent_id);
    out.path_key   = field_get(area, f.path_key);
    out.name       = field_get(area, f.name);
    out.type       = field_get(area, f.type);
    out.sort_hint  = parse_int_safe(field_get(area, f.sort_hint), 0);

    const std::string active = upper_copy(field_get(area, f.active));
    out.active = !(active == "F" || active == "N" || active == "0");
}

// USE caches the row count. Another writer can append before we own the
// table, so refresh inside the fence, before any validation or ID/path scan.
// adoptGrownRecordCount returns false for an unchanged count too.
struct HierarchyWriteFence
{
    cli::fence::TableFence lock;
    const bool ready;

    explicit HierarchyWriteFence(xbase::DbArea& area) : lock(area), ready(lock.ready)
    {
        if (ready) (void)area.adoptGrownRecordCount();
    }
};

// skip(1) leaves the cursor on the last record when it returns false.
// Visit each physical record at most once, regardless of SET DELETED. A
// failed read must not turn a partial scan into a successful missing-ID test.
template<class Visit>
void scan_nodes(xbase::DbArea& area, Visit visit)
{
    const auto count = area.recCount64();
    for (uint64_t i = 0; i < count; ++i)
    {
        if (!area.gotoRec64(i + 1))
            throw std::runtime_error("HIER: cannot read record " + std::to_string(i + 1));
        if (!area.isDeleted() && !visit()) break;
    }
}

bool load_node_by_id(xbase::DbArea& area, const FieldMap& f, const std::string& node_id, HierNode& out)
{
    bool found = false;
    scan_nodes(area, [&] {
        if (field_get(area, f.node_id) != node_id) return true;
        read_node(area, f, out);
        found = true;
        return false;
    });
    return found;
}

std::vector<HierNode> fetch_all_nodes(xbase::DbArea& area, const FieldMap& f)
{
    std::vector<HierNode> out;
    scan_nodes(area, [&] {
        out.emplace_back();
        read_node(area, f, out.back());
        return true;
    });
    return out;
}

std::vector<HierNode> fetch_roots_ordered(xbase::DbArea& area, const FieldMap& f)
{
    auto rows = fetch_all_nodes(area, f);
    std::vector<HierNode> out;

    for (const auto& row : rows)
    {
        if (row.parent_id.empty())
            out.push_back(row);
    }

    std::sort(out.begin(), out.end(), node_sort_less);
    return out;
}

std::vector<HierNode> fetch_children_ordered(xbase::DbArea& area, const FieldMap& f, const std::string& parent_id)
{
    auto rows = fetch_all_nodes(area, f);
    std::vector<HierNode> out;

    for (const auto& row : rows)
    {
        if (row.parent_id == parent_id)
            out.push_back(row);
    }

    std::sort(out.begin(), out.end(), node_sort_less);
    return out;
}

std::vector<HierNode> fetch_subtree_by_path(xbase::DbArea& area, const FieldMap& f, const std::string& root_path)
{
    auto rows = fetch_all_nodes(area, f);
    std::vector<HierNode> out;

    for (const auto& row : rows)
    {
        if (starts_with_path(row.path_key, root_path))
            out.push_back(row);
    }

    std::sort(out.begin(), out.end(),
        [](const HierNode& a, const HierNode& b) {
            return a.path_key < b.path_key;
        });

    return out;
}

int next_available_segment(const std::vector<HierNode>& siblings)
{
    std::set<int> used;

    for (const auto& row : siblings)
    {
        used.insert(parse_int_safe(last_segment(row.path_key), 0));
    }

    int n = kSegStep;
    while (used.find(n) != used.end())
        n += kSegStep;

    return n;
}

using PathEdit = std::pair<uint64_t, std::vector<std::pair<int, std::string>>>;

// Check every proposed path before changing a parent or a descendant.
bool apply_paths(xbase::DbArea& area, const std::vector<PathEdit>& edits)
{
    for (const auto& edit : edits)
        if (!gate_row(area, edit.second)) return false;
    for (const auto& [recno, writes] : edits)
        if (!area.gotoRec64(recno) || !write_row(area, writes) || !area.writeCurrent())
            return false;
    return true;
}

// Insert immediately after the left node. Use the original path order, not
// NAME or SORT_HINT, and never rescan a branch we just moved onto an old key.
bool insertion_path(xbase::DbArea& area, const FieldMap& f, const HierNode& left,
                    const HierNode& right, std::optional<int>& hint,
                    std::string& path, std::vector<PathEdit>& edits)
{
    const auto base = parent_path(left.path_key);
    if (parent_path(right.path_key) != base) return false;
    const auto rows = fetch_all_nodes(area, f);
    std::map<int, const HierNode*> siblings;
    for (const auto& row : rows)
    {
        if (row.parent_id != left.parent_id) continue;
        const int segment = parse_int_safe(last_segment(row.path_key));
        if (segment <= 0 || !siblings.emplace(segment, &row).second) return false;
    }
    const auto pos = siblings.find(parse_int_safe(last_segment(left.path_key)));
    if (pos == siblings.end() || pos->first >= parse_int_safe(last_segment(right.path_key)))
        return false;
    int mid = 0;
    auto next = pos;
    if (++next == siblings.end()) return false;
    if (!hint && f.sort_hint > 0)
    {
        // Use the immediate neighbour, which may be an earlier insertion.
        // If hints touch, shift only the occupied run. Gate every edit before
        // applying any of them, including a shift beyond the DBF field width.
        const int64_t lo = left.sort_hint;
        const int64_t hi = next->second->sort_hint;
        int64_t value = lo + std::max<int64_t>(1, (hi - lo) / 2);
        if (value > (std::numeric_limits<int>::max)()) return false;
        hint = static_cast<int>(value);
        for (auto it = next; it != siblings.end() && it->second->sort_hint <= value; ++it)
        {
            if (++value > (std::numeric_limits<int>::max)()) return false;
            edits.push_back({it->second->recno, {{f.sort_hint, std::to_string(value)}}});
        }
    }
    if (choose_gap(pos->first, next->first, mid))
    {
        path = join_path(base, format_segment(mid));
        return true;
    }

    // Map old prefixes to new prefixes from one immutable snapshot.
    std::map<std::string, std::string> replacement;
    const int step = base.empty() ? 100 : kSegStep;
    int segment = 0;
    for (const auto& [number, sibling] : siblings)
    {
        const auto& old_key = sibling->path_key;
        segment += step;
        replacement.emplace(old_key, join_path(base, format_segment(segment)));
        if (number == pos->first) path = join_path(base, format_segment(segment + step / 2));
    }
    if (path.size() > area.fields()[f.path_key - 1].length) return false;
    for (const auto& row : rows)
    {
        if (!base.empty() && !starts_with_path(row.path_key, base)) continue;
        const auto end = row.path_key.find('.', base.empty() ? 0 : base.size() + 1);
        const auto prefix = row.path_key.substr(0, end);
        const auto it = replacement.find(prefix);
        if (it == replacement.end() || it->second == prefix) continue;
        edits.push_back({row.recno, {{f.path_key, it->second + row.path_key.substr(prefix.size())}}});
    }
    return true;
}

bool would_create_cycle(xbase::DbArea& area, const FieldMap& f,
                        const std::string& moving_id,
                        const std::string& new_parent_id)
{
    if (moving_id == new_parent_id) return true;

    HierNode cur;
    if (!load_node_by_id(area, f, new_parent_id, cur)) return true;

    std::set<std::string> seen;

    while (!cur.parent_id.empty())
    {
        if (cur.node_id == moving_id) return true;
        if (!seen.insert(cur.node_id).second) return true;
        if (!load_node_by_id(area, f, cur.parent_id, cur)) return true;
    }

    return cur.node_id == moving_id;
}

} // namespace

HierarchyService::HierarchyService(xbase::DbArea& area)
    : _area(area)
{
    require_core_fields(get_fields(_area));
}

bool HierarchyService::create_root(const HierNodeInput& in)
{
    HierarchyWriteFence fence(_area);
    if (!fence.ready) return false;
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    HierNode existing;
    if (load_node_by_id(_area, f, in.node_id, existing)) return false;

    int max_root = 0;
    const auto roots = fetch_roots_ordered(_area, f);

    for (const auto& row : roots)
        max_root = std::max(max_root, parse_int_safe(row.path_key, 0));

    const int new_root = (max_root == 0) ? 100 : max_root + 100;

    const std::vector<std::pair<int, std::string>> row{
        {f.node_id,   in.node_id},
        {f.parent_id, ""},
        {f.path_key,  std::to_string(new_root)},
        {f.name,      in.name},
        {f.type,      in.type},
        {f.sort_hint, std::to_string(in.sort_hint.value_or(0))},
        {f.active,    in.active ? "T" : "F"},
    };
    if (!gate_row(_area, row)) return false;

    // OI-043: the hierarchy store is a shared engine table -- another process
    // can hold it -- and _area is a member, so nothing in this file previously
    // proved the append was fenced. gate_row() above validates the FIELDS; this
    // guards the ROW COUNT, which is a different primitive and a different lock.
    if (!cli::fence::append_fenced(_area)) return false;
    if (!write_row(_area, row)) return false;

    return _area.writeCurrent();
}

bool HierarchyService::add_child(const std::string& parent_id, const HierNodeInput& in)
{
    HierarchyWriteFence fence(_area);
    if (!fence.ready) return false;
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    HierNode existing;
    if (load_node_by_id(_area, f, in.node_id, existing)) return false;

    HierNode parent;
    if (!load_node_by_id(_area, f, parent_id, parent)) return false;

    const auto siblings = fetch_children_ordered(_area, f, parent_id);
    const int next_seg = next_available_segment(siblings);
    const std::string new_path = join_path(parent.path_key, format_segment(next_seg));

    const std::vector<std::pair<int, std::string>> row{
        {f.node_id,   in.node_id},
        {f.parent_id, parent_id},
        {f.path_key,  new_path},
        {f.name,      in.name},
        {f.type,      in.type},
        {f.sort_hint, std::to_string(in.sort_hint.value_or(0))},
        {f.active,    in.active ? "T" : "F"},
    };
    if (!gate_row(_area, row)) return false;

    // OI-043: the hierarchy store is a shared engine table -- another process
    // can hold it -- and _area is a member, so nothing in this file previously
    // proved the append was fenced. gate_row() above validates the FIELDS; this
    // guards the ROW COUNT, which is a different primitive and a different lock.
    if (!cli::fence::append_fenced(_area)) return false;
    if (!write_row(_area, row)) return false;

    return _area.writeCurrent();
}

bool HierarchyService::insert_between(const std::string& left_id,
                                      const std::string& right_id,
                                      const HierNodeInput& in)
{
    HierarchyWriteFence fence(_area);
    if (!fence.ready) return false;
    // Path prefixes identify descendants only in a valid tree.
    if (!validate_hierarchy().empty()) return false;
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    HierNode existing;
    if (load_node_by_id(_area, f, in.node_id, existing)) return false;

    HierNode left;
    HierNode right;

    if (!load_node_by_id(_area, f, left_id, left)) return false;
    if (!load_node_by_id(_area, f, right_id, right)) return false;
    if (left.parent_id != right.parent_id) return false;

    std::string new_path;
    std::vector<PathEdit> edits;
    auto hint = in.sort_hint;
    if (!insertion_path(_area, f, left, right, hint, new_path, edits)) return false;
    const int sort_hint = hint.value_or(0);

    const std::vector<std::pair<int, std::string>> row{
        {f.node_id,   in.node_id},
        {f.parent_id, left.parent_id},
        {f.path_key,  new_path},
        {f.name,      in.name},
        {f.type,      in.type},
        {f.sort_hint, std::to_string(sort_hint)},
        {f.active,    in.active ? "T" : "F"},
    };
    if (!gate_row(_area, row) || !apply_paths(_area, edits)) return false;

    // OI-043: the hierarchy store is a shared engine table -- another process
    // can hold it -- and _area is a member, so nothing in this file previously
    // proved the append was fenced. gate_row() above validates the FIELDS; this
    // guards the ROW COUNT, which is a different primitive and a different lock.
    if (!cli::fence::append_fenced(_area)) return false;
    if (!write_row(_area, row)) return false;

    return _area.writeCurrent();
}

bool HierarchyService::move_subtree(const std::string& moving_id,
                                    const std::string& new_parent_id)
{
    HierarchyWriteFence fence(_area);
    if (!fence.ready) return false;
    // Path prefixes identify descendants only in a valid tree.
    if (!validate_hierarchy().empty()) return false;
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    if (would_create_cycle(_area, f, moving_id, new_parent_id)) return false;

    HierNode moving;
    HierNode new_parent;

    if (!load_node_by_id(_area, f, moving_id, moving)) return false;
    if (!load_node_by_id(_area, f, new_parent_id, new_parent)) return false;

    const auto siblings = fetch_children_ordered(_area, f, new_parent_id);
    const int next_seg = next_available_segment(siblings);

    const std::string old_root = moving.path_key;
    const std::string new_root = join_path(new_parent.path_key, format_segment(next_seg));

    std::vector<PathEdit> edits;
    for (const auto& row : fetch_subtree_by_path(_area, f, old_root))
    {
        edits.push_back({row.recno, {{f.path_key, new_root + row.path_key.substr(old_root.size())}}});
        if (row.node_id == moving_id)
            edits.back().second.emplace_back(f.parent_id, new_parent_id);
    }
    return !edits.empty() && apply_paths(_area, edits);
}

bool HierarchyService::delete_node(const std::string& node_id)
{
    HierarchyWriteFence fence(_area);
    if (!fence.ready) return false;
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    if (!fetch_children_ordered(_area, f, node_id).empty()) return false;

    HierNode row;
    if (!load_node_by_id(_area, f, node_id, row)) return false;
    if (!_area.gotoRec64(row.recno)) return false;

    return _area.deleteCurrent();
}

bool HierarchyService::delete_subtree(const std::string& node_id)
{
    HierarchyWriteFence fence(_area);
    if (!fence.ready) return false;
    // Path prefixes identify descendants only in a valid tree.
    if (!validate_hierarchy().empty()) return false;
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    HierNode root;
    if (!load_node_by_id(_area, f, node_id, root)) return false;

    auto rows = fetch_subtree_by_path(_area, f, root.path_key);

    std::sort(rows.begin(), rows.end(),
        [](const HierNode& a, const HierNode& b) {
            return split_path(a.path_key).size() > split_path(b.path_key).size();
        });

    for (const auto& row : rows)
    {
        if (!_area.gotoRec64(row.recno)) return false;
        if (!_area.deleteCurrent()) return false;
    }

    return true;
}

bool HierarchyService::rebuild_paths()
{
    HierarchyWriteFence fence(_area);
    if (!fence.ready) return false;
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    // Index one snapshot by parent. With unique, nonblank IDs, a node can
    // only be reached once from a root. Unreached rows are orphans or cycles.
    // Check the whole plan before overwriting even the first path.
    const auto rows = fetch_all_nodes(_area, f);
    std::set<std::string> ids;
    std::map<std::string, std::vector<const HierNode*>> children;
    for (const auto& row : rows)
    {
        if (row.node_id.empty() || !ids.insert(row.node_id).second) return false;
        children[row.parent_id].push_back(&row);
    }

    using Step = std::pair<const HierNode*, std::string>;
    std::vector<Step> plan;
    plan.reserve(rows.size());
    const auto width = _area.fields()[f.path_key - 1].length;
    auto plan_children = [&](const std::string& parent, const std::string& path) {
        auto it = children.find(parent);
        if (it == children.end()) return true;
        auto& siblings = it->second;
        std::sort(siblings.begin(), siblings.end(),
                  [](const HierNode* a, const HierNode* b) { return node_sort_less(*a, *b); });
        int segment = 0;
        for (const auto* child : siblings)
        {
            segment += parent.empty() ? 100 : kSegStep;
            auto key = parent.empty() ? std::to_string(segment) : join_path(path, format_segment(segment));
            if (key.size() > width) return false;
            plan.emplace_back(child, std::move(key));
        }
        return true;
    };
    if (!plan_children("", "")) return false;
    for (std::size_t i = 0; i < plan.size(); ++i)
        if (!plan_children(plan[i].first->node_id, plan[i].second)) return false;
    if (plan.size() != rows.size()) return false;

    std::vector<PathEdit> edits;
    for (const auto& [row, path] : plan)
        edits.push_back({row->recno, {{f.path_key, path}}});
    return apply_paths(_area, edits);
}

std::vector<std::string> HierarchyService::validate_hierarchy() const
{
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    std::vector<std::string> errors;
    const auto rows = fetch_all_nodes(const_cast<xbase::DbArea&>(_area), f);

    std::set<std::string> node_ids;
    std::set<std::string> path_keys;
    std::map<std::string, HierNode> by_id;

    for (const auto& row : rows)
    {
        if (row.node_id.empty())
        {
            errors.push_back("Blank NODE_ID at recno " + std::to_string(row.recno));
            continue;
        }

        if (!node_ids.insert(row.node_id).second)
            errors.push_back("Duplicate NODE_ID: " + row.node_id);

        if (row.path_key.empty())
            errors.push_back("Blank PATH_KEY: " + row.node_id);
        else if (!path_keys.insert(row.path_key).second)
            errors.push_back("Duplicate PATH_KEY: " + row.path_key);

        by_id[row.node_id] = row;

        const auto parts = split_path(row.path_key);
        for (const auto& part : parts)
        {
            if (part.empty())
            {
                errors.push_back("Malformed PATH_KEY (empty segment): " + row.path_key);
                continue;
            }

            for (char ch : part)
            {
                if (!std::isdigit(static_cast<unsigned char>(ch)))
                {
                    errors.push_back("Non-numeric PATH_KEY segment: " + row.path_key);
                    break;
                }
            }
        }
    }

    for (const auto& row : rows)
    {
        if (!row.parent_id.empty())
        {
            auto it = by_id.find(row.parent_id);
            if (it == by_id.end())
            {
                errors.push_back("Orphan PARENT_ID: " + row.node_id + " -> " + row.parent_id);
                continue;
            }

            if (row.parent_id == row.node_id)
                errors.push_back("Self-parent: " + row.node_id);

            const std::string expected_parent_path = it->second.path_key;
            const std::string actual_parent_path = parent_path(row.path_key);

            if (actual_parent_path != expected_parent_path)
            {
                errors.push_back("Child path mismatch: " + row.node_id +
                                 " parent path=" + expected_parent_path +
                                 " child path=" + row.path_key);
            }
        }
        else
        {
            if (row.path_key.find('.') != std::string::npos)
                errors.push_back("Root with dotted PATH_KEY: " + row.node_id + " -> " + row.path_key);
        }

        std::set<std::string> seen;
        std::string cur = row.node_id;

        auto it = by_id.find(cur);
        while (it != by_id.end() && !it->second.parent_id.empty())
        {
            const std::string pid = it->second.parent_id;

            if (!seen.insert(pid).second)
            {
                errors.push_back("Cycle detected involving: " + row.node_id);
                break;
            }

            auto jt = by_id.find(pid);
            if (jt == by_id.end()) break;
            it = jt;
        }
    }

    return errors;
}

std::vector<HierNode> HierarchyService::list_children(const std::string& parent_id) const
{
    const FieldMap f = get_fields(_area);
    require_core_fields(f);
    return fetch_children_ordered(const_cast<xbase::DbArea&>(_area), f, parent_id);
}

std::vector<HierNode> HierarchyService::list_subtree(const std::string& node_id) const
{
    const FieldMap f = get_fields(_area);
    require_core_fields(f);

    HierNode row;
    if (!load_node_by_id(const_cast<xbase::DbArea&>(_area), f, node_id, row))
        return {};

    return fetch_subtree_by_path(const_cast<xbase::DbArea&>(_area), f, row.path_key);
}