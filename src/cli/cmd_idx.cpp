// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_idx.cpp
//
// IDX is the EDU IDX command surface: a memory-only educational index lab.
// It is intentionally orthogonal to persistent index families.
//
// Supported Phase 1 commands:
//   IDX ON <field|#n> TAG <name> [SORT <algo>|<algo>] [ORDER <n>] [ASC|DESC] [KEYS TYPED|TEXT]
//   IDX LIST
//   IDX SHOW <tag> [n]
//   IDX SHOW <tag> TREE
//   IDX ALGOS
//   IDX LOG [ON|OFF|TO <dir>|TO DEFAULT]
//   IDX DROP <tag>
//   IDX DROP ALL
//   IDX HELP
//
// IDX does not write .inx files and does not participate in SET ORDER,
// REINDEX, WORKSPACE restore, IndexManager, or IIndexBackend.

// @dottalk.usage v1
// owner: DOT|IDX
// command: IDX
// category: education
// status: supported
// noargs: report
// effect: mixed
// mutates: edu-idx-memory
// usage-access: IDX USAGE
// summary:
//   Memory-only educational index lab for teaching sorting and index concepts
//   without writing persistent INX/CNX/CDX files.
//
// usage:
//   IDX
//   IDX USAGE
//   IDX ON <field|#n> TAG <name>
//   IDX ON <field|#n> TAG <name> SORT <algo>
//   IDX ON <field|#n> TAG <name> <algo>
//   IDX ON <field|#n> TAG <name> ASC
//   IDX ON <field|#n> TAG <name> DESC
//   IDX ON <field|#n> TAG <name> KEYS TEXT
//   IDX ON <field|#n> TAG <name> SORT BPTREE ORDER <n>
//   IDX LIST
//   IDX SHOW <tag>
//   IDX SHOW <tag> <n>
//   IDX SHOW <tag> TREE
//   IDX ALGOS
//   IDX LOG
//   IDX LOG ON
//   IDX LOG OFF
//   IDX LOG TO <dir>
//   IDX LOG TO DEFAULT
//   IDX DROP <tag>
//   IDX DROP ALL
//
// examples:
//   IDX ON LNAME TAG lname_std
//   IDX ON LNAME TAG lname_bubble BUBBLE
//   IDX ON LNAME TAG lname_bubble2 SORT BUBBLE DESC
//   IDX SHOW lname_bubble 10
//   IDX ON AMT TAG amt_text KEYS TEXT
//   IDX ON LNAME TAG lname_tree SORT BPTREE ORDER 4
//   IDX SHOW lname_tree TREE
//   SQLSEL ALGO, RECS, COMPARES, SWAPS FROM IDXRUNS
//
// notes:
//   IDX with no arguments prints help/usage.
//   IDX is memory-only and does not write .inx files.
//   IDX does not participate in SET ORDER, REINDEX, WORKSPACE restore, IndexManager, or IIndexBackend.
//   Use INDEX for persistent index files.
//   SORT algorithms: IDX ALGOS lists them (STD, BUBBLE, STABLE, BPTREE).
//   STABLE is std::stable_sort, the sort INDEX ON, SORT and CNX really use.
//   BPTREE inserts each key into an in-memory B+tree and reads its leaves in
//   order; ORDER <n> (4..4096, default 64) sets the fan-out, and IDX SHOW
//   <tag> TREE prints the tree level by level. ORDER is refused for other
//   methods.
//   IDX SHOW prints the sorted order: position, record number, key.
//   KEYS TYPED (default) orders by the engine's own rules, shared with CNX:
//   numbers as numbers, dates as dates, C keys trimmed and case-blind.
//   KEYS TEXT compares the stored text byte for byte -- the lesson where 9
//   sorts after 100.
//   Every IDX ON appends one row to the run log IDXRUNS (x64, under
//   <DBF_X64>/edu by default): algorithm, n, comparisons, swaps, moves,
//   microseconds, field, type, direction, tag, table, UTC time. IDX LOG OFF
//   stops it for the session; IDX LOG TO <dir> writes it elsewhere.
//
// risk:
//   mutates_edu_idx_memory: build/drop/drop all
//   writes_index_files: no
//   mutates_table_data: appends one row to the IDXRUNS run log per build (IDX LOG OFF to stop)
//
// related:
//   INDEX
//   SET ORDER
//   REINDEX
//

#include "xbase.hpp"
#include "cli/command_output.hpp"
#include "cli/edu_idx.hpp"
#include "help/helpdata_messages.hpp"
#include "textio.hpp"

#include <cctype>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

using xbase::DbArea;

namespace {

std::string upper_copy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string elapsed_text(uint64_t us) {
    std::ostringstream out;
    if (us >= 1000) {
        out << (us / 1000) << " ms";
    } else {
        out << us << " us";
    }
    return out.str();
}

void print_help() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::IdxUsageText);
}

bool parse_build_args(const std::string& first,
                      std::istringstream& in,
                      dottalk::edu_idx::BuildRequest& request,
                      std::string& error) {
    if (upper_copy(first) != "ON") {
        error = cli::cmdout::message_text(dottalk::helpdata::MessageId::IdxExpectedOnText);
        return false;
    }

    if (!(in >> request.field_token) || request.field_token.empty()) {
        error = cli::cmdout::message_text(dottalk::helpdata::MessageId::IdxMissingFieldTokenText);
        return false;
    }

    std::string tagTok;
    if (!(in >> tagTok) || upper_copy(tagTok) != "TAG") {
        error = cli::cmdout::message_text(dottalk::helpdata::MessageId::IdxExpectedTagText);
        return false;
    }

    if (!(in >> request.tag) || request.tag.empty()) {
        error = cli::cmdout::message_text(dottalk::helpdata::MessageId::IdxMissingTagNameText);
        return false;
    }

    bool saw_sort = false;
    bool saw_direction = false;
    bool saw_keys = false;
    bool saw_order = false;

    std::string tok;
    while (in >> tok) {
        const std::string up = upper_copy(tok);

        if (up == "SORT") {
            if (saw_sort) {
                error = cli::cmdout::message_text(dottalk::helpdata::MessageId::IdxDuplicateSortOptionText);
                return false;
            }

            std::string algoTok;
            if (!(in >> algoTok)) {
                error = cli::cmdout::message_text(dottalk::helpdata::MessageId::IdxSortRequiresAlgorithmText);
                return false;
            }

            dottalk::edu_idx::SortAlgo algo{};
            if (!dottalk::edu_idx::parse_sort_algo(algoTok, algo)) {
                error = cli::cmdout::message_text(
                    dottalk::helpdata::MessageId::IdxUnknownSortAlgorithmText,
                    {{"algorithm", algoTok}});
                return false;
            }

            request.sort_algo = algo;
            saw_sort = true;
            continue;
        }

        if (up == "ORDER") {
            std::string nTok;
            int n = 0;
            bool parsed = false;
            if (!saw_order && (in >> nTok)) {
                try {
                    std::size_t used = 0;
                    n = std::stoi(nTok, &used);
                    parsed = (used == nTok.size());
                } catch (...) {
                    parsed = false;
                }
            }
            if (!parsed || n < dottalk::edu_idx::kMinTreeOrder || n > dottalk::edu_idx::kMaxTreeOrder) {
                error = "ORDER takes a number from " + std::to_string(dottalk::edu_idx::kMinTreeOrder)
                      + " to " + std::to_string(dottalk::edu_idx::kMaxTreeOrder) + ", once.";
                return false;
            }
            request.tree_order = n;
            saw_order = true;
            continue;
        }

        if (up == "KEYS") {
            std::string modeTok;
            dottalk::edu_idx::KeyMode mode{};
            if (saw_keys || !(in >> modeTok) || !dottalk::edu_idx::parse_key_mode(modeTok, mode)) {
                error = "KEYS takes TYPED or TEXT, once.";
                return false;
            }
            request.key_mode = mode;
            saw_keys = true;
            continue;
        }

        dottalk::edu_idx::SortDirection dir{};
        if (dottalk::edu_idx::parse_direction(tok, dir)) {
            if (saw_direction) {
                error = cli::cmdout::message_text(dottalk::helpdata::MessageId::IdxDuplicateDirectionOptionText);
                return false;
            }
            request.direction = dir;
            saw_direction = true;
            continue;
        }

        dottalk::edu_idx::SortAlgo algo{};
        if (!saw_sort && dottalk::edu_idx::parse_sort_algo(tok, algo)) {
            request.sort_algo = algo;
            saw_sort = true;
            continue;
        }

        error = cli::cmdout::message_text(
            dottalk::helpdata::MessageId::IdxUnexpectedTokenText,
            {{"token", tok}});
        return false;
    }

    return true;
}

void print_build_result(const dottalk::edu_idx::BuildRequest& request,
                        const dottalk::edu_idx::BuildResult& result) {
    const char* verb = result.replaced ? "replaced" : "created";

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxBuildCreatedText,
        {{"verb", verb}, {"tag", result.tag}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxExprLineText,
        {{"value", request.field_token}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxSortLineText,
        {{"value", dottalk::edu_idx::to_string(request.sort_algo)}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxDirectionLineText,
        {{"value", dottalk::edu_idx::to_string(request.direction)}});
    cli::cmdout::print_line("  keys       : " + dottalk::edu_idx::to_string(request.key_mode));
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxRecordsLineText,
        {{"indexed", std::to_string(result.build.records_indexed)},
         {"scanned", std::to_string(result.build.records_scanned)}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxDeletedLineText,
        {{"count", std::to_string(result.build.deleted_skipped)}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxBuildElapsedLineText,
        {{"value", elapsed_text(result.build.elapsed_us)}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxSortElapsedLineText,
        {{"value", elapsed_text(result.build.sort.elapsed_us)}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxComparisonsLineText,
        {{"value", std::to_string(result.build.sort.comparisons)}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::IdxSwapsLineText,
        {{"value", std::to_string(result.build.sort.swaps)}});
    const auto& st = result.build.sort;
    if (st.tree_order > 0) {
        cli::cmdout::print_line("  tree       : order " + std::to_string(st.tree_order)
            + ", height " + std::to_string(st.tree_height)
            + ", nodes " + std::to_string(st.tree_nodes)
            + ", splits " + std::to_string(st.tree_splits));
    }
}

// IDX SHOW <tag> TREE: one line per node, root level first.
void show_tree(const dottalk::edu_idx::MemoryIndex& idx) {
    if (idx.tree.empty()) {
        cli::cmdout::print_info("IDX", "SHOW TREE needs a tag built with SORT BPTREE: " + idx.tag);
        return;
    }
    const auto& st = idx.build.sort;
    std::cout << "IDX SHOW " << idx.tag << " TREE (order " << st.tree_order
              << ", height " << st.tree_height << ", nodes " << st.tree_nodes
              << ", splits " << st.tree_splits << ")\n";
    for (std::size_t lv = 0; lv < idx.tree.size(); ++lv) {
        const auto& level = idx.tree[lv];
        std::size_t used = 0;
        for (const auto& node : level.nodes) used += node.size();
        const std::size_t cap = level.nodes.size()
            * static_cast<std::size_t>(level.leaf ? st.tree_order : st.tree_order - 1);
        std::cout << "LEVEL " << (lv + 1) << (level.leaf ? " leaves" : " internal") << ": "
                  << level.nodes.size() << " node(s), fill " << used << "/" << cap << "\n";
        for (const auto& node : level.nodes) {
            std::cout << "  [";
            for (std::size_t i = 0; i < node.size(); ++i) std::cout << (i ? " " : "") << node[i];
            std::cout << "]\n";
        }
    }
    if (idx.direction == dottalk::edu_idx::SortDirection::Desc) {
        std::cout << "(DESC: the tree is ascending; IDX SHOW reads its leaves right to left)\n";
    }
}

void print_list() {
    const auto rows = dottalk::edu_idx::list_indexes();
    if (rows.empty()) {
        cli::cmdout::print_prefixed_message("IDX", dottalk::helpdata::MessageId::IdxNoMemoryIndexesText);
        return;
    }

    cli::cmdout::print_message(dottalk::helpdata::MessageId::IdxMemoryIndexesTitle);
    cli::cmdout::print_line("");
    cli::cmdout::print_message(dottalk::helpdata::MessageId::IdxListHeaderLineText);
    std::cout << std::left
              << std::setw(18) << "TAG"
              << std::setw(12) << "EXPR"
              << std::setw(10) << "SORT"
              << std::setw(6)  << "DIR"
              << std::setw(10) << "ENTRIES"
              << "BUILD"
              << "\n";

    for (const auto& r : rows) {
        std::cout << std::left
                  << std::setw(18) << r.tag
                  << std::setw(12) << r.expr
                  << std::setw(10) << r.sort_algo
                  << std::setw(6)  << r.direction
                  << std::setw(10) << r.entries
                  << elapsed_text(r.build_us)
                  << "\n";
    }
}

void run_show(std::istringstream& in) {
    std::string tag;
    if (!(in >> tag) || tag.empty()) {
        cli::cmdout::print_info("IDX", "usage: IDX SHOW <tag> [n|TREE]");
        return;
    }

    std::size_t limit = 0;
    std::string limTok;
    if ((in >> limTok) && upper_copy(limTok) == "TREE") {
        const auto* tidx = dottalk::edu_idx::find_index(tag);
        if (!tidx) {
            cli::cmdout::print_prefixed_message(
                "IDX", dottalk::helpdata::MessageId::IdxMemoryIndexNotFoundText,
                {{"tag", tag}});
            return;
        }
        show_tree(*tidx);
        return;
    }
    if (!limTok.empty()) {
        try {
            const long long v = std::stoll(limTok);
            if (v < 1) throw std::out_of_range("limit");
            limit = static_cast<std::size_t>(v);
        } catch (...) {
            cli::cmdout::print_info("IDX", "SHOW limit must be a positive number: " + limTok);
            return;
        }
    }

    const auto* idx = dottalk::edu_idx::find_index(tag);
    if (!idx) {
        cli::cmdout::print_prefixed_message(
            "IDX", dottalk::helpdata::MessageId::IdxMemoryIndexNotFoundText,
            {{"tag", tag}});
        return;
    }

    const std::size_t total = idx->entries.size();
    const std::size_t shown = (limit == 0 || limit > total) ? total : limit;

    std::cout << "IDX SHOW " << idx->tag << " ("
              << dottalk::edu_idx::to_string(idx->sort_algo) << ' '
              << dottalk::edu_idx::to_string(idx->direction) << ' '
              << dottalk::edu_idx::to_string(idx->key_mode) << "): "
              << shown << " of " << total << " entries\n";
    std::cout << std::right << std::setw(6) << "POS" << "  "
              << std::setw(8) << "RECNO" << "  KEY\n";
    for (std::size_t i = 0; i < shown; ++i) {
        std::string key = idx->entries[i].key;
        while (!key.empty() && key.back() == ' ') key.pop_back();
        std::cout << std::right << std::setw(6) << (i + 1) << "  "
                  << std::setw(8) << idx->entries[i].recno << "  "
                  << key << "\n";
    }
}

void run_algos() {
    std::cout << "IDX sort algorithms:\n";
    for (const auto& a : dottalk::edu_idx::algorithms()) {
        std::cout << "  " << std::left << std::setw(10) << a.name << a.summary << "\n";
    }
}

void print_log_status() {
    const std::string path = dottalk::edu_idx::run_log_path();
    std::cout << "IDX LOG: " << (dottalk::edu_idx::run_log_enabled() ? "ON" : "OFF")
              << " -> " << (path.empty() ? std::string("(no DBF_X64 path)") : path) << "\n";
}

void run_log(std::istringstream& in) {
    std::string tok;
    if (!(in >> tok)) {
        print_log_status();
        return;
    }
    const std::string up = upper_copy(tok);
    if (up == "ON" || up == "OFF") {
        dottalk::edu_idx::set_run_log_enabled(up == "ON");
        print_log_status();
        return;
    }
    if (up == "TO") {
        std::string dir;
        std::getline(in, dir);
        const auto b = dir.find_first_not_of(" \t");
        dir = (b == std::string::npos) ? std::string() : dir.substr(b);
        while (!dir.empty() && (dir.back() == ' ' || dir.back() == '\t' || dir.back() == '\r')) dir.pop_back();
        if (dir.size() >= 2 && dir.front() == '"' && dir.back() == '"') dir = dir.substr(1, dir.size() - 2);
        if (dir.empty()) {
            cli::cmdout::print_info("IDX", "usage: IDX LOG TO <dir> | IDX LOG TO DEFAULT");
            return;
        }
        dottalk::edu_idx::set_run_log_dir(upper_copy(dir) == "DEFAULT" ? std::string() : dir);
        print_log_status();
        return;
    }
    cli::cmdout::print_info("IDX", "usage: IDX LOG [ON|OFF|TO <dir>|TO DEFAULT]");
}

void run_drop(std::istringstream& in) {
    std::string tag;
    if (!(in >> tag) || tag.empty()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::IdxDropUsageText);
        return;
    }

    if (upper_copy(tag) == "ALL") {
        const auto before = dottalk::edu_idx::list_indexes().size();
        dottalk::edu_idx::drop_all_indexes();
        if (before == 0) {
            cli::cmdout::print_prefixed_message("IDX", dottalk::helpdata::MessageId::IdxNoMemoryIndexesToDropText);
        } else {
            cli::cmdout::print_prefixed_message("IDX", dottalk::helpdata::MessageId::IdxDroppedAllText);
        }
        return;
    }

    if (dottalk::edu_idx::drop_index(tag)) {
        cli::cmdout::print_prefixed_message(
            "IDX", dottalk::helpdata::MessageId::IdxDroppedMemoryIndexText,
            {{"tag", tag}});
    } else {
        cli::cmdout::print_prefixed_message(
            "IDX", dottalk::helpdata::MessageId::IdxMemoryIndexNotFoundText,
            {{"tag", tag}});
    }
}

} // namespace

void cmd_IDX(DbArea& A, std::istringstream& in) {
    std::string first;
    if (!(in >> first)) {
        print_help();
        return;
    }

    const std::string cmd = upper_copy(first);

    if (cmd == "USAGE" || cmd == "HELP" || cmd == "?" || cmd == "/?" || cmd == "-H" || cmd == "--HELP") {
        print_help();
        return;
    }

    if (cmd == "LIST") {
        print_list();
        return;
    }

    if (cmd == "DROP") {
        run_drop(in);
        return;
    }

    if (cmd == "SHOW") {
        run_show(in);
        return;
    }

    if (cmd == "ALGOS" || cmd == "ALGORITHMS") {
        run_algos();
        return;
    }

    if (cmd == "LOG") {
        run_log(in);
        return;
    }

    if (cmd == "ON") {
        dottalk::edu_idx::BuildRequest request{};
        std::string error;

        if (!parse_build_args(first, in, request, error)) {
            cli::cmdout::print_info("IDX", error);
            cli::cmdout::print_message(dottalk::helpdata::MessageId::IdxBuildUsageText);
            return;
        }

        auto result = dottalk::edu_idx::build_and_store(A, request);
        if (!result.ok) {
            cli::cmdout::print_info("IDX", result.message);
            return;
        }

        print_build_result(request, result);

        if (dottalk::edu_idx::run_log_enabled()) {
            const auto* idx = dottalk::edu_idx::find_index(result.tag);
            std::string err;
            if (idx && dottalk::edu_idx::append_run_log(*idx, A.filename(), &err)) {
                std::cout << "  run log    : " << dottalk::edu_idx::run_log_path() << "\n";
            } else {
                cli::cmdout::print_info("IDX", "run log not written: " + (idx ? err : std::string("index not found after build")));
            }
        }
        return;
    }

    cli::cmdout::print_prefixed_message(
        "IDX", dottalk::helpdata::MessageId::IdxUnknownCommandText,
        {{"command", first}});
    print_help();
}

// Shell registry entrypoint.
// The shell registers command name IDX to edu_IDX. Keep cmd_IDX as the
// implementation name for older call sites, and export edu_IDX for the
// current education-command registry contract.
void edu_IDX(DbArea& A, std::istringstream& in) {
    cmd_IDX(A, in);
}
