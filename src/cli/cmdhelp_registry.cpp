// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: CMDHELP REGISTRY report
// project: project.x64base.runtime
// lane: AIF-201
// owner: member.derald
// status: supported

// The live command registry, reported and compared with SYSCMD (DQ-0096).
//
// SYSCMD had fallen 50 names behind the registry because nothing could ask the
// running engine what it knows. CMDHELP REGISTRY AS JSON answers that; it is the
// name list tools/fullstack_docs/generate_syscmd.py builds the table from.
// CMDHELP REGISTRY CHECK compares the same list with the table on disk.
// Read-only: neither form writes anything.

#include "cmdhelp_registry.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <ostream>
#include <set>

#include <nlohmann/json.hpp>

#include "cli/catalog_reader_adapter.hpp"
#include "cli/command_registry.hpp"
#include "common/path_state.hpp"
#include "xbase.hpp"

namespace fs = std::filesystem;

namespace {

struct Entry {
    std::string name;
    std::string origin;
    std::string source;
    std::string excluded; // empty = belongs in SYSCMD, otherwise why it does not
};

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

// The four kinds of registry entry that are not commands of their own. The same
// policy, by the same names, is in generate_syscmd.py (registry_exclusion).
std::string exclusion(const std::string& name, const dli::CommandRegistration& reg) {
    if (reg.source.rfind("runtime:", 0) == 0) return "session";
    if (reg.origin == dli::CommandOrigin::Function ||
        reg.source.rfind("src/ext/fn/", 0) == 0) return "function";
    if (name.find(' ') != std::string::npos) return "subcommand";
    if (!std::isalpha(static_cast<unsigned char>(name.front()))) return "punctuation";
    return {};
}

std::vector<Entry> live_registry() {
    std::vector<Entry> out;
    for (const auto& kv : dli::registrations()) {
        out.push_back({kv.first, dli::to_string(kv.second.origin), kv.second.source,
                       exclusion(kv.first, kv.second)});
    }
    std::sort(out.begin(), out.end(),
              [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return out;
}

void print_names(std::ostream& os, const char* label, const std::set<std::string>& names) {
    os << label << ": " << names.size() << "\n";
    for (const auto& n : names) os << "  " << n << "\n";
}

void check(std::ostream& os, const std::vector<Entry>& live, const std::string& table_arg) {
    const fs::path data = dottalk::paths::get_slot(dottalk::paths::Slot::DATA);
    fs::path table = table_arg.empty() ? fs::path("metadata") / "SYSCMD.dbf" : fs::path(table_arg);
    const std::string shown = table.generic_string();
    if (!table.is_absolute()) table = data / table;

    std::error_code ec;
    if (!fs::is_regular_file(table, ec)) {
        os << "CMDHELP REGISTRY CHECK: FAIL -- no table " << shown << "\n";
        return;
    }

    dottalk::metadata::CatalogLoadResult loaded;
    try {
        xbase::DbArea area;
        area.open(table.string(), xbase::DbArea::OpenMode::ReadOnly);
        loaded = dottalk::metadata::load_commands_from_area(area);
        area.close();
    } catch (const std::exception& e) {
        os << "CMDHELP REGISTRY CHECK: FAIL -- cannot read " << shown << ": " << e.what() << "\n";
        return;
    }
    if (!loaded.ok()) {
        os << "CMDHELP REGISTRY CHECK: FAIL -- " << shown << " is not a SYSCMD table\n";
        return;
    }

    std::set<std::string> registered, missing, not_in_build, repeated, table_names;
    for (const auto& e : live) registered.insert(e.name);
    for (const auto& r : loaded.rows) {
        const std::string n = upper(r.canonical_name);
        if (!table_names.insert(n).second) repeated.insert(n);
        if (!registered.count(n)) not_in_build.insert(n);
    }
    std::size_t expected = 0;
    for (const auto& e : live) {
        if (!e.excluded.empty()) continue;
        ++expected;
        if (!table_names.count(e.name)) missing.insert(e.name);
    }

    os << "CMDHELP REGISTRY CHECK " << shown << "\n";
    os << "engine commands: " << expected << "  table rows: " << loaded.rows.size() << "\n";
    print_names(os, "missing from the table", missing);
    print_names(os, "repeated in the table", repeated);
    // A smaller build leaves commands out by design (UI, LabTalk, no index), so a
    // row this build cannot run is reported, not failed. normcheck fails a row
    // that no build registers, because it reads the source of all of them.
    print_names(os, "in the table, not in this build", not_in_build);
    os << "CMDHELP REGISTRY CHECK: "
       << (missing.empty() && repeated.empty() ? "PASS" : "FAIL") << "\n";
}

} // namespace

namespace cmdhelp {

void registry_report(std::ostream& os, const std::vector<std::string>& words) {
    const auto live = live_registry();
    const std::string mode = words.size() > 1 ? upper(words[1]) : std::string();

    if (mode == "CHECK" && words.size() <= 3) {
        check(os, live, words.size() == 3 ? words[2] : std::string());
        return;
    }
    if (mode == "AS" && words.size() == 3 && upper(words[2]) == "JSON") {
        nlohmann::ordered_json doc;
        doc["registry"] = "command_registry_v1";
        doc["entries"] = nlohmann::ordered_json::array();
        for (const auto& e : live) {
            doc["entries"].push_back({{"name", e.name},
                                      {"origin", e.origin},
                                      {"source", e.source},
                                      {"excluded", e.excluded}});
        }
        os << doc.dump(1) << "\n";
        return;
    }
    if (!mode.empty()) {
        os << "CMDHELP REGISTRY: usage is CMDHELP REGISTRY [AS JSON | CHECK [<syscmd-dbf>]]\n";
        return;
    }

    std::map<std::string, std::size_t> counts;
    for (const auto& e : live) {
        ++counts[e.excluded.empty() ? "command" : e.excluded];
        os << "  " << e.name;
        if (!e.excluded.empty()) os << "  (" << e.excluded << ")";
        os << "\n";
    }
    os << "registry entries: " << live.size();
    for (const auto& c : counts) os << "  " << c.first << ": " << c.second;
    os << "\n";
}

} // namespace cmdhelp
