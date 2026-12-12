// @dottalk.file v1
// subsystem: cli
// layer: validation
// owns: workspace persistence transcript grading
// project: project.x64base.runtime
// lane: regression-process-groups-output
// owner: member.ai.codex
// status: supported
#pragma once
#include <sstream>
#include <string>
#include <vector>

namespace cli::workspace_persistence {
struct Contract {
    const char* name;
    const char* fence;
    const char* prefix;
    std::vector<std::string> markers;
    std::vector<std::string> evidence;
};
inline const std::vector<Contract>& contracts() {
    static const std::vector<Contract> result = {
        {"WORKSPACE_MEMO", "WORKSPACE-MEMO-PROOF", "WM_", {"WM_G1_fixture_child_has_order6_line11", "WM_T1_child_follows_parent_top", "WM_T2_child_follows_parent_bottom", "WM_T3_child_line_is_order6_line1", "WM_T4_walkers_agree_over_memo_restored_graph"}, {"WORKSPACE SAVE: wrote memo 'wm_regress'", "oracle byte-compare OK", "WORKSPACE LOAD: memo 'wm_regress'", "WORKSPACE LOAD: restored 2 area(s) and 1 relation(s)."}},
        {"WORKSPACE_V3", "WS-V3-PROOF", "V3_", {"V3_T1_selflocated_students_row"}, {"WORKSPACE SAVE: wrote memo 'v3_regress'", "oracle byte-compare OK", "WORKSPACE LOAD: memo 'v3_regress'", "WORKSPACE LOAD: restored 2 area(s) and 0 relation(s) (+ 2 cursor(s))."}},
        {"WORKSPACE_RAM", "WS-RAM-HYDRATE", "HYD_", {"HYD_T1_students_in_ram"}, {"WORKSPACE SAVE: wrote memo 'ram_hydrate_src'", "oracle byte-compare OK", "WORKSPACE LOAD: restored 2 area(s) and 0 relation(s) (+ 2 cursor(s)).", "WORKSPACE HYDRATE: memo 'ram_hydrate_src' -> RAM:", "[mounted]"}},
        {"WORKSPACE_SESSION", "WS-SESSION-PROOF", "SS_", {"SS_G1_parent_fixture_at_bottom", "SS_G2_relation_live_before_the_save", "SS_T1_parent_restored_at_bottom", "SS_T2_child_slaved_after_restore"}, {"WORKSPACE SAVE: wrote memo 'sess_regress'", "oracle byte-compare OK", "WORKSPACE LOAD: memo 'sess_regress'", "WORKSPACE LOAD: restored 2 area(s) and 1 relation(s) (+ 2 cursor(s))."}},
        {"WORKSPACE_WRITEBACK", "WS-WRITEBACK-PROOF", "WB_", {"WB_T1_values_survive_round_trip", "WB_T2_count_survives", "WB_T3_memo_sidecar_made_the_trip", "WB_T4_second_table_intact", "WB_G1_sentinel_planted", "WB_T7_refusal_wrote_nothing", "WB_T8_confirm_replaced", "WB_T9_wbak_holds_prior", "WB_T10_index_container_landed", "WB_T11_mirror_usable_after_rebuild", "WB_T5_shortfall_refused", "WB_T6_aborted_target_absent"}, {"WORKSPACE WRITEBACK: 15 file(s),", "existing file(s) would be REPLACED", "replaced, .__wbak kept", "WORKSPACE WRITEBACK: 27 file(s),", "WORKSPACE WRITEBACK: ABORTED -- the posture declares 13 table(s); 12 are not open:", "Nothing was written."}}
    };
    return result;
}
// @dottalk.contract v1
// Pure validation of routed output. Each assertion and fence occurs exactly
// once, in order; operation evidence must occur inside the proof fences.
// Returns false with a diagnostic for unknown specs or incomplete proofs.
inline bool validate(const std::string& name, const std::string& transcript,
                     std::string& reason) {
    const Contract* contract = nullptr;
    for (const auto& c : contracts()) if (name == c.name) contract = &c;
    if (!contract) { reason = "unknown workspace spec"; return false; }
    const auto& c = *contract;
    const std::string begin = std::string(c.fence) + "-BEGIN";
    const std::string end = std::string(c.fence) + "-END";
    int state = 0;
    std::vector<std::string> actual;
    std::string body, line;
    std::istringstream input(transcript);
    while (std::getline(input, line)) {
        auto first = line.find_first_not_of(" \t\r");
        line = first == std::string::npos ? "" : line.substr(first);
        while (line.rfind(". ", 0) == 0) line.erase(0, 2);
        auto last = line.find_last_not_of(" \t\r");
        line = last == std::string::npos ? "" : line.substr(0, last + 1);
        if (line == begin) {
            if (state != 0) { reason = "duplicate or misplaced begin fence"; return false; }
            state = 1;
        } else if (line == end) {
            if (state != 1) { reason = "duplicate or misplaced end fence"; return false; }
            state = 2;
        } else if (line.rfind(c.prefix, 0) == 0) {
            if (state != 1) { reason = "assertion outside proof fences"; return false; }
            actual.push_back(line);
        }
        if (state == 1) body += line + "\n";
    }
    if (state != 2) { reason = "missing proof fences"; return false; }
    if (actual.size() != c.markers.size()) {
        reason = "missing, extra, or duplicate assertion"; return false;
    }
    for (std::size_t i = 0; i < actual.size(); ++i) {
        if (actual[i] != c.markers[i] + ":.T.") {
            reason = "false, malformed, or reordered assertion: " + c.markers[i]; return false;
        }
    }
    std::size_t pos = 0;
    for (const auto& evidence : c.evidence) {
        pos = body.find(evidence, pos);
        if (pos == std::string::npos) { reason = "missing operation evidence: " + evidence; return false; }
        pos += evidence.size();
    }
    reason = std::to_string(actual.size()) + " exact true assertions and operation evidence";
    return true;
}
} // namespace cli::workspace_persistence
