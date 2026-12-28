// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported
//
// WORKSPACE_WRITEBACK grading (2026-12-28). The spec's counts follow the saved
// workspace: 12 tables when saved from the tracked tables, 13 in the tracked
// catalog row. Both must pass, and a short write must still fail.
// Header-only, no I/O. With a file name it grades that saved transcript.

#include "cli/workspace_persistence_grader.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace wp = cli::workspace_persistence;

static int g_fail = 0, g_run = 0;
#define CHECK(cond) do { ++g_run; if (!(cond)) { ++g_fail; \
    std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Counts {
    long tables = 12, first = 14, existing = 14, second = 14, replaced = 14;
    long secondManifest = 12, indexed = 15, declared = 12, notOpen = 11;
};

static std::string transcript(const Counts& c) {
    const auto n = [](long v) { return std::to_string(v); };
    const auto manifest = [&](long v) {
        return "  manifest: " + n(v) + " table(s) declared by the posture, all present.\n";
    };
    const std::string wb = "WORKSPACE WRITEBACK: ";
    return "WS-WRITEBACK-PROOF-BEGIN\n"
        + wb + n(c.first) + " file(s), 95275 B to DBF/wbregress in 56.0619 ms\n" + manifest(c.tables)
        + "WB_T1_values_survive_round_trip:.T.\nWB_T2_count_survives:.T.\n"
          "WB_T3_memo_sidecar_made_the_trip:.T.\nWB_T4_second_table_intact:.T.\n"
          "WB_G1_sentinel_planted:.T.\n"
        + wb + n(c.existing) + " existing file(s) would be REPLACED at DBF/wbregress:\n"
          "WB_T7_refusal_wrote_nothing:.T.\n"
        + wb + n(c.second) + " file(s), 95275 B to DBF/wbregress in 317.462 ms  ("
        + n(c.replaced) + " replaced, .__wbak kept)\n" + manifest(c.secondManifest)
        + "WB_T8_confirm_replaced:.T.\nWB_T9_wbak_holds_prior:.T.\n"
        + wb + n(c.indexed) + " file(s), 107859 B to DBF/wbidx in 82.0661 ms\n" + manifest(c.tables)
        + "WB_T10_index_container_landed:.T.\nWB_T11_mirror_usable_after_rebuild:.T.\n"
        + wb + "ABORTED -- the posture declares " + n(c.declared) + " table(s); "
        + n(c.notOpen) + " are not open:\nNothing was written. Load the whole workspace.\n"
          "WB_T5_shortfall_refused:.T.\nWB_T6_aborted_target_absent:.T.\n"
          "WS-WRITEBACK-PROOF-END\n";
}

static bool passes(const Counts& c) {
    std::string reason;
    return wp::validate("WORKSPACE_WRITEBACK", transcript(c), reason);
}

int main(int argc, char** argv) {
    if (argc > 1) {
        std::ifstream in(argv[1], std::ios::binary);
        if (!in) { std::printf("cannot open %s\n", argv[1]); return 2; }
        const std::string text((std::istreambuf_iterator<char>(in)), {});
        std::string reason;
        const bool ok = wp::validate("WORKSPACE_WRITEBACK", text, reason);
        std::printf("%s -- %s\n", ok ? "PASS" : "FAIL", reason.c_str());
        return ok ? 0 : 1;
    }

    Counts thirteen;
    thirteen.tables = thirteen.secondManifest = thirteen.declared = 13;
    thirteen.first = thirteen.existing = thirteen.second = thirteen.replaced = 15;
    thirteen.indexed = 27;
    thirteen.notOpen = 12;
    CHECK(passes(Counts{}));
    CHECK(passes(thirteen));

    Counts c = thirteen;                    // a table or sidecar was not written
    c.first = c.existing = c.second = c.replaced = 14;
    CHECK(!passes(c));
    c = Counts{}; c.second = 13;         CHECK(!passes(c));
    c = Counts{}; c.secondManifest = 13; CHECK(!passes(c));
    c = Counts{}; c.existing = 13;       CHECK(!passes(c));
    c = Counts{}; c.replaced = 13;       CHECK(!passes(c));
    c = Counts{}; c.indexed = 14;        CHECK(!passes(c));  // no index container
    c = Counts{}; c.declared = 13;       CHECK(!passes(c));
    c = Counts{}; c.notOpen = 12;        CHECK(!passes(c));
    c.tables = c.secondManifest = c.declared = 11;           // fewer than the MCC tables
    c.first = c.existing = c.second = c.replaced = 13;
    c.indexed = 14; c.notOpen = 10;
    CHECK(!passes(c));

    std::printf("workspace_persistence_grader: %d checks, %d failed\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
