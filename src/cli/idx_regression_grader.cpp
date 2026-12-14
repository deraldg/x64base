// @dottalk.file v1
// subsystem: cli
// layer: support
// owns: transcript graders for the EDU IDX regression specs
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: experimental

#include "cli/idx_regression_grader.hpp"

#include <array>
#include <cctype>
#include <cstddef>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace cli::idx_regression {
namespace {

using Seq = std::vector<unsigned long>;

std::string trim(std::string s) {
    const char* ws = " \t\r\n";
    const auto b = s.find_first_not_of(ws);
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

std::string clean(std::string line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    line = trim(std::move(line));
    while (line.size() >= 2 && line[0] == '.' && line[1] == ' ') line = trim(line.substr(2));
    return line;
}

std::vector<std::string> lines_of(const std::string& transcript) {
    std::vector<std::string> out;
    std::istringstream in(transcript);
    std::string line;
    while (std::getline(in, line)) out.push_back(clean(std::move(line)));
    return out;
}

bool all_digits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

std::string seq_text(const Seq& s) {
    std::ostringstream o;
    o << '[';
    for (std::size_t i = 0; i < s.size(); ++i) o << (i ? "," : "") << s[i];
    o << ']';
    return o.str();
}

// "IDX SHOW <tag> (<ALGO> <DIR>): <shown> of <total> entries", then a
// "POS RECNO KEY" header, then one row per entry: "<pos> <recno> <key>".
// Returns tag -> record-number sequence.
std::map<std::string, Seq> parse_shows(const std::vector<std::string>& lines) {
    std::map<std::string, Seq> out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string& h = lines[i];
        if (h.rfind("IDX SHOW ", 0) != 0) continue;
        const auto paren = h.find(" (", 9);
        if (paren == std::string::npos) continue;
        const std::string tag = h.substr(9, paren - 9);
        Seq seq;
        std::size_t j = i + 1;
        if (j < lines.size() && lines[j].rfind("POS", 0) == 0) ++j;
        for (; j < lines.size(); ++j) {
            std::istringstream row(lines[j]);
            std::string pos, rec;
            if (!(row >> pos >> rec) || !all_digits(pos) || !all_digits(rec)) break;
            if (std::stoul(pos) != seq.size() + 1) break;
            seq.push_back(std::stoul(rec));
        }
        out[tag] = seq;
    }
    return out;
}

// "Memory index created|replaced: <tag>" followed by "compares : N" and
// "swaps : N" lines. Returns tag -> {compares, swaps}.
std::map<std::string, std::pair<unsigned long long, unsigned long long>>
parse_builds(const std::vector<std::string>& lines) {
    std::map<std::string, std::pair<unsigned long long, unsigned long long>> out;
    std::string tag;
    for (const auto& l : lines) {
        for (const char* lead : {"Memory index created: ", "Memory index replaced: "}) {
            const std::string p(lead);
            if (l.rfind(p, 0) == 0) tag = trim(l.substr(p.size()));
        }
        if (tag.empty()) continue;
        const auto colon = l.find(':');
        if (colon == std::string::npos) continue;
        const std::string k = trim(l.substr(0, colon));
        const std::string v = trim(l.substr(colon + 1));
        if (!all_digits(v)) continue;
        if (k == "compares") out[tag].first = std::stoull(v);
        if (k == "swaps") out[tag].second = std::stoull(v);
    }
    return out;
}

// The "tree : order N, height H, nodes M, splits S" line a tree method's build
// prints (SORT BPTREE). Returns tag -> the text after the colon.
std::map<std::string, std::string> parse_tree_lines(const std::vector<std::string>& lines) {
    std::map<std::string, std::string> out;
    std::string tag;
    for (const auto& l : lines) {
        for (const char* lead : {"Memory index created: ", "Memory index replaced: "}) {
            const std::string p(lead);
            if (l.rfind(p, 0) == 0) tag = trim(l.substr(p.size()));
        }
        if (tag.empty()) continue;
        const auto colon = l.find(':');
        if (colon == std::string::npos) continue;
        if (trim(l.substr(0, colon)) == "tree") out[tag] = trim(l.substr(colon + 1));
    }
    return out;
}

} // namespace

bool validate_oracle(const std::string& transcript) {
    const auto lines = lines_of(transcript);

    // Algorithms, from the script's own IDX ALGOS output: the indented rows
    // directly under its title. Read RAW, because the indent is what ends
    // the list (the next line, IDX SHOW ..., is also upper case).
    std::vector<std::string> algos;
    {
        std::istringstream in(transcript);
        std::string raw;
        bool inside = false;
        while (std::getline(in, raw)) {
            if (!raw.empty() && raw.back() == '\r') raw.pop_back();
            if (!inside) {
                if (clean(raw) == "IDX sort algorithms:") inside = true;
                continue;
            }
            if (raw.rfind("  ", 0) != 0) break;
            std::istringstream row(raw);
            std::string name;
            if (!(row >> name)) break;
            algos.push_back(name);
        }
    }
    if (algos.empty()) {
        std::cout << "IDXORACLE: FAIL -- no IDX ALGOS list in the transcript\n";
        return false;
    }

    const auto shows = parse_shows(lines);

    std::map<std::string, Seq> cnx;
    for (const auto& l : lines) {
        if (l.rfind("CNXO|", 0) != 0) continue;
        const auto bar = l.find('|', 5);
        if (bar == std::string::npos) continue;
        const std::string field = l.substr(5, bar - 5);
        const std::string rec = trim(l.substr(bar + 1));
        if (all_digits(rec)) cnx[field].push_back(std::stoul(rec));
    }

    constexpr std::size_t kRows = 6;

    // KEYS TYPED (default; owner ruling 2026-12-08 "1 typed keys for
    // lessons"): IDX orders through xindex/sort_key.hpp, the rules CNX uses,
    // so every field must match CNX row for row.
    // KEYS TEXT (the lesson): raw stored text, byte for byte. The pinned order
    // is the teaching example -- AMT (N) and QTY (I) put 9 after 100.25/100
    // because "9" > "1"; NOTE (C) puts leading spaces first where CNX trims
    // them. It must read exactly that AND differ from CNX.
    struct FieldRule {
        const char* tag_field;   // tag is <tag_field>_<ALGO>
        const char* cnx_field;   // CNXO|<cnx_field>| walk it is held against
        bool agree;
        std::array<unsigned long, kRows> pinned;
    };
    static const std::array<FieldRule, 9> kFields = {{
        { "LNAME",   "LNAME",  true,  {{2, 6, 5, 1, 3, 4}} },
        { "LNAMED",  "LNAMED", true,  {{4, 3, 1, 5, 6, 2}} },
        { "AMT",     "AMT",    true,  {{6, 3, 5, 1, 2, 4}} },
        { "QTY",     "QTY",    true,  {{6, 3, 5, 1, 2, 4}} },
        { "HIRED",   "HIRED",  true,  {{6, 4, 2, 1, 3, 5}} },
        { "NOTE",    "NOTE",   true,  {{1, 3, 5, 6, 4, 2}} },
        { "AMTTXT",  "AMT",    false, {{6, 3, 5, 2, 4, 1}} },
        { "QTYTXT",  "QTY",    false, {{6, 3, 5, 2, 4, 1}} },
        { "NOTETXT", "NOTE",   false, {{5, 2, 1, 3, 6, 4}} },
    }};

    bool ok = true;
    for (const auto& f : kFields) {
        const auto cit = cnx.find(f.cnx_field);
        if (cit == cnx.end() || cit->second.size() != kRows) {
            std::cout << "IDXORACLE " << f.tag_field << ": FAIL -- CNX walk has "
                      << (cit == cnx.end() ? 0 : cit->second.size()) << " row(s), expected " << kRows << "\n";
            ok = false;
            continue;
        }
        const Seq& oracle = cit->second;
        const Seq pinned(f.pinned.begin(), f.pinned.end());
        Seq first;
        for (const auto& a : algos) {
            const std::string tag = std::string(f.tag_field) + "_" + a;
            const auto sit = shows.find(tag);
            if (sit == shows.end() || sit->second.size() != kRows) {
                std::cout << "IDXORACLE " << f.tag_field << " " << a << ": FAIL -- no complete IDX SHOW "
                          << tag << " (algorithm listed by IDX ALGOS but not exercised?)\n";
                ok = false;
                continue;
            }
            const Seq& got = sit->second;
            if (first.empty()) first = got;
            else if (got != first) {
                std::cout << "IDXORACLE " << f.tag_field << " " << a << ": FAIL -- disagrees with "
                          << algos.front() << " " << seq_text(got) << " vs " << seq_text(first) << "\n";
                ok = false;
            }
            if (f.agree) {
                if (got == oracle && got == pinned) {
                    std::cout << "IDXORACLE " << f.tag_field << " " << a << ": PASS -- matches CNX " << seq_text(got) << "\n";
                } else {
                    std::cout << "IDXORACLE " << f.tag_field << " " << a << ": FAIL -- IDX " << seq_text(got)
                              << " CNX " << seq_text(oracle) << " pinned " << seq_text(pinned) << "\n";
                    ok = false;
                }
            } else {
                if (got == pinned && got != oracle) {
                    std::cout << "IDXORACLE " << f.tag_field << " " << a << ": TEXT LESSON (pinned, differs from CNX as it should) -- IDX "
                              << seq_text(got) << " CNX " << seq_text(oracle) << "\n";
                } else {
                    std::cout << "IDXORACLE " << f.tag_field << " " << a << ": FAIL -- text lesson changed: IDX "
                              << seq_text(got) << " pinned " << seq_text(pinned) << " CNX " << seq_text(oracle)
                              << (got == oracle ? " (KEYS TEXT now matches CNX: it no longer shows the lesson)" : "") << "\n";
                    ok = false;
                }
            }
        }
    }

    std::cout << "IDXORACLE: " << (ok ? "PASS" : "FAIL") << " -- " << algos.size()
              << " algorithm(s) x " << kFields.size() << " tag(s)\n";
    return ok;
}

bool validate_algo(const std::string& spec_name, const std::string& transcript) {
    // tree: the exact "tree" line of a tree method's build, or nullptr.
    struct TagRule { const char* stem; std::array<unsigned long, 5> order; long long compares; long long swaps;
                     const char* tree = nullptr; };
    struct AlgoRule { const char* spec; const char* algo; std::array<TagRule, 4> tags; };

    // Orders are the same for every algorithm. Counts are graded only where
    // they do not depend on the compiler (-1 = not graded). Bubble with the
    // early exit: MIX C A E B D = 9 compares / 4 swaps, sorted = n-1 / 0,
    // reversed = n(n-1)/2 both.
    // STABLE: counts depend on the library, like STD. BPTREE at ORDER 4: the
    // tree's own code, so its counts are graded -- inserting already-sorted
    // keys is the cheap case (6), reversed the dear one (20), the tree line
    // is the same for all four: one leaf split into two under a new root.
    static const std::array<AlgoRule, 4> kRules = {{
        { "IDXALGO_STD", "STD", {{
            { "MIXA", {{2, 4, 1, 5, 3}}, -1, -1 },
            { "MIXD", {{3, 5, 1, 4, 2}}, -1, -1 },
            { "SRTA", {{1, 2, 3, 4, 5}}, -1, -1 },
            { "REVA", {{5, 4, 3, 2, 1}}, -1, -1 },
        }} },
        { "IDXALGO_BUBBLE", "BUBBLE", {{
            { "MIXA", {{2, 4, 1, 5, 3}}, 9, 4 },
            { "MIXD", {{3, 5, 1, 4, 2}}, 9, 4 },
            { "SRTA", {{1, 2, 3, 4, 5}}, 4, 0 },
            { "REVA", {{5, 4, 3, 2, 1}}, 10, 10 },
        }} },
        { "IDXALGO_STABLE", "STABLE", {{
            { "MIXA", {{2, 4, 1, 5, 3}}, -1, -1 },
            { "MIXD", {{3, 5, 1, 4, 2}}, -1, -1 },
            { "SRTA", {{1, 2, 3, 4, 5}}, -1, -1 },
            { "REVA", {{5, 4, 3, 2, 1}}, -1, -1 },
        }} },
        { "IDXALGO_BPTREE", "BPTREE", {{
            { "MIXA", {{2, 4, 1, 5, 3}}, 12, 0, "order 4, height 2, nodes 3, splits 1" },
            { "MIXD", {{3, 5, 1, 4, 2}}, 12, 0, "order 4, height 2, nodes 3, splits 1" },
            { "SRTA", {{1, 2, 3, 4, 5}}, 6, 0, "order 4, height 2, nodes 3, splits 1" },
            { "REVA", {{5, 4, 3, 2, 1}}, 20, 0, "order 4, height 2, nodes 3, splits 1" },
        }} },
    }};

    const AlgoRule* rule = nullptr;
    for (const auto& r : kRules) if (spec_name == r.spec) rule = &r;
    if (!rule) {
        std::cout << spec_name << ": FAIL -- no IdxAlgoV1 table row for this spec\n";
        return false;
    }

    const auto lines = lines_of(transcript);
    const auto shows = parse_shows(lines);
    const auto builds = parse_builds(lines);
    const auto tree_lines = parse_tree_lines(lines);

    bool ok = true;
    for (const auto& t : rule->tags) {
        const std::string tag = std::string(t.stem) + "_" + rule->algo;
        const Seq want(t.order.begin(), t.order.end());
        const auto sit = shows.find(tag);
        if (sit == shows.end() || sit->second != want) {
            std::cout << spec_name << " " << tag << ": FAIL -- order "
                      << (sit == shows.end() ? std::string("(missing)") : seq_text(sit->second))
                      << " expected " << seq_text(want) << "\n";
            ok = false;
            continue;
        }
        if (t.compares >= 0) {
            const auto bit = builds.find(tag);
            if (bit == builds.end()
                || bit->second.first != static_cast<unsigned long long>(t.compares)
                || bit->second.second != static_cast<unsigned long long>(t.swaps)) {
                std::cout << spec_name << " " << tag << ": FAIL -- compares/swaps ";
                if (bit == builds.end()) std::cout << "(missing)";
                else std::cout << bit->second.first << "/" << bit->second.second;
                std::cout << " expected " << t.compares << "/" << t.swaps << "\n";
                ok = false;
                continue;
            }
        }
        if (t.tree) {
            const auto tit = tree_lines.find(tag);
            if (tit == tree_lines.end() || tit->second != t.tree) {
                std::cout << spec_name << " " << tag << ": FAIL -- tree line "
                          << (tit == tree_lines.end() ? std::string("(missing)") : tit->second)
                          << " expected " << t.tree << "\n";
                ok = false;
                continue;
            }
        }
        std::cout << spec_name << " " << tag << ": PASS -- " << seq_text(want)
                  << (t.compares >= 0 ? " " + std::to_string(t.compares) + "/" + std::to_string(t.swaps) : std::string())
                  << "\n";
    }
    std::cout << spec_name << ": " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}

bool validate_runlog(const std::string& transcript) {
    const auto lines = lines_of(transcript);
    bool ok = true;

    // SQLSEL rows, in insert order. STD compares vary by compiler: masked.
    static const std::array<const char*, 3> kRows = {{
        "ALGO | RECS | COMPARES | SWAPS | MOVES | FIELD | FTYPE | DIRECTION | TAG",
        "BUBBLE | 5 | 9 | 4 | 0 | MIX | C | ASC | RL_BUBBLE",
        "STD | 5 | * | 0 | 0 | MIX | C | DESC | RL_STD",
    }};
    std::size_t at = 0;
    for (; at < lines.size(); ++at) if (lines[at] == kRows[0]) break;
    if (at + kRows.size() > lines.size()) {
        std::cout << "IDXRUNLOG: FAIL -- SQLSEL header not found\n";
        return false;
    }
    for (std::size_t k = 1; k < kRows.size(); ++k) {
        std::string got = lines[at + k];
        const std::string want = kRows[k];
        const auto star = want.find('*');
        if (star != std::string::npos) {
            // mask the third column of the actual row
            std::vector<std::string> cols;
            std::string c;
            std::istringstream in(got);
            while (std::getline(in, c, '|')) cols.push_back(trim(c));
            if (cols.size() == 9 && all_digits(cols[2])) cols[2] = "*";
            got.clear();
            for (std::size_t i = 0; i < cols.size(); ++i) got += (i ? " | " : "") + cols[i];
        }
        if (got != want) {
            std::cout << "IDXRUNLOG: FAIL -- row " << k << "\n  expected: " << want << "\n  actual  : " << lines[at + k] << "\n";
            ok = false;
        }
    }
    if (at + kRows.size() < lines.size() && lines[at + kRows.size()] != "2 row(s) selected.") {
        std::cout << "IDXRUNLOG: FAIL -- expected exactly 2 rows, got: " << lines[at + kRows.size()] << "\n";
        ok = false;
    }

    static const std::array<const char*, 3> kMarkers = {{
        "IRL_T1_stamp_is_utc:.T.",
        "IRL_T2_tbl_names_table:.T.",
        "IRL_T3_log_off_appended_nothing:.T.",
    }};
    std::vector<std::string> markers;
    for (const auto& l : lines) if (l.rfind("IRL_", 0) == 0) markers.push_back(l);
    if (markers.size() != kMarkers.size()) {
        std::cout << "IDXRUNLOG: FAIL -- expected 3 IRL_ markers, got " << markers.size() << "\n";
        ok = false;
    } else {
        for (std::size_t i = 0; i < kMarkers.size(); ++i) {
            if (markers[i] != kMarkers[i]) {
                std::cout << "IDXRUNLOG: FAIL -- marker " << (i + 1) << ": " << markers[i] << "\n";
                ok = false;
            }
        }
    }

    // IDX LOG TO DEFAULT must put the path back on the DBF_X64 edu folder.
    bool restored = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].rfind("IRL_T3", 0) != 0) continue;
        for (std::size_t j = i + 1; j < lines.size(); ++j) {
            const auto& l = lines[j];
            if (l.rfind("IDX LOG: ON -> ", 0) == 0) {
                std::string p = l;
                for (auto& ch : p) if (ch == '\\') ch = '/';
                if (p.find("/edu/IDXRUNS.dbf") != std::string::npos && p.find("sandbox") == std::string::npos) restored = true;
            }
        }
    }
    if (!restored) {
        std::cout << "IDXRUNLOG: FAIL -- IDX LOG TO DEFAULT did not restore the edu path\n";
        ok = false;
    }

    std::cout << "IDXRUNLOG: " << (ok ? "PASS" : "FAIL") << " -- 2 exact rows, 3 markers, default path restored\n";
    return ok;
}

} // namespace cli::idx_regression
