// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: finding a table's DDL sidecar and reading the relations it declares
// project: project.x64base.runtime
// lane: self_describing_objects
// owner: member.derald
// status: experimental

#include "cli/ddl_sidecar_relations.hpp"

#include <cctype>
#include <fstream>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "common/path_state.hpp"

namespace fs = std::filesystem;

namespace cli::ddlrel {

namespace {

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool is_file(const fs::path& p) { std::error_code ec; return fs::is_regular_file(p, ec); }
bool is_dir(const fs::path& p)  { std::error_code ec; return fs::is_directory(p, ec); }

// A file in `dir` whose name matches `name` ignoring case (Linux has case;
// the tree's bundles mix CASCADE_Customers.dbf with .CDX spellings).
fs::path find_ci(const fs::path& dir, const std::string& name)
{
    if (!is_dir(dir)) return {};
    const fs::path exact = dir / name;
    if (is_file(exact)) return exact;
    const std::string want = up(name);
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        if (up(it->path().filename().string()) == want) return it->path();
    }
    return {};
}

} // namespace

TableRelations read_table_relations(const fs::path& root, const fs::path& dbf_dir, const std::string& stem)
{
    std::vector<std::pair<fs::path, const char*>> dirs = {
        {dbf_dir, "DBF"}, {dbf_dir.parent_path() / "meta", "META"}, {root / "meta", "META"}};
    try { dirs.push_back({dottalk::paths::get_slot(dottalk::paths::Slot::SCHEMAS), "SCHEMAS"}); } catch (...) {}
    TableRelations r;
    for (const auto& [d, l] : dirs) {
        r.sidecar = find_ci(d, stem + ".ddl.json");
        if (!r.sidecar.empty()) { r.where_label = l; break; }
    }
    if (r.sidecar.empty()) return r;
    try {
        std::ifstream in(r.sidecar);
        const auto j = nlohmann::json::parse(in, nullptr, true, true);
        if (j.contains("relations") && j["relations"].is_array()) {
            for (const auto& rel : j["relations"]) {
                Relation o;
                o.name = rel.value("name", "");
                o.parent = rel.value("parent_table", "");
                o.child = rel.value("child_table", "");
                if (rel.contains("on") && rel["on"].is_array())
                    for (const auto& p : rel["on"])
                        o.on.push_back({p.value("child", ""), p.value("parent", "")});
                if (rel.contains("cardinality")) {
                    o.has_cardinality = true;
                    const auto& c = rel["cardinality"];
                    o.cardinality = c.is_string() ? c.get<std::string>() : c.dump();
                }
                if (rel.contains("enforce") && rel["enforce"].is_string()) o.enforce = rel["enforce"].get<std::string>();
                if (rel.contains("cascade") && rel["cascade"].is_object()) {
                    o.on_delete = rel["cascade"].value("delete", "");
                    o.on_update = rel["cascade"].value("update", "");
                }
                r.items.push_back(std::move(o));
            }
        }
    } catch (const std::exception& e) {
        r.error = std::string("sidecar unreadable: ") + e.what();
    }
    return r;
}

std::string resolve_table_name(const std::string& name, const std::vector<std::string>& tables)
{
    if (name.empty()) return {};
    const std::string want = up(name);
    for (const auto& t : tables) if (up(t) == want) return t;
    const std::string tail = "_" + want;
    std::string best;
    for (const auto& t : tables) {
        const std::string u = up(t);
        if (u.size() > tail.size() && u.compare(u.size() - tail.size(), tail.size(), tail) == 0)
            if (best.empty() || t.size() < best.size()) best = t;
    }
    return best;
}

} // namespace cli::ddlrel
