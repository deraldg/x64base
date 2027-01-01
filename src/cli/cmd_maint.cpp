// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// cmd_maint.cpp
// DotTalk++ native MAINT command
// Read-only guide to repository maintenance and development controls.
//
// @dottalk.usage v1
// owner: DOT|MAINT
// command: MAINT
// category: maintenance
// status: experimental
// noargs: report
// effect: report
// mutates: none
// risk: READ_ONLY
// usage-access: MAINT USAGE
// summary: Inspect DotTalk++ maintenance lanes, cookbooks, status, AI Portal onboarding, contracts, and protected-system boundaries.
// syntax: MAINT [USAGE|STATUS|LANES|COOKBOOK|BOUNDARY|BBOX|DOCS|GUI|AI [USAGE|STATUS|DASHBOARD|ASSIMILATE|INTAKE|GATES|VISIBILITY]|CONTRACTS [USAGE|STATUS|SCAN|REGISTRY|INTAKE|DRIFT|GATES]]
// usage: MAINT
// usage: MAINT USAGE
// usage: MAINT STATUS
// usage: MAINT LANES
// usage: MAINT COOKBOOK
// usage: MAINT BOUNDARY                     (alias: BOUNDARIES)
// usage: MAINT BBOX                         (alias: BLACKBOX)
// usage: MAINT DOCS                         (aliases: DOCUMENTS, DOCUMENTATION)
// usage: MAINT GUI                          (aliases: UI, UIS)
// usage: MAINT AI                           (aliases: AIFRIENDLY, AI-FRIENDLY, AI_FRIENDLY)
// usage: MAINT AI USAGE
// usage: MAINT AI STATUS
// usage: MAINT AI DASHBOARD
// usage: MAINT AI ASSIMILATE                (aliases: ASSIMILATION, BOOK,
//                                            PORTAL, ONBOARD, ONBOARDING)
// usage: MAINT AI INTAKE                    (alias: QUEUE)
// usage: MAINT AI GATES
// usage: MAINT AI VISIBILITY                (alias: VISIBLE)
// usage: MAINT CONTRACTS                    (alias: CONTRACT)
// usage: MAINT CONTRACTS USAGE
// usage: MAINT CONTRACTS STATUS
// usage: MAINT CONTRACTS SCAN
// usage: MAINT CONTRACTS REGISTRY
// usage: MAINT CONTRACTS INTAKE
// usage: MAINT CONTRACTS DRIFT
// usage: MAINT CONTRACTS GATES
// note: MAINT is a read-only guide. It lists references and does not inspect live repository state.
// note: MAINT does not run maintenance scripts or mutate HELP, CMDHELPCHK, DBFs, source, runtime scripts, or publications.
// note: MAINT AI describes AI Portal startup, handoffs, intake, and review.
// note: MAINT AI does not launch the portal or authorize changes.
// note: MAINT CONTRACTS lists documents and tools. It does not run the scanner or edit the registry.
// note: MAINT explains the maintenance/SDLC control surface; BBOX teaches the Blackbox model.
// note: BOOK is an alias of ASSIMILATE. Both refer to the startup order in AI_README.md.
// related: BBOX
// related: CMDHELP
// related: DDICT
// related: MANUAL
// @dottalk.end
//
// @dottalk.location v1
// id: DOTSRC-DOTTALKPP-CLI-CMD-MAINT
// home: src/cli
// canonical-path: src/cli/cmd_maint.cpp
// project: dottalkpp
// role: command-implementation
// @dottalk.end

#include "xbase.hpp"
#include "cli/command_output.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <unordered_map>

namespace {

using dottalk::helpdata::MessageId;

std::string trim_copy(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return std::string();
    }
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string upper_copy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return value;
}

bool starts_with_word(const std::string& text, const std::string& word) {
    return text == word || text.rfind(word + " ", 0) == 0;
}

std::string after_first_word(const std::string& text) {
    const auto pos = text.find(' ');
    if (pos == std::string::npos) {
        return std::string();
    }
    return trim_copy(text.substr(pos + 1));
}

void print_usage() {
    cli::cmdout::print_message(MessageId::MaintUsageText);
}

void print_status() {
    cli::cmdout::print_message(MessageId::MaintStatusText);
}

void print_lanes() {
    cli::cmdout::print_message(MessageId::MaintLanesText);
}

void print_cookbook() {
    cli::cmdout::print_message(MessageId::MaintCookbookText);
}

void print_boundary() {
    cli::cmdout::print_message(MessageId::MaintBoundaryText);
}

void print_bbox_relation() {
    cli::cmdout::print_message(MessageId::MaintBboxRelationText);
}

void print_docs() {
    cli::cmdout::print_message(MessageId::MaintDocsText);
}

void print_gui() {
    cli::cmdout::print_message(MessageId::MaintGuiText);
}

void print_ai_usage() {
    cli::cmdout::print_message(MessageId::MaintAiUsageText);
}

// Optional reference paths are display data. Translations own the prose.
const std::unordered_map<std::string, std::string>& ai_reference_paths() {
    static const std::unordered_map<std::string, std::string> paths{
        {"readme", "AI_README.md"},
        {"portal", "AI_PORTAL.md"},
        {"portal_script", "labtalk/portal/labtalk_portal.py"},
        {"registry", "labtalk/registries/ai_portal.yaml"},
        {"guidance", "labtalk/ai_portal"},
        {"reference", "docs/ai-friendly"},
        {"dashboard", "docs/ai-friendly/AI_FRIENDLY_DASHBOARD_V1.md"},
        {"snapshot", "labtalk/ai_portal/TIER0_STATE.md"},
        {"verify", "labtalk/ai_portal/generate_tier0_state.py"},
        {"seed", "labtalk/ai_portal/AI_TIER1_SEED_V1.md"},
        {"laws", "labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md"},
        {"checklist", "labtalk/ai_portal/LOCAL_ACCESS_AGENT_CHECKLIST_V1.md"},
        {"queue", "docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md"},
    };
    return paths;
}

void print_ai_status() {
    cli::cmdout::print_message(MessageId::MaintAiStatusText, ai_reference_paths());
}

void print_ai_dashboard() {
    cli::cmdout::print_message(MessageId::MaintAiDashboardText, ai_reference_paths());
}

void print_ai_assimilate() {
    cli::cmdout::print_message(MessageId::MaintAiAssimilateText, ai_reference_paths());
}

void print_ai_intake() {
    cli::cmdout::print_message(MessageId::MaintAiIntakeText, ai_reference_paths());
}

void print_ai_gates() {
    cli::cmdout::print_message(MessageId::MaintAiGatesText);
}

void print_ai_visibility() {
    cli::cmdout::print_message(MessageId::MaintAiVisibilityText, ai_reference_paths());
}

void print_ai(const std::string& topic) {
    const std::string subtopic = upper_copy(after_first_word(topic));

    if (subtopic.empty() || subtopic == "STATUS") {
        print_ai_status();
        return;
    }
    if (subtopic == "USAGE" || subtopic == "HELP" || subtopic == "?") {
        print_ai_usage();
        return;
    }
    if (subtopic == "DASHBOARD") {
        print_ai_dashboard();
        return;
    }
    if (subtopic == "ASSIMILATE" || subtopic == "ASSIMILATION" || subtopic == "BOOK" ||
        subtopic == "PORTAL" || subtopic == "ONBOARD" || subtopic == "ONBOARDING") {
        print_ai_assimilate();
        return;
    }
    if (subtopic == "INTAKE" || subtopic == "QUEUE") {
        print_ai_intake();
        return;
    }
    if (subtopic == "GATES") {
        print_ai_gates();
        return;
    }
    if (subtopic == "VISIBILITY" || subtopic == "VISIBLE") {
        print_ai_visibility();
        return;
    }

    cli::cmdout::print_prefixed_message(
        "MAINT", MessageId::MaintAiUnknownTopic, {{"topic", subtopic}});
    print_ai_usage();
}

void print_contracts_usage() {
    cli::cmdout::print_message(MessageId::MaintContractsUsageText);
}

void print_contracts_status() {
    cli::cmdout::print_message(MessageId::MaintContractsStatusText);
}

void print_contracts_scan() {
    cli::cmdout::print_message(MessageId::MaintContractsScanText);
}

void print_contracts_registry() {
    cli::cmdout::print_message(MessageId::MaintContractsRegistryText);
}

void print_contracts_intake() {
    cli::cmdout::print_message(MessageId::MaintContractsIntakeText);
}

void print_contracts_drift() {
    cli::cmdout::print_message(MessageId::MaintContractsDriftText);
}

void print_contracts_gates() {
    cli::cmdout::print_message(MessageId::MaintContractsGatesText);
}

void print_contracts(const std::string& topic) {
    const std::string subtopic = upper_copy(after_first_word(topic));

    if (subtopic.empty() || subtopic == "STATUS") {
        print_contracts_status();
        return;
    }
    if (subtopic == "USAGE" || subtopic == "HELP" || subtopic == "?") {
        print_contracts_usage();
        return;
    }
    if (subtopic == "SCAN") {
        print_contracts_scan();
        return;
    }
    if (subtopic == "REGISTRY") {
        print_contracts_registry();
        return;
    }
    if (subtopic == "INTAKE") {
        print_contracts_intake();
        return;
    }
    if (subtopic == "DRIFT") {
        print_contracts_drift();
        return;
    }
    if (subtopic == "GATES") {
        print_contracts_gates();
        return;
    }

    cli::cmdout::print_prefixed_message(
        "MAINT", MessageId::MaintContractsUnknownTopic, {{"topic", subtopic}});
    print_contracts_usage();
}

} // namespace

void cmd_MAINT(xbase::DbArea& area, std::istringstream& iss) {
    (void)area;

    std::string rest;
    std::getline(iss, rest);
    const std::string topic = upper_copy(trim_copy(rest));

    if (topic.empty() || topic == "STATUS") {
        print_status();
        return;
    }
    if (topic == "USAGE" || topic == "HELP") {
        print_usage();
        return;
    }
    if (topic == "LANES") {
        print_lanes();
        return;
    }
    if (topic == "COOKBOOK" || topic.rfind("COOKBOOK ", 0) == 0) {
        print_cookbook();
        return;
    }
    if (topic == "BOUNDARY" || topic == "BOUNDARIES") {
        print_boundary();
        return;
    }
    if (topic == "BBOX" || topic == "BLACKBOX") {
        print_bbox_relation();
        return;
    }
    if (topic == "DOCS" || topic == "DOCUMENTS" || topic == "DOCUMENTATION") {
        print_docs();
        return;
    }
    if (topic == "GUI" || topic == "UIS" || topic == "UI") {
        print_gui();
        return;
    }
    if (starts_with_word(topic, "AI") || starts_with_word(topic, "AIFRIENDLY") ||
        starts_with_word(topic, "AI-FRIENDLY") || starts_with_word(topic, "AI_FRIENDLY")) {
        print_ai(topic);
        return;
    }
    if (starts_with_word(topic, "CONTRACTS") || starts_with_word(topic, "CONTRACT")) {
        print_contracts(topic);
        return;
    }

    cli::cmdout::print_prefixed_message(
        "MAINT",
        MessageId::MaintUnknownTopic,
        {{"topic", trim_copy(rest)}});
}
