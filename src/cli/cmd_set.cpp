// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_set.cpp
// FoxPro-style SET command router for DotTalk++

// @dottalk.usage v1
// owner: DOT|SET
// command: SET
// category: settings
// status: supported
// noargs: usage
// effect: mixed
// mutates: settings output-routing table-buffer order-state filter-state relation-state path-state errorstop-policy
// usage-access: SET USAGE
// summary:
//   General SET dispatcher for session settings, output routing, table buffering,
//   paths, case/near behavior, and index/order/filter/relation subcommands.
//
// usage:
//   SET
//   SET USAGE
//   SET TABLE BUFFER ON
//   SET TABLE BUFFER OFF
//   SET TABLE BUFFER ON ALL
//   SET TABLE BUFFER OFF ALL
//   SET CONSOLE ON
//   SET CONSOLE OFF
//   SET PRINT ON
//   SET PRINT OFF
//   SET PRINT TO <file>
//   SET DEVICE TO SCREEN
//   SET DEVICE TO FILE <path>
//   SET DEVICE TO PRINTER
//   SET DEVICE TO NULL
//   SET ALTERNATE ON
//   SET ALTERNATE OFF
//   SET ALTERNATE TO <file>
//   SET TALK ON
//   SET TALK OFF
//   SET VERBOSE
//   SET VERBOSE ON
//   SET VERBOSE OFF
//   SET ECHO ON
//   SET ECHO OFF
//   SET PAGING ON
//   SET PAGING OFF
//   SET WRAP ON
//   SET WRAP OFF
//   SET DELETED ON
//   SET DELETED OFF
//   SET INDEXTXN
//   SET INDEXTXN ON
//   SET INDEXTXN OFF
//   SET TXNABORT
//   SET TXNABORT ON
//   SET TXNABORT OFF
//   SET INDEXENGINE
//   SET INDEXENGINE TO SORTED
//   SET INDEXENGINE TO BPTREE
//   SET CASE ON
//   SET CASE OFF
//   SET NEAR ON
//   SET NEAR OFF
//   SET EDITOR TO <value>
//   SET EDITOR TO DEFAULT
//   SET EDITOR TO OFF
//   SET LANGUAGE
//   SET LANGUAGE TO <locale|DEFAULT>
//   SET LOCALE
//   SET LOCALE TO <locale|DEFAULT>
//   SET LANGUAGE CHECK
//   SET LANGUAGE REPORT
//   SET LOCALE CHECK
//   SET LOCALE REPORT
//   SET PATH <slot> <path>
//   SET INDEX <args>
//   SET ORDER <args>
//   SET FILTER <args>
//   SET RELATION <args>
//   SET CNX <args>
//   SET CDX <args>
//   SET LMDB <args>
//   SET ERRORSTOP
//   SET ERRORSTOP TO OFF | WARNING | ERROR
//
// notes:
//   SET with no arguments shows usage.
//   SET USAGE shows usage without mutating settings.
//   SET PATH, INDEX, ORDER, FILTER, RELATION, CNX, CDX, and LMDB delegate to their command handlers.
//   Output routing settings mutate session output behavior only.
//   TABLE BUFFER toggles table buffering state for the current area or all open areas.
//   SET CASE and SET NEAR mutate expression/search behavior settings.
//   SET VERBOSE (default OFF) prints notes a command records but keeps quiet
//   by default -- today SQLSEL's 01S07 rounding notes (Derald 2026-12-09).
//   SET INDEXTXN (default ON since the 2026-12-11 owner ruling) has COMMIT keep
//   CDX/LMDB tags current incrementally, which SQLSEL's index-driven WHERE
//   relies on. OFF (or DOTTALK_INDEX_TXN=0/N/F at startup) restores the legacy
//   batch rebuild (BUILDLMDB / REBUILD / REINDEX) and SQLSEL scans instead.
//   SET TXNABORT (default ON) has COMMIT in a script refuse and roll back a SQL
//   transaction in which a line failed. OFF (or DOTTALK_TXN_ABORT=0 at startup)
//   saves the lines that worked.
//   SET INDEXENGINE (default SORTED) chooses the in-memory structure that keeps
//   a CNX order current for the session: SORTED (permutation, binary search) or
//   BPTREE (session B+tree, O(log n) per edit). Read when an order is attached;
//   files are identical either way (ruling B-i, 2026-12-13).
//   DOTTALK_INDEX_ENGINE=BPTREE at startup sets the initial value.
//   SET may mutate table-buffer, order, path, relation, filter, and output state depending on the option.
//   SET ERRORSTOP [TO] <severity> is the compatibility form of STOP_ON_ERROR; it sets the
//   DotScript stop-on-error threshold (OFF|WARNING|ERROR), mutating errorstop policy only,
//   and with no severity reports the current threshold.
//
// risk:
//   mutates_session_settings: yes
//   mutates_output_routing: CONSOLE PRINT DEVICE ALTERNATE ECHO PAGING WRAP
//   mutates_table_buffer_state: TABLE BUFFER
//   mutates_path_state: PATH
//   mutates_index_order_state: INDEX ORDER CNX CDX LMDB
//   mutates_filter_state: FILTER
//   mutates_relation_state: RELATION RELATIONS
//   mutates_errorstop_policy: ERRORSTOP
//   mutates_table_data: no direct table-data mutation
//
// related:
//   SETPATH
//   SETINDEX
//   SETORDER
//   SETFILTER
//   SET_RELATION
//   SETCASE
//   SETNEAR
//   STOP_ON_ERROR
//

#include "workarea_util.hpp"
#include "xbase.hpp"
#include "xbase/workspace_membership.hpp"   // SET RECURSION (AIF-078 stage 3)
#include "xindex/index_engine.hpp"   // SET INDEXENGINE (B+tree reuse step 3)
#if DOTTALK_HAS_XINDEX
#include "xindex/attach.hpp"           // B-j: the current area's engine + pin
#endif

#include <algorithm>
#include <cctype>
#include <iterator>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "cli/command_output.hpp"
#include "xbase/x64_blob_limits.hpp"   // SET BLOBMAX (DQ-0084 B1)
#include "cli/output_router.hpp"
#include "cli/settings.hpp"
#include "xbase_locks.hpp"   // SET REPROCESS (ruling C-k)
#include "sqlsel/mode.hpp"
#include "sqlsel_statement.hpp"
#include "xbase_error_context.hpp"   // SET ERRORSTOP -> stop_on_error[severity]
#include "cli/table_state.hpp"
#include "cli/xcol_store.hpp"        // SET COLUMNAR (columnar C2b-1)
#include "cli/memory_budget.hpp"     // SET MEMORY (memory budget B3, DQ-0260)

#include "help/message_catalog.hpp"
#include "help/helpdata_messages.hpp"

// ---- Forward declarations ---------------------------------------------------
#if DOTTALK_HAS_XINDEX
void cmd_SETINDEX      (xbase::DbArea&, std::istringstream&);
void cmd_SETORDER      (xbase::DbArea&, std::istringstream&);
#endif
void cmd_SETFILTER     (xbase::DbArea&, std::istringstream&);
void cmd_SET_UNIQUE    (xbase::DbArea&, std::istringstream&);
void cmd_SET_AUTOINC   (xbase::DbArea&, std::istringstream&);
void cmd_SET_RELATION  (xbase::DbArea&, std::istringstream&);
void cmd_SET_RELATIONS (xbase::DbArea&, std::istringstream&);
void cmd_SETCASE       (xbase::DbArea&, std::istringstream&);
void cmd_SETNEAR       (xbase::DbArea&, std::istringstream&);
void cmd_SETPATH       (xbase::DbArea&, std::istringstream&);
void cmd_SETTIMER      (xbase::DbArea&, std::istringstream&);
void cmd_PRN           (xbase::DbArea&, std::istringstream&);

#if DOTTALK_HAS_XINDEX
void cmd_SETCNX        (xbase::DbArea&, std::istringstream&);
#endif
#if DOTTALK_WITH_INDEX
void cmd_SETCDX        (xbase::DbArea&, std::istringstream&);
void cmd_SETLMDB       (xbase::DbArea&, std::istringstream&);
#endif

extern "C" xbase::XBaseEngine* shell_engine();

namespace {

static inline std::string up_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

static inline std::string ltrim_copy(std::string s) {
    std::size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}

static inline std::string rtrim_copy(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
    return s;
}

static inline std::string trim_copy(std::string s) {
    return rtrim_copy(ltrim_copy(std::move(s)));
}

static inline bool normalize_message_locale(std::string value, std::string& out_locale) {
    value = trim_copy(std::move(value));
    std::replace(value.begin(), value.end(), '_', '-');

    const std::string u = up_copy(value);

    if (u.empty() || u == "DEFAULT") {
        out_locale = "en-US";
        return true;
    }

    if (u == "EN" || u == "EN-US") {
        out_locale = "en-US";
        return true;
    }

    if (u == "ES" || u == "ES-ES") {
        out_locale = "es";
        return true;
    }

    if (u == "FR" || u == "FR-FR") {
        out_locale = "fr";
        return true;
    }

    if (u == "DE" || u == "DE-DE") {
        out_locale = "de";
        return true;
    }

    if (u == "IT" || u == "IT-IT") {
        out_locale = "it";
        return true;
    }

    return false;
}

static std::string join_strings(const std::vector<std::string>& values) {
    std::ostringstream oss;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i) {
            oss << ", ";
        }
        oss << values[i];
    }
    return oss.str();
}

static std::string localized_yes_no(bool value) {
    return cli::cmdout::message_text(
        value ? dottalk::helpdata::MessageId::AboutYes
              : dottalk::helpdata::MessageId::AboutNo);
}

static std::string localized_none() {
    return cli::cmdout::message_text(dottalk::helpdata::MessageId::AboutNone);
}

static std::string display_or_none(const std::string& value) {
    return value.empty() ? localized_none() : value;
}

static std::string localized_validation_status(bool ok) {
    return cli::cmdout::message_text(
        ok ? dottalk::helpdata::MessageId::SetMessageCatalogValidationGreenLabel
           : dottalk::helpdata::MessageId::SetMessageCatalogValidationIssuesFoundLabel);
}

static void print_message_catalog_status() {
    const auto issues = dottalk::helpdata::validate_message_catalog();
    const auto locales = dottalk::helpdata::available_locales();

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetMessageCatalogValidationStatusText,
        {
            {"status", localized_validation_status(issues.empty())},
            {"message_count", std::to_string(dottalk::helpdata::all_messages().size())},
            {"text_row_count", std::to_string(dottalk::helpdata::all_message_texts().size())},
            {"locales", join_strings(locales)},
            {"issue_count", std::to_string(issues.size())}
        });

    for (const auto& issue : issues) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetMessageCatalogValidationIssueRowText,
            {
                {"code", issue.code},
                {"key", issue.message_key},
                {"locale", issue.locale},
                {"detail", issue.detail}
            });
    }
}

static void print_message_catalog_report(const std::string& locale_filter = std::string()) {
    auto& out = cli::OutputRouter::instance().out();

    const auto& messages = dottalk::helpdata::all_messages();
    const auto& texts = dottalk::helpdata::all_message_texts();
    const auto locales = dottalk::helpdata::available_locales();
    const auto issues = dottalk::helpdata::validate_message_catalog();

    std::string normalized_filter;
    if (!trim_copy(locale_filter).empty()) {
        normalized_filter = dottalk::helpdata::normalize_locale(locale_filter);
    }

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetMessageCatalogReportHeaderText,
        {
            {"message_count", std::to_string(messages.size())},
            {"text_row_count", std::to_string(texts.size())},
            {"locales", join_strings(locales)},
            {"issue_count", std::to_string(issues.size())}
        });

    if (!normalized_filter.empty()) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetMessageCatalogReportLocaleFilterLine,
            {{"locale", normalized_filter}});
    }

    out << "\n";
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetMessageCatalogReportSystemMessagesTitle);
    for (const auto& message : messages) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetMessageCatalogReportMessageRow,
            {
                {"key", message.key ? message.key : ""},
                {"owner", message.owner ? message.owner : ""},
                {"category", message.category ? message.category : ""},
                {"severity", message.severity ? message.severity : ""}
            });
    }

    out << "\n";
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetMessageCatalogReportSystemMessageTextTitle);
    for (const auto& message : messages) {
        std::string rendered_locales;
        bool any = false;
        for (const auto& text : texts) {
            if (text.id != message.id) {
                continue;
            }
            const std::string locale = text.locale ? text.locale : "";
            if (!normalized_filter.empty() && locale != normalized_filter) {
                continue;
            }
            rendered_locales += any ? ", " : " ";
            rendered_locales += locale;
            any = true;
        }
        if (!any) {
            rendered_locales = " ";
            rendered_locales += cli::cmdout::message_text(
                dottalk::helpdata::MessageId::SetMessageCatalogReportNoMatchingTextRows);
        }
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetMessageCatalogReportTextRow,
            {
                {"key", message.key ? message.key : ""},
                {"value", rendered_locales}
            });
    }
}

static void print_language_status(const std::string& current_locale) {
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetLanguageStatusText,
        {{"locale", current_locale}});
}

static inline std::string rest(std::istringstream& iss) {
    return std::string(std::istreambuf_iterator<char>(iss),
                       std::istreambuf_iterator<char>());
}

static inline bool parse_on_off(const std::string& tok, bool& out) {
    const std::string u = up_copy(tok);
    if (u == "ON")  { out = true;  return true; }
    if (u == "OFF") { out = false; return true; }
    return false;
}


// MSG-022E BEGIN message catalog provider status helper
static const char* message_catalog_mode_name(dottalk::helpdata::MessageCatalogMode mode) {
    switch (mode) {
        case dottalk::helpdata::MessageCatalogMode::ActiveDbf:
            return "active_dbf";
        case dottalk::helpdata::MessageCatalogMode::Auto:
            return "auto";
        case dottalk::helpdata::MessageCatalogMode::CompiledFallback:
        default:
            return "compiled_fallback";
    }
}

static void print_message_catalog_provider_status() {
    const auto status = dottalk::helpdata::active_message_catalog_status();

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetMessageCatalogProviderStatusText,
        {
            {"mode", message_catalog_mode_name(status.mode)},
            {"present", localized_yes_no(status.active_catalog_present)},
            {"loaded", localized_yes_no(status.active_catalog_loaded)},
            {"message_count", std::to_string(status.message_count)},
            {"text_row_count", std::to_string(status.text_row_count)},
            {"dbf_dir", display_or_none(status.active_dbf_dir)},
            {"indexes_dir", display_or_none(status.active_indexes_dir)},
            {"lmdb_dir", display_or_none(status.active_lmdb_dir)},
            {"detail", display_or_none(status.detail)}
        });
}
// MSG-022E END message catalog provider status helper

// MSG-022H BEGIN SET LANGUAGE active message emission helper
static void print_language_active_message_emission_check(const std::string& current_locale) {
    const auto status = dottalk::helpdata::active_message_catalog_status();
    const std::string text =
        dottalk::helpdata::format_message_catalog(current_locale, "HELP_HINT_COMMAND");

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetLanguageActiveMessageEmissionText,
        {
            {"locale", current_locale},
            {"mode", message_catalog_mode_name(status.mode)},
            {"loaded", localized_yes_no(status.active_catalog_loaded)},
            {"text", text.empty() ? localized_none() : text}
        });
}
// MSG-022H END SET LANGUAGE active message emission helper


// MSG-022O BEGIN routing proof mode helper
static bool message_routing_proof_enabled() {
    return dottalk::helpdata::message_routing_proof_enabled();
}

static void set_message_routing_proof_enabled(bool enabled) {
    dottalk::helpdata::set_message_routing_proof_enabled(enabled);
}


// MSG-022Y BEGIN SET MESSAGE PROOF status text catalog routing helpers
static bool msg22y_unresolved_message_text(const std::string& text, const std::string& symbol) {
    return text.empty() || text == symbol;
}

static std::string msg22y_current_message_locale() {
    const std::string locale = cli::Settings::instance().message_locale;
    return locale.empty() ? std::string("en-US") : locale;
}

static std::string msg22y_message_proof_mode_status(const std::string& mode) {
    const std::string symbol = "MESSAGE_PROOF_MODE_STATUS";
    const std::string locale = msg22y_current_message_locale();
    std::unordered_map<std::string, std::string> args;
    args["mode"] = mode;
    const std::string routed = dottalk::helpdata::format_message_catalog(symbol, locale, args);
    if (!msg22y_unresolved_message_text(routed, symbol)) {
        return routed;
    }

    // Preserve the English invariant prefix so existing regression checks and
    // scripts can continue to recognize proof-mode transitions after this seam
    // is routed. Localized suffixes make the active locale visible without
    // breaking the long-lived diagnostic contract.
    if (locale == "es") {
        return std::string("Message routing proof mode: ") + mode +
               " / Modo de prueba de enrutamiento de mensajes: " + mode;
    }
    if (locale == "fr") {
        return std::string("Message routing proof mode: ") + mode +
               " / Mode de preuve du routage des messages : " + mode;
    }
    if (locale == "de") {
        return std::string("Message routing proof mode: ") + mode +
               " / Nachrichten-Routing-Pruefmodus: " + mode;
    }
    if (locale == "it") {
        return std::string("Message routing proof mode: ") + mode +
               " / Modalita prova instradamento messaggi: " + mode;
    }
    return std::string("Message routing proof mode: ") + mode;
}

static std::string msg22y_message_proof_boundary_note() {
    const std::string symbol = "MESSAGE_PROOF_BOUNDARY_NOTE";
    const std::string locale = msg22y_current_message_locale();
    const std::unordered_map<std::string, std::string> args;
    const std::string routed = dottalk::helpdata::format_message_catalog(symbol, locale, args);
    if (!msg22y_unresolved_message_text(routed, symbol)) {
        return routed;
    }

    // Preserve the no-writeback tokens exactly; the regression pack depends on
    // them and they are also the safety contract users should see.
    const std::string invariant =
        "boundary: proof mode changes runtime diagnostic state only; "
        "no DBF/CDX/LMDB mutation; no runtime writeback";

    if (locale == "es") {
        return invariant + " / limite: el modo de prueba solo cambia el estado diagnostico";
    }
    if (locale == "fr") {
        return invariant + " / limite : le mode de preuve ne change que l'etat diagnostique";
    }
    if (locale == "de") {
        return invariant + " / Grenze: Der Pruefmodus aendert nur den Diagnosestatus";
    }
    if (locale == "it") {
        return invariant + " / confine: la modalita prova cambia solo lo stato diagnostico";
    }
    return invariant;
}
// MSG-022Y END SET MESSAGE PROOF status text catalog routing helpers

static void print_message_proof_status() {
    // MSG-022Y ROUTED SET MESSAGE PROOF status text
    const std::string mode = dottalk::helpdata::message_routing_proof_enabled() ? "on" : "off";
    cli::cmdout::print_line(msg22y_message_proof_mode_status(mode));
    cli::cmdout::print_line(msg22y_message_proof_boundary_note());
}

static void handle_set_message_proof(std::istringstream& args) {
    std::string mode;
    args >> mode;
    const std::string up = up_copy(mode);

    if (up == "ON") {
        set_message_routing_proof_enabled(true);
        print_message_proof_status();
        return;
    }

    if (up == "OFF") {
        set_message_routing_proof_enabled(false);
        print_message_proof_status();
        return;
    }

    if (up == "CHECK" || up == "STATUS" || up.empty()) {
        print_message_proof_status();
        return;
    }

    cli::cmdout::print_message(dottalk::helpdata::MessageId::SetMessageProofUsageText);
}
// MSG-022O END routing proof mode helper


// MSG-022I-B BEGIN controlled message emit helper
static void print_message_emit_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SetMessageEmitUsageText);
}

static void message_replace_all(std::string& text, const std::string& needle, const std::string& value) {
    if (needle.empty()) {
        return;
    }

    std::string::size_type pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        text.replace(pos, needle.size(), value);
        pos += value.size();
    }
}

static bool message_apply_single_placeholder_arg(std::string& text,
                                                 const std::string& arg_name,
                                                 const std::string& arg_value) {
    if (arg_name.empty()) {
        return false;
    }

    const std::string lower_token = "{" + arg_name + "}";
    std::string upper_name = arg_name;
    for (char& ch : upper_name) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    const std::string upper_token = "{" + upper_name + "}";

    const bool had_lower = text.find(lower_token) != std::string::npos;
    const bool had_upper = text.find(upper_token) != std::string::npos;

    message_replace_all(text, lower_token, arg_value);
    message_replace_all(text, upper_token, arg_value);

    return had_lower || had_upper;
}

static void handle_set_message_emit(std::istringstream& args, const std::string& default_locale) {
    std::string symbol;
    args >> symbol;
    if (symbol.empty()) {
        print_message_emit_usage();
        return;
    }

    std::string locale = default_locale.empty()
        ? std::string("en-US")
        : default_locale;

    std::string arg_name;
    std::string arg_value;

    std::string tok;
    while (args >> tok) {
        const std::string up = up_copy(tok);
        if (up == "LOCALE" || up == "LANGUAGE" || up == "TO") {
            std::string value;
            args >> value;
            if (!value.empty()) {
                locale = value;
            }
            continue;
        }

        if (up == "ARG") {
            std::string name;
            std::string value;
            args >> name;
            args >> value;
            if (!name.empty() && !value.empty()) {
                arg_name = name;
                arg_value = value;
            }
            continue;
        }
    }

    const auto status = dottalk::helpdata::active_message_catalog_status();
    const std::string raw_text = dottalk::helpdata::format_message_catalog(locale, symbol);
    std::string text = raw_text;
    bool substituted = false;

    if (!arg_name.empty()) {
        substituted = message_apply_single_placeholder_arg(text, arg_name, arg_value);
    }

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetMessageEmitStatusText,
        {
            {"current_locale", locale},
            {"mode", message_catalog_mode_name(status.mode)},
            {"present", localized_yes_no(status.active_catalog_present)},
            {"loaded", localized_yes_no(status.active_catalog_loaded)},
            {"message_count", std::to_string(status.message_count)},
            {"text_row_count", std::to_string(status.text_row_count)},
            {"symbol", symbol},
            {"locale", locale},
            {"placeholder_arg", arg_name.empty() ? localized_none() : (arg_name + "=" + arg_value)},
            {"substituted", localized_yes_no(substituted)},
            {"text", text.empty() ? localized_none() : text},
            {"proof", localized_yes_no(status.active_catalog_loaded && !text.empty())}
        });
}
// MSG-022I-B END controlled message emit helper

static void print_set_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SetUsageText);
}

} // namespace

// USER PREF SET LANGUAGE accepts exactly what SET LANGUAGE accepts (cli/user_prefs.cpp).
bool message_locale_from_text(const std::string& text, std::string& locale) {
    return normalize_message_locale(text, locale);
}

void cmd_SET(xbase::DbArea& A, std::istringstream& args) {
    using cli::Settings;

    auto& S   = Settings::instance();
    auto& R   = cli::OutputRouter::instance();
    auto& out = R.out();

    std::string opt;
    if (!(args >> opt)) {
        print_set_usage();
        return;
    }
    opt = up_copy(opt);

    // @dottalk.subusage v1
    // parent: SET
    // sub: USAGE
    // aliases: HELP; ?
    // category: help
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Print the SET subcommand surface. Also the bare-SET behaviour:
    //   SET with no option prints the same text.
    // usage:
    //   SET
    //   SET USAGE
    //   SET HELP
    //   SET ?
    if (opt == "USAGE" || opt == "HELP" || opt == "?") {
        print_set_usage();
        return;
    }

    // @dottalk.subusage v1
    // parent: SET
    // sub: MODE
    // category: sql
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET MODE
    // summary:
    //   Select the session-only command language. Types and stored values are
    //   mode-invariant; SQL mode changes aliases and relation-command access.
    // usage:
    //   SET MODE
    //   SET MODE [TO] NATIVE|SQL|OTHER
    if (opt == "MODE") {
        std::string value;
        if (!(args >> value)) {
            out << "MODE: " << sqlsel::session_mode_name() << " (session only).\n";
            return;
        }
        value = up_copy(value);
        if (value == "TO") {
            if (!(args >> value)) {
                out << "SET MODE: expected NATIVE, SQL, or OTHER.\n";
                return;
            }
            value = up_copy(value);
        }
        std::string trailing;
        if (args >> trailing) {
            out << "SET MODE: unexpected trailing input '" << trailing << "'.\n";
            return;
        }
        if (sqlsel::transaction_active() && value != "SQL") {
            out << "SET MODE: COMMIT or ROLLBACK the active SQL transaction first.\n";
            return;
        }
        if (value == "NATIVE") sqlsel::set_session_mode(sqlsel::SessionMode::Native);
        else if (value == "SQL") sqlsel::set_session_mode(sqlsel::SessionMode::Sql);
        else if (value == "OTHER") sqlsel::set_session_mode(sqlsel::SessionMode::Other);
        else {
            out << "SET MODE: expected NATIVE, SQL, or OTHER (got '" << value << "').\n";
            return;
        }
        out << "MODE: " << sqlsel::session_mode_name()
            << " (session only; prompt and aliases updated).\n";
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET LANGUAGE / SET LOCALE
    // Selects the active message-rendering locale. This does not
    // localize command keywords; it selects message text templates.
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: LANGUAGE
    // aliases: LOCALE
    // category: locale
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Select the active message-rendering locale. Does NOT localize
    //   command keywords; it selects message text templates (AIF-066).
    //   Bare form reports current locale rather than erroring.
    // usage:
    //   SET LANGUAGE
    //   SET LANGUAGE [TO] <en-US|es|fr|de|it|DEFAULT>
    //   SET LANGUAGE CHECK|VALIDATE|CATALOG
    //   SET LANGUAGE REPORT|EXPORT [locale]
    //   SET LANGUAGE STATUS
    if (opt == "LANGUAGE" || opt == "LOCALE") {
        std::string tok;
        if (!(args >> tok)) {
            print_language_status(S.message_locale);
            return;
        }

        const std::string tok_up = up_copy(tok);
        if (tok_up == "CHECK" || tok_up == "VALIDATE" || tok_up == "CATALOG") {
            print_message_catalog_status();
            print_language_active_message_emission_check(S.message_locale);
            return;
        }
        if (tok_up == "REPORT" || tok_up == "EXPORT") {
            print_message_catalog_report(ltrim_copy(rest(args)));
            return;
        }
        if (tok_up == "STATUS") {
            print_language_status(S.message_locale);
            return;
        }

        std::string value;
        if (tok_up == "TO") {
            value = ltrim_copy(rest(args));
        } else {
            value = tok;
            const std::string tail = ltrim_copy(rest(args));
            if (!tail.empty()) {
                value += " ";
                value += tail;
            }
        }

        std::string normalized;
        if (!normalize_message_locale(value, normalized)) {
            // MSG-022Q BEGIN unsupported locale active provider routing
            {
                const auto msg_status = dottalk::helpdata::active_message_catalog_status();
                std::string routed_text;

                if (msg_status.active_catalog_loaded) {
                    routed_text = dottalk::helpdata::format_message_catalog(S.message_locale, "UNSUPPORTED_MESSAGE_LOCALE");
                    message_apply_single_placeholder_arg(routed_text, "locale", value);
                    message_apply_single_placeholder_arg(routed_text, "language", value);
                }

                if (!routed_text.empty()) {
                    out << routed_text << "\n";
                    if (message_routing_proof_enabled()) {
                        cli::cmdout::print_message(
                            dottalk::helpdata::MessageId::MessageRoutingProofLine,
                            {{"provider", "active_dbf"}, {"symbol", "UNSUPPORTED_MESSAGE_LOCALE"}});
                    }
                    print_language_status(S.message_locale);
                    return;
                }
            }
            // MSG-022Q END unsupported locale active provider routing
            out << dottalk::helpdata::format_message(
                       dottalk::helpdata::MessageId::UnsupportedMessageLocale,
                       {{"locale", value}},
                       S.message_locale)
                << "\n";
            print_language_status(S.message_locale);
            return;
        }

        S.message_locale = normalized;
    // MSG-022M BEGIN SET LANGUAGE active provider routing
    {
        const auto msg_status = dottalk::helpdata::active_message_catalog_status();
        std::string routed_text;

        if (msg_status.active_catalog_loaded) {
            routed_text = dottalk::helpdata::format_message_catalog(S.message_locale, "MESSAGE_LOCALE_SET");
            message_apply_single_placeholder_arg(routed_text, "locale", S.message_locale);
            message_apply_single_placeholder_arg(routed_text, "language", S.message_locale);
        }

        if (!routed_text.empty()) {
            auto& route_out = cli::OutputRouter::instance().out();
            route_out << routed_text << "\n";
            if (message_routing_proof_enabled()) {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::MessageRoutingProofLine,
                    {{"provider", "active_dbf"}, {"symbol", "MESSAGE_LOCALE_SET"}});
            }
            return;
        }
    }
    // MSG-022M END SET LANGUAGE active provider routing
        out << dottalk::helpdata::format_message(
                   dottalk::helpdata::MessageId::MessageLocaleSet,
                   {{"locale", S.message_locale}},
                   S.message_locale)
            << "\n";
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET TABLE BUFFER
    // ─────────────────────────────────────────────────────────────


// MSG-022E BEGIN SET MESSAGE CATALOG CHECK
    // @dottalk.subusage v1
    // parent: SET
    // sub: MESSAGE
    // category: messaging
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Inspect and exercise the message catalog: provider status,
    //   routing proof, and single-symbol emission for a given locale.
    // usage:
    //   SET MESSAGE CATALOG CHECK|STATUS
    //   SET MESSAGE PROOF <args>
    //   SET MESSAGE EMIT <symbol> [LOCALE <locale>]
    if (opt == "MESSAGE") {
        std::string sub1;
        args >> sub1;
        sub1 = up_copy(sub1);

        if (sub1 == "CATALOG") {
            std::string sub2;
            args >> sub2;
            sub2 = up_copy(sub2);

            if (sub2 == "CHECK" || sub2 == "STATUS") {
                print_message_catalog_provider_status();
                return;
            }

            print_message_emit_usage();
            return;
        }

        if (sub1 == "PROOF") {
            handle_set_message_proof(args);
            return;
        }

        if (sub1 == "EMIT") {
            handle_set_message_emit(args, S.message_locale);
            return;
        }

        print_message_emit_usage();
        return;
    }
    // MSG-022E END SET MESSAGE CATALOG CHECK



    // @dottalk.subusage v1
    // parent: SET
    // sub: TABLE
    // category: buffer
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Enable or disable table buffering for the current work area, or
    //   for every open area with ALL. Requires an engine; reports the
    //   area number it acted on.
    // usage:
    //   SET TABLE BUFFER ON|OFF
    //   SET TABLE BUFFER ON|OFF ALL
    if (opt == "TABLE") {
        std::string sub;
        args >> sub;
        sub = up_copy(sub);

        if (sub == "BUFFER") {
            std::string tok;
            args >> tok;

            bool on = false;
            if (!parse_on_off(tok, on)) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::SetTableBufferUsageText);
                return;
            }

            std::string scope;
            args >> scope;
            const bool all = (up_copy(scope) == "ALL");

            auto* eng = shell_engine();
            if (!eng) {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SetTableBufferEngineUnavailableText);
                return;
            }

            int changed = 0;

            if (all) {
                for (int i = 0; i < xbase::MAX_AREA; ++i) {
                    xbase::DbArea& area = eng->area(i);
                    if (area.filename().empty()) continue;

                    dottalk::table::set_enabled(i, on);
                    ++changed;
                }
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SetTableBufferAllStatusText,
                    {
                        {"state", on ? "ON" : "OFF"},
                        {"count", std::to_string(changed)}
                    });
                return;
            }

            // AIF-120 I1.1 sweep, 2026-08-22. Was a MAX_AREA pointer-identity
            // scan for a number DbArea::_engine_slot already carries.
            const int area0 = cli::slot_of_area(&A);

            if (area0 < 0) {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SetTableBufferCannotDetermineCurrentAreaText);
                return;
            }

            dottalk::table::set_enabled(area0, on);

            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SetTableBufferAreaStatusText,
                {
                    {"state", on ? "ON" : "OFF"},
                    {"area", std::to_string(area0)}
                });
            return;
        }

        cli::cmdout::print_message(dottalk::helpdata::MessageId::SetTableBufferUsageText);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET CONSOLE
    // Fox-style alias for PRN TO CONSOLE / PRN TO NULL
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: CONSOLE
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Fox-style alias for PRN TO CONSOLE / PRN TO NULL.
    // usage:
    //   SET CONSOLE ON|OFF
    if (opt == "CONSOLE") {
        std::string tok;
        args >> tok;

        bool on = (R.dest() == cli::OutputDest::Console);
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetConsoleUsageText);
            return;
        }

        if (on) {
            R.set_dest_console();
            R.console_note(cli::cmdout::message_text(
                dottalk::helpdata::MessageId::SetPrnConsoleNoteText));
        } else {
            R.console_note(cli::cmdout::message_text(
                dottalk::helpdata::MessageId::SetPrnNullNoteText));
            R.set_dest_null();
        }
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET PRINT
    // Fox-style alias for PRN TO FILE / PRN OFF
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: PRINT
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Fox-style alias for PRN TO FILE / PRN OFF. SET PRINT ON with no
    //   prior TO <file> reports that a file is required rather than
    //   silently doing nothing.
    // usage:
    //   SET PRINT ON|OFF
    //   SET PRINT TO <file>
    if (opt == "PRINT") {
        std::string tok;
        args >> tok;

        if (tok.empty()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetPrintUsageText);
            return;
        }

        const std::string u = up_copy(tok);

        if (u == "TO") {
            std::string tail = ltrim_copy(rest(args));
            if (tail.empty()) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::SetPrintToUsageText);
                return;
            }

            if (!R.set_dest_file(tail)) {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SetPrintToFailedText,
                    {{"path", tail}});
                return;
            }

            R.console_note(cli::cmdout::message_text(
                dottalk::helpdata::MessageId::SetPrnFileNoteText,
                {{"path", R.prn_file_path()}}));
            return;
        }

        bool on = (R.dest() == cli::OutputDest::File);
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetPrintUsageText);
            return;
        }

        if (on) {
            if (!R.prn_file_path().empty()) {
                (void)R.set_dest_file(R.prn_file_path());
                R.console_note(cli::cmdout::message_text(
                    dottalk::helpdata::MessageId::SetPrnFileNoteText,
                    {{"path", R.prn_file_path()}}));
            } else {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SetPrintOnRequiresFileText);
            }
        } else {
            R.console_note(cli::cmdout::message_text(
                dottalk::helpdata::MessageId::SetPrnNullNoteText));
            R.set_dest_null();
        }
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET ALTERNATE
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: ALTERNATE
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Echo session output to a secondary transcript file.
    // usage:
    //   SET ALTERNATE ON|OFF
    //   SET ALTERNATE TO <file>
    if (opt == "ALTERNATE") {
        std::string tok;
        args >> tok;

        if (tok.empty()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetAlternateUsageText);
            return;
        }

        const std::string u = up_copy(tok);

        if (u == "TO") {
            std::string tail = ltrim_copy(rest(args));
            if (tail.empty()) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::SetAlternateToUsageText);
                return;
            }

            if (!R.set_alternate_to(tail)) {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SetAlternateToFailedText,
                    {{"path", tail}});
                return;
            }

            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SetAlternateToStatusText,
                {{"path", R.alternate_to_path()}});
            return;
        }

        bool on = R.alternate_on();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetAlternateUsageText);
            return;
        }

        R.set_alternate(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetAlternateStatusText,
            {{"state", on ? "ON" : "OFF"}});
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET TALK
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: TALK
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Show or suppress per-command progress chatter.
    // usage:
    //   SET TALK ON|OFF
    if (opt == "TALK") {
        std::string tok;
        args >> tok;

        bool on = S.talk_on.load();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetTalkUsageText);
            return;
        }

        R.set_talk(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetTalkStatusText,
            {{"state", on ? "ON" : "OFF"}});
        return;
    }

    // ---------------------------------------------------------------
    // SET VERBOSE
    // ---------------------------------------------------------------
    // Derald ruling 2026-12-09: a session switch in the SET family, OFF by
    // default and never turned on for --script, so no script transcript
    // changes. ON prints notes a command records but keeps quiet otherwise.
    // Today that is SQLSEL's 01S07 rounding note (extra decimals rounded),
    // printed once per rounded column after the statement's output.
    // @dottalk.subusage v1
    // parent: SET
    // sub: VERBOSE
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Print notes a command records but keeps quiet by default; today the
    //   SQLSEL 01S07 rounding note. Default OFF. Bare form reports state.
    // usage:
    //   SET VERBOSE
    //   SET VERBOSE ON|OFF
    //   SET VERBOSE STATUS|CHECK
    if (opt == "VERBOSE") {
        std::string tok;
        if (!(args >> tok)) {
            cli::cmdout::print_line(std::string("SET VERBOSE: ") + (S.verbose_on.load() ? "ON" : "OFF"));
            return;
        }
        const std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") {
            cli::cmdout::print_line(std::string("SET VERBOSE: ") + (S.verbose_on.load() ? "ON" : "OFF"));
            return;
        }
        bool on = S.verbose_on.load();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_line("Usage: SET VERBOSE ON|OFF|STATUS   (default OFF)");
            return;
        }
        S.verbose_on.store(on);
        cli::cmdout::print_line(std::string("SET VERBOSE: ") + (on ? "ON" : "OFF"));
        return;
    }

    // ---------------------------------------------------------------
    // SET OPTIMIZE REPORT
    // ---------------------------------------------------------------
    // DQ-0212, ruling R-e (owner 2026-12-20 "Approve all as recommended";
    // clarity-first step 3): the counterpart of Visual FoxPro's SYS(3054).
    // ON prints one line after each FOR / WHERE naming the path it took (index
    // narrowing, block walk with or without skipping, row-at-a-time walk) and
    // why an index or the compile-once path was not used. OFF by default, so
    // no transcript changes.
    //
    // SET OPTIMIZE ON|OFF (step 4a, DQ-0213, owner "approved" 2026-12-21
    // 11:58 AM PT): the switch for index narrowing in the FOR commands on the
    // shared selector (COUNT, SUM/AVG/MIN/MAX, AGGS, DELETE, RECALL, REPLACE
    // FOR). OFF by default for now. SQLSEL's WHERE seek is not governed by it.
    // @dottalk.subusage v1
    // parent: SET
    // sub: OPTIMIZE
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   SET OPTIMIZE ON lets FOR commands narrow their rows with an index tag
    //   (Rushmore-style). SET OPTIMIZE REPORT ON prints, after each FOR or
    //   WHERE, the path it took and why (VFP SYS(3054) counterpart). Both
    //   default OFF.
    // usage:
    //   SET OPTIMIZE ON|OFF
    //   SET OPTIMIZE REPORT ON|OFF
    //   SET OPTIMIZE REPORT
    //   SET OPTIMIZE
    if (opt == "OPTIMIZE") {
        const auto state = [&]() {
            return std::string("SET OPTIMIZE REPORT: ") + (S.optimize_report_on.load() ? "ON" : "OFF");
        };
        const auto opt_state = [&]() {
            return std::string("SET OPTIMIZE: ") + (S.optimize_on.load() ? "ON" : "OFF");
        };
        std::string tok;
        if (!(args >> tok)) { cli::cmdout::print_line(opt_state()); cli::cmdout::print_line(state()); return; }
        const std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") { cli::cmdout::print_line(opt_state()); cli::cmdout::print_line(state()); return; }
        if (up != "REPORT") {
            bool on = S.optimize_on.load();
            if (!parse_on_off(tok, on)) {
                cli::cmdout::print_line("Usage: SET OPTIMIZE ON|OFF   (default OFF)   or   SET OPTIMIZE REPORT ON|OFF");
                return;
            }
            S.optimize_on.store(on);
            cli::cmdout::print_line(opt_state());
            return;
        }
        std::string val;
        if (!(args >> val)) { cli::cmdout::print_line(state()); return; }
        const std::string vup = up_copy(val);
        if (vup == "STATUS" || vup == "CHECK") { cli::cmdout::print_line(state()); return; }
        bool on = S.optimize_report_on.load();
        if (!parse_on_off(val, on)) {
            cli::cmdout::print_line("Usage: SET OPTIMIZE REPORT ON|OFF   (default OFF)");
            return;
        }
        S.optimize_report_on.store(on);
        cli::cmdout::print_line(state());
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET ECHO
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: ECHO
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Echo each input line before executing it. Primarily for scripts.
    // usage:
    //   SET ECHO ON|OFF
    if (opt == "ECHO") {
        std::string tok;
        args >> tok;

        bool on = R.echo_on();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetEchoUsageText);
            return;
        }

        R.set_echo(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetEchoStatusText,
            {{"state", on ? "ON" : "OFF"}});
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET PAGING
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: PAGING
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Page long output at the console.
    // usage:
    //   SET PAGING ON|OFF
    if (opt == "PAGING") {
        std::string tok;
        args >> tok;

        bool on = R.paging_on();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetPagingUsageText);
            return;
        }

        R.set_paging(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetPagingStatusText,
            {{"state", on ? "ON" : "OFF"}});
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET WRAP
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: WRAP
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Wrap output lines at the console width instead of truncating.
    // usage:
    //   SET WRAP ON|OFF
    if (opt == "WRAP") {
        std::string tok;
        args >> tok;

        bool on = R.wrap_on();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetWrapUsageText);
            return;
        }

        R.set_wrap(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetWrapStatusText,
            {{"state", on ? "ON" : "OFF"}});
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET DEVDIAG
    // Controls passive startup and shutdown diagnostics in dev builds,
    // including the RELATIONS BOOT trace. Explicit command traces remain under
    // their own command surfaces.
    //
    // CORRECTED 2026-07-27 (AIF-067). This comment previously read
    // "startup/shutdown/relation diagnostics", which reads as ongoing relation
    // diagnostics. There are none. cli::Settings::passiveDevDiagnosticsEnabled()
    // is consulted at exactly seven sites:
    //     cmd_set.cpp   x3   this command reporting its own state
    //     main.cpp      x4   startup / shutdown
    //     shell.cpp:184      shell startup
    //     relations_boot.cpp:39   relations BOOT, once
    // NONE of them is in a relation-refresh path, so turning DEVDIAG on emits
    // nothing when relations_api::refresh_if_enabled() fires.
    //
    // This matters beyond wording: the flag was used to try to observe whether
    // AREA51 triggers a relation refresh, and the test could not have produced
    // a signal either way. A diagnostic switch that does not cover the path
    // being investigated yields a NULL result that reads exactly like a
    // negative one. If ongoing relation-refresh tracing is wanted, it has to be
    // added; it does not exist today.
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: DEVDIAG
    // category: diagnostics
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Control PASSIVE startup and shutdown diagnostics in dev builds,
    //   including the relations BOOT trace. Does NOT trace ongoing relation
    //   refresh -- no such diagnostic exists. Explicit command traces stay
    //   under their own surfaces. Bare form reports current state.
    // usage:
    //   SET DEVDIAG
    //   SET DEVDIAG ON|OFF
    //   SET DEVDIAG STATUS|CHECK
    if (opt == "DEVDIAG") {
        std::string tok;
        if (!(args >> tok)) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SetDevdiagStatusText,
                {{"state", cli::Settings::passiveDevDiagnosticsEnabled() ? "ON" : "OFF"}});
            return;
        }

        const std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SetDevdiagStatusText,
                {{"state", cli::Settings::passiveDevDiagnosticsEnabled() ? "ON" : "OFF"}});
            return;
        }

        bool on = cli::Settings::passiveDevDiagnosticsEnabled();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetDevdiagUsageText);
            return;
        }

        cli::Settings::setPassiveDevDiagnostics(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetDevdiagStatusText,
            {{"state", on ? "ON" : "OFF"}});
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET TIMER
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: TIMER
    // category: diagnostics
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Report elapsed time per command. Routed through the canonical
    //   executor so in-script timing matches interactive timing.
    // usage:
    //   SET TIMER ON|OFF
    if (opt == "TIMER") {
        std::string tok;
        args >> tok;

        bool on = S.timer_on.load();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetTimerUsageText);
            return;
        }

        S.timer_on.store(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetTimerStatusText,
            {{"state", on ? "ON" : "OFF"}});
        return;
    }

    // ---------------------------------------------------------------
    // SET RECURSION
    // ---------------------------------------------------------------
    // @dottalk.subusage v1
    // parent: SET
    // sub: RECURSION
    // category: workspace
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Whether a workspace operation descends into nested workspaces.
    //   OFF still permits multiple workspaces -- they run parallel
    //   rather than nested (AIF-078 stage 3, owner ruling 2026-08-22).
    // usage:
    //   SET RECURSION
    //   SET RECURSION ON|OFF
    //
    // Output goes through plain cout rather than the message catalog on
    // purpose: the help DBFs under dottalkpp/data/help are owned by a
    // concurrent full-stack document push, and minting MessageIds here would
    // put this lane's edits in the middle of that regeneration. The text is
    // deliberately boring so the eventual catalog entry is a transcription
    // rather than a redesign.
    if (opt == "RECURSION") {
        std::string tok;
        if (!(args >> tok)) {
            out << "SET RECURSION is "
                << (xbase::workspace::recursion_enabled() ? "ON" : "OFF") << ".\n";
            return;
        }

        bool on = xbase::workspace::recursion_enabled();
        if (!parse_on_off(tok, on)) {
            out << "Usage:\n";
            out << "  SET RECURSION            (report current state)\n";
            out << "  SET RECURSION ON|OFF\n";
            out << "Notes:\n";
            out << "  - ON: an operation on a workspace descends into workspaces nested\n";
            out << "    under it. A close is post-order, children before parent.\n";
            out << "  - OFF: an operation touches only the workspace named. Nested\n";
            out << "    workspaces still EXIST and stay open; the skip is reported.\n";
            out << "  - This does not restrict how many workspaces may be open.\n";
            return;
        }

        xbase::workspace::set_recursion_enabled(on);
        out << "SET RECURSION " << (on ? "ON" : "OFF") << ".\n";
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET POLLING
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: POLLING
    // category: diagnostics
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Enable background polling behaviour.
    // usage:
    //   SET POLLING ON|OFF
    if (opt == "POLLING") {
        std::string tok;
        args >> tok;

        bool on = S.polling_on.load();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetPollingUsageText);
            return;
        }

        S.polling_on.store(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetPollingStatusText,
            {{"state", on ? "ON" : "OFF"}});
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET DELETED
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: DELETED
    // category: navigation
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Hide (ON) or show (OFF) records flagged deleted. Note the sense:
    //   ON means HIDE, which the status line spells out because the
    //   polarity is a routine source of confusion.
    // usage:
    //   SET DELETED ON|OFF
    if (opt == "DELETED") {
        std::string tok;
        args >> tok;

        bool on = S.deleted_on.load();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetDeletedUsageText);
            return;
        }

        S.deleted_on.store(on);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetDeletedStatusText,
            {{"state", on ? "HIDE (ON)" : "SHOW (OFF)"}});
        return;
    }

    // SET INDEXTXN ON|OFF  (transactional in-COMMIT index maintenance)
    // Default ON (2026-12-11 owner ruling): incremental maintenance inside COMMIT for
    // the active transactional (CDX/LMDB) backend. OFF keeps the legacy batch
    // behavior (BUILDLMDB / REBUILD / REINDEX) and turns off SQLSEL's WHERE seek. print_line keeps it message-catalog-free.
    // @dottalk.subusage v1
    // parent: SET
    // sub: INDEXTXN
    // category: index
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Transactional in-COMMIT index maintenance. Default ON (2026-12-11):
    //   COMMIT maintains the active CDX/LMDB backend incrementally, and
    //   SQLSEL WHERE may seek its tags. OFF keeps the legacy batch
    //   behaviour (BUILDLMDB / REBUILD / REINDEX) and the SQLSEL scan. Deliberately message-catalog-free (print_line), so it is
    //   NOT localized -- unlike its ladder siblings.
    //   AIF-067: absent from SetUsageText, so previously undiscoverable.
    // usage:
    //   SET INDEXTXN
    //   SET INDEXTXN ON|OFF
    //   SET INDEXTXN STATUS|CHECK
    //   SET INDEXTXN USAGE|HELP|?
    if (opt == "INDEXTXN") {
        std::string tok;
        if (!(args >> tok)) {
            cli::cmdout::print_line(std::string("SET INDEXTXN: ") +
                (S.index_txn_on.load() ? "ON" : "OFF"));
            return;
        }
        const std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") {
            cli::cmdout::print_line(std::string("SET INDEXTXN: ") +
                (S.index_txn_on.load() ? "ON" : "OFF"));
            return;
        }
        if (up == "USAGE" || up == "HELP" || up == "?") {
            cli::cmdout::print_line("Usage: SET INDEXTXN ON|OFF   (default ON; OFF = legacy batch rebuild)");
            return;
        }
        bool on = S.index_txn_on.load();
        if (!parse_on_off(tok, on)) {
            cli::cmdout::print_line("Usage: SET INDEXTXN ON|OFF");
            return;
        }
        S.index_txn_on.store(on);
        cli::cmdout::print_line(std::string("SET INDEXTXN: ") + (on ? "ON" : "OFF"));
        return;
    }

    // SET INDEXENGINE [TO] SORTED|BPTREE  (B+tree reuse step 3, ruling B-i)
    // Session setting. SORTED is the default and is what CNX has always done.
    // BPTREE keeps each CNX tag's order in a session B+tree, so an edit costs
    // O(log n) instead of an O(n) permutation copy. The CNX file is the same
    // RUN1 permutation either way; nothing is recorded. Read when an order is
    // attached (USE, SET ORDER), so one session can time a table both ways.
    // @dottalk.subusage v1
    // parent: SET
    // sub: INDEXENGINE
    // category: index
    // tier: public
    // status: candidate
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Choose the in-memory structure that keeps a CNX order current for the
    //   session: SORTED (default; sorted permutation, binary search) or BPTREE
    //   (session B+tree). Takes effect at the next order attach. Files and
    //   results are identical either way; only the cost of an edit differs.
    //   WORKSPACE SAVE records each CNX area's engine (engine=) and WORKSPACE
    //   LOAD pins that area to it; the bare form also shows the current area.
    // usage:
    //   SET INDEXENGINE
    //   SET INDEXENGINE TO SORTED|BPTREE
    //   SET INDEXENGINE USAGE|HELP|?
    if (opt == "INDEXENGINE") {
        auto status = [&A](xindex::engine::IndexEngine e) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SetIndexEngineStatusText,
                {{"state", xindex::engine::name(e)}});
#if DOTTALK_HAS_XINDEX
            // B-j: a WORKSPACE LOAD can pin one area to the engine its posture
            // recorded, so the session setting alone no longer says what the
            // current area runs. One line, only when the area has a CNX order.
            try {
                if (auto* im = xindex::manager_if_attached(A)) {
                    const auto* be = im->backend();
                    const std::string eng = be ? be->engineName() : std::string{};
                    if (!eng.empty()) {
                        cli::cmdout::print_line(
                            "INDEXENGINE AREA: " + eng
                            + (be->enginePinned() ? " (pinned by WORKSPACE LOAD)" : ""));
                    }
                }
            } catch (...) {}
#endif
        };
        std::string tok;
        if (!(args >> tok)) {
            status(xindex::engine::get());
            return;
        }
        std::string up = up_copy(tok);
        if (up == "USAGE" || up == "HELP" || up == "?") {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetIndexEngineUsageText);
            return;
        }
        if (up == "TO") {
            if (!(args >> tok)) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::SetIndexEngineUsageText);
                return;
            }
            up = up_copy(tok);
        }
        if (up == "SORTED") {
            xindex::engine::set(xindex::engine::IndexEngine::Sorted);
        } else if (up == "BPTREE") {
            xindex::engine::set(xindex::engine::IndexEngine::Bptree);
        } else {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetIndexEngineUsageText);
            return;
        }
        status(xindex::engine::get());
        return;
    }

    // SET REPROCESS TO <ms>|OFF  (ruling C-k, owner 2026-12-17 PT "default
    // wait 1"). How long a write waits when another session holds the record
    // or the table -- a chunked COMMIT holds it for about 0.2 s per 10,000
    // rows -- before it is refused. Prior art: VFP SET REPROCESS. Differences,
    // on purpose: the unit is milliseconds, and there is no AUTOMATIC (wait
    // forever), because a writer that can never be refused hangs a script on
    // a crashed session's lock. The wait itself is xbase::locks::
    // RecordWriteLock::acquire; this only sets it (process-wide).
    // @dottalk.subusage v1
    // parent: SET
    // sub: REPROCESS
    // category: table
    // tier: public
    // status: experimental
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // brief: How long a write waits for another session's record or table
    //   lock before it is refused, in milliseconds (0..600000). Default 1000;
    //   env DOTTALK_REPROCESS_MS. OFF (or 0) refuses at once, as before
    //   2026-12-17. I/O and read-only refusals never wait.
    // usage:
    //   SET REPROCESS
    //   SET REPROCESS TO <ms>|OFF
    //   SET REPROCESS STATUS
    //   SET REPROCESS USAGE|HELP|?
    if (opt == "REPROCESS") {
        const auto report = [&]() {
            const std::uint32_t ms = xbase::locks::write_wait_ms();
            cli::cmdout::print_line(ms == 0 ? std::string("SET REPROCESS: OFF (a locked write is refused at once)")
                                            : "SET REPROCESS: " + std::to_string(ms) + " ms");
        };
        const auto usage = [&]() {
            cli::cmdout::print_line("Usage: SET REPROCESS TO <ms>|OFF   (0..600000 ms; default 1000)");
        };
        std::string tok;
        if (!(args >> tok)) { report(); return; }
        std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") { report(); return; }
        if (up == "USAGE" || up == "HELP" || up == "?") { usage(); return; }
        if (up == "TO") {
            if (!(args >> tok)) { usage(); return; }
            up = up_copy(tok);
        }
        if (up == "OFF") {
            xbase::locks::set_write_wait_ms(0);
            report();
            return;
        }
        std::uint64_t n = 0;
        bool digits = !up.empty() && up.size() <= 7;
        for (char c : up) { if (c < '0' || c > '9') { digits = false; break; } n = n * 10 + static_cast<std::uint64_t>(c - '0'); }
        if (!digits) { usage(); return; }
        if (n > 600000) {
            cli::cmdout::print_line("SET REPROCESS: refused -- the wait must be 0..600000 ms (or OFF); the setting is unchanged");
            return;
        }
        xbase::locks::set_write_wait_ms(static_cast<std::uint32_t>(n));
        report();
        return;
    }

    // SET TXNABORT ON|OFF  (owner 2026-12-25 PT, card "Refuse the save")
    // @dottalk.subusage v1
    // parent: SET
    // sub: TXNABORT
    // category: script
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // brief: In a script, whether COMMIT refuses and rolls back a SQL
    //   transaction in which a line failed. Default ON. OFF saves the lines
    //   that worked. The prompt and ODBC/JDBC never refuse for this reason.
    // usage:
    //   SET TXNABORT
    //   SET TXNABORT ON|OFF
    //   SET TXNABORT STATUS
    if (opt == "TXNABORT") {
        std::string tok;
        const bool given = static_cast<bool>(args >> tok);
        const std::string up = up_copy(tok);
        bool on = S.txn_abort_on.load();
        if (given && up != "STATUS" && up != "CHECK") {
            if (!parse_on_off(tok, on)) {
                cli::cmdout::print_line("Usage: SET TXNABORT ON|OFF   (default ON; in a script, COMMIT refuses after a failed line)");
                return;
            }
            S.txn_abort_on.store(on);
        }
        cli::cmdout::print_line(std::string("SET TXNABORT: ") + (on ? "ON" : "OFF"));
        return;
    }

    // SET LOCKESCALATE TO <rows>|OFF|DEFAULT  (record locks R5, DQ-0225; owner
    // 2026-12-21 PT: card "Escalate past a measured N", "default 100", "set
    // yes"). A SQLSEL transaction whose staged-row locks on one table would
    // reach <rows> takes the table's write intent instead and drops its row
    // locks (each row lock is a file: about 5.4 ms a row on Windows; a
    // 10,000-row UPDATE took 55.3 s with row locks, 0.85 s escalated). While
    // it holds the table other writers are refused (40001); readers still
    // read. Prior art: SQL Server lock escalation (about 5,000 locks). Shape
    // copies SET REPROCESS; the value lives in xbase::locks, process-wide.
    // @dottalk.subusage v1
    // parent: SET
    // sub: LOCKESCALATE
    // category: table
    // tier: public
    // status: experimental
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // brief: How many row locks one SQLSEL transaction, or the changes that
    //   wait under TABLE ON, may take on a table before it locks the whole table instead (lock escalation). Default
    //   100; 0 or OFF never escalates; DEFAULT goes back to env
    //   DOTTALK_ROW_LOCK_ESCALATE, else 100. Other writers wait for that
    //   table until the transaction commits or rolls back.
    // usage:
    //   SET LOCKESCALATE
    //   SET LOCKESCALATE TO <rows>|OFF|DEFAULT
    //   SET LOCKESCALATE STATUS
    //   SET LOCKESCALATE USAGE|HELP|?
    if (opt == "LOCKESCALATE") {
        const auto report = [&]() {
            const std::size_t n = xbase::locks::row_lock_escalation();
            const std::string from = xbase::locks::row_lock_escalation_is_set()
                ? std::string("set") : std::string("default");
            cli::cmdout::print_line(n == 0
                ? "SET LOCKESCALATE: OFF (row locks only, never the whole table) (" + from + ")"
                : "SET LOCKESCALATE: " + std::to_string(n) + " rows (" + from + ")");
        };
        const auto usage = [&]() {
            cli::cmdout::print_line("Usage: SET LOCKESCALATE TO <rows>|OFF|DEFAULT   (0..100000000 rows; 0 = OFF; default 100)");
        };
        std::string tok;
        if (!(args >> tok)) { report(); return; }
        std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") { report(); return; }
        if (up == "USAGE" || up == "HELP" || up == "?") { usage(); return; }
        if (up == "TO") {
            if (!(args >> tok)) { usage(); return; }
            up = up_copy(tok);
        }
        if (up == "OFF") { xbase::locks::set_row_lock_escalation(0); report(); return; }
        if (up == "DEFAULT") { xbase::locks::clear_row_lock_escalation(); report(); return; }
        std::uint64_t n = 0;
        bool digits = !up.empty() && up.size() <= 10;
        for (char c : up) { if (c < '0' || c > '9') { digits = false; break; } n = n * 10 + static_cast<std::uint64_t>(c - '0'); }
        if (!digits) { usage(); return; }
        if (n > xbase::locks::kMaxRowLockEscalation) {
            cli::cmdout::print_line("SET LOCKESCALATE: refused -- the row count must be 0..100000000 (or OFF / DEFAULT); the setting is unchanged");
            return;
        }
        xbase::locks::set_row_lock_escalation(static_cast<std::size_t>(n));
        report();
        return;
    }

    // SET BLOBMAX TO <bytes>|DEFAULT  (DQ-0084 phase B1, ruling B-f, owner
    // approved 2026-12-17 PT). The largest value one x64 BLOB (W) may hold.
    // Default 1 GiB, hard cap 2147483647 (2^31-1); a value outside 1..cap is
    // REFUSED with the limit named, never clamped. Process-wide, owned by
    // xbase/x64_blob_limits.hpp so every BLOB writer (APPEND MEMO now, ODBC
    // and SQLSEL later) reads one value. Shape copies SET REPROCESS.
    // @dottalk.subusage v1
    // parent: SET
    // sub: BLOBMAX
    // category: table
    // tier: public
    // status: experimental
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // brief: The largest x64 BLOB value in bytes (1..2147483647). Default
    //   1073741824 (1 GiB). APPEND MEMO refuses a value that would pass it.
    //   DEFAULT restores 1 GiB.
    // usage:
    //   SET BLOBMAX
    //   SET BLOBMAX TO <bytes>|DEFAULT
    //   SET BLOBMAX STATUS
    if (opt == "BLOBMAX") {
        const auto report = [&]() {
            cli::cmdout::print_line("SET BLOBMAX: " + std::to_string(xbase::x64_blob_max_bytes()) + " bytes");
        };
        const auto usage = [&]() {
            cli::cmdout::print_line("Usage: SET BLOBMAX TO <bytes>|DEFAULT   (1..2147483647; default 1073741824 = 1 GiB)");
        };
        std::string tok;
        if (!(args >> tok)) { report(); return; }
        std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") { report(); return; }
        if (up == "USAGE" || up == "HELP" || up == "?") { usage(); return; }
        if (up == "TO") {
            if (!(args >> tok)) { usage(); return; }
            up = up_copy(tok);
        }
        if (up == "DEFAULT") {
            xbase::reset_x64_blob_max_bytes();
            report();
            return;
        }
        std::uint64_t n = 0;
        bool digits = !up.empty() && up.size() <= 12;
        for (char c : up) { if (c < '0' || c > '9') { digits = false; break; } n = n * 10 + static_cast<std::uint64_t>(c - '0'); }
        if (!digits) { usage(); return; }
        if (!xbase::set_x64_blob_max_bytes(n)) {
            cli::cmdout::print_line("SET BLOBMAX: refused -- the limit must be 1..2147483647 bytes; the setting is unchanged");
            return;
        }
        report();
        return;
    }

    // SET MEMORY  (memory budget phase B3, owner rulings M-a..M-l 2026-12-17
    // PT, B3 go 2026-12-22 PT; docs/maintenance/X64BASE_MEMORY_BUDGET_SCOPING_V1.md
    // section 6). One budget per process, split into fixed shares (work 60,
    // staging 20, buffer 10, reserve 10). REPORTING ONLY in B3: nothing obeys
    // it yet. Shape copies SET COMMIT CHUNK: out-of-range sizes are REFUSED
    // with the limit named, never clamped. print_line: catalog-free.
    // @dottalk.subusage v1
    // parent: SET
    // sub: MEMORY
    // category: settings
    // tier: public
    // status: experimental
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // brief: The engine's memory budget. AUTO (default) is 25% of physical
    //   RAM, at least 128 MB and never more than half of RAM; <MB> sets a size
    //   (128 MB up to physical RAM). DEFAULT restores the session default;
    //   DEFAULT <MB>|AUTO moves it. Env DOTTALK_MEMORY_MB=<MB>|AUTO at start.
    //   STATUS shows the shares and the limits in force. Reporting only for
    //   now: the limits stay fixed until later steps apply the shares.
    // usage:
    //   SET MEMORY
    //   SET MEMORY <MB>|AUTO
    //   SET MEMORY DEFAULT [<MB>|AUTO]
    //   SET MEMORY STATUS
    //   SET MEMORY USAGE|HELP|?
    if (opt == "MEMORY") {
        namespace mb = cli::membudget;
        const auto usage = [&]() {
            cli::cmdout::print_line("Usage: SET MEMORY <MB>|AUTO|DEFAULT [<MB>|AUTO]|STATUS   (MB "
                                    + std::to_string(mb::kMinMb) + ".." + std::to_string(mb::max_mb())
                                    + "; default AUTO = 25% of RAM, max half)");
        };
        const auto parse_mb = [](const std::string& u, std::uint64_t& out) -> bool {
            if (u.empty() || u.size() > 9) return false;
            std::uint64_t n = 0;
            for (char c : u) { if (c < '0' || c > '9') return false; n = n * 10 + static_cast<std::uint64_t>(c - '0'); }
            out = n;
            return true;
        };
        std::string tok;
        if (!(args >> tok)) { cli::cmdout::print_line(mb::summary_line()); return; }
        const std::string up = up_copy(tok);
        std::string extra;
        const auto trailing = [&]() -> bool {
            if (args >> extra) { usage(); return true; }
            return false;
        };
        if (up == "STATUS" || up == "CHECK") {
            if (trailing()) return;
            for (const auto& line : mb::status_lines()) cli::cmdout::print_line(line);
            return;
        }
        if (up == "USAGE" || up == "HELP" || up == "?") { usage(); return; }
        if (up == "AUTO") {
            if (trailing()) return;
            mb::set_auto();
            cli::cmdout::print_line(mb::summary_line());
            return;
        }
        std::string why;
        if (up == "DEFAULT") {
            std::string dtok;
            if (!(args >> dtok)) {
                mb::restore_default();
                cli::cmdout::print_line(mb::summary_line());
                return;
            }
            if (trailing()) return;
            const std::string dup = up_copy(dtok);
            std::uint64_t n = 0;
            if (dup == "AUTO") mb::set_default_auto();
            else if (!parse_mb(dtok, n)) { usage(); return; }
            else if (!mb::set_default_mb(n, why)) { cli::cmdout::print_line(why); return; }
            cli::cmdout::print_line(mb::summary_line());
            return;
        }
        std::uint64_t n = 0;
        if (!parse_mb(tok, n)) { usage(); return; }
        if (trailing()) return;
        if (!mb::set_mb(n, why)) { cli::cmdout::print_line(why); return; }
        cli::cmdout::print_line(mb::summary_line());
        return;
    }

    // SET COMMIT CHUNK  (chunked COMMIT phase 1, owner rulings C-a..C-k
    // 2026-12-17 PT; design doc "Chunked COMMIT with recovery points").
    // A buffered update/delete COMMIT bigger than one chunk applies in chunks:
    // take the table lock, apply the chunk, make it durable, write a durable
    // chunk-done line to the redo journal, release the lock. A crash resumes
    // after the last done chunk (ruling "last good chunk"). Shape copies SET
    // PARALLEL. Out-of-range values are REFUSED with the limit named, never
    // clamped (C-b). Deliberately message-catalog-free (print_line).
    // @dottalk.subusage v1
    // parent: SET
    // sub: COMMIT
    // category: table
    // tier: public
    // status: experimental
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // brief: Chunk size for buffered COMMIT. <rows> (1000..10000000) caps a
    //   chunk by rows; MB <n> (1..4096, 0 = none) also caps it by the bytes of
    //   row images it writes, and whichever is reached first ends the chunk.
    //   OFF applies the whole COMMIT as one chunk (the pre-chunking
    //   behaviour). DEFAULT restores the session default; DEFAULT <rows>
    //   moves it. Compiled default 10000 rows (Grimwood 2026-12-17 PT), env
    //   DOTTALK_COMMIT_CHUNK / DOTTALK_COMMIT_CHUNK_MB. A chunked COMMIT
    //   always writes the redo journal (C-j), so it can resume after a crash.
    //   Phase 1 chunks update/delete commits of one table; inserts and group
    //   commits apply as one chunk.
    // usage:
    //   SET COMMIT CHUNK
    //   SET COMMIT CHUNK <rows>|OFF
    //   SET COMMIT CHUNK DEFAULT [<rows>]
    //   SET COMMIT CHUNK MB <n>
    //   SET COMMIT CHUNK STATUS
    //   SET COMMIT CHUNK USAGE|HELP|?
    if (opt == "COMMIT") {
        using cli::detail::kCommitChunkMinRows;
        using cli::detail::kCommitChunkMaxRows;
        using cli::detail::kCommitChunkMaxMb;
        const auto usage = [&]() {
            cli::cmdout::print_line("Usage: SET COMMIT CHUNK <rows>|OFF|DEFAULT [<rows>]|MB <n>|STATUS"
                                    "   (rows " + std::to_string(kCommitChunkMinRows) + ".."
                                    + std::to_string(kCommitChunkMaxRows) + ", MB 0.."
                                    + std::to_string(kCommitChunkMaxMb) + ")");
        };
        const auto report = [&]() {
            const long r = cli::Settings::commitChunkRows();
            const long mb = cli::Settings::commitChunkMb();
            std::string line = "SET COMMIT CHUNK: ";
            line += (r == 0) ? std::string("OFF (one chunk per COMMIT)")
                             : std::to_string(r) + " rows";
            if (r != 0 && mb != 0) line += ", " + std::to_string(mb) + " MB";
            line += " (source " + std::string(cli::Settings::commitChunkSource()) + "; default "
                  + std::to_string(cli::Settings::commitChunkRowsDefault()) + " rows)";
            cli::cmdout::print_line(line);
        };
        const auto parse_long = [](const std::string& u, long& out) -> bool {
            if (u.empty() || u.size() > 12) return false;
            long n = 0;
            for (char c : u) { if (c < '0' || c > '9') return false; n = n * 10 + (c - '0'); }
            out = n;
            return true;
        };
        const auto rows_ok = [&](const std::string& tok, long& n) -> bool {
            if (!parse_long(tok, n)) { usage(); return false; }
            if (n < kCommitChunkMinRows || n > kCommitChunkMaxRows) {
                cli::cmdout::print_line("SET COMMIT CHUNK: refused -- rows must be "
                                        + std::to_string(kCommitChunkMinRows) + ".."
                                        + std::to_string(kCommitChunkMaxRows)
                                        + " (or OFF); the setting is unchanged");
                return false;
            }
            return true;
        };
        std::string sub;
        if (!(args >> sub) || up_copy(sub) != "CHUNK") { usage(); return; }
        std::string tok;
        if (!(args >> tok)) { report(); return; }
        const std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") { report(); return; }
        if (up == "USAGE" || up == "HELP" || up == "?") { usage(); return; }
        if (up == "OFF") { cli::Settings::setCommitChunkRows(0); report(); return; }
        if (up == "DEFAULT") {
            std::string dtok;
            if (!(args >> dtok)) {
                cli::Settings::setCommitChunkRows(cli::Settings::commitChunkRowsDefault(),
                                                  cli::detail::default_commit_chunk_source());
                report();
                return;
            }
            long n = 0;
            if (!rows_ok(dtok, n)) return;
            cli::Settings::setCommitChunkRowsDefault(n);
            cli::Settings::setCommitChunkRows(n);
            report();
            return;
        }
        if (up == "MB") {
            std::string mtok;
            long n = 0;
            if (!(args >> mtok) || !parse_long(mtok, n)) { usage(); return; }
            if (n > kCommitChunkMaxMb) {
                cli::cmdout::print_line("SET COMMIT CHUNK: refused -- MB must be 0.."
                                        + std::to_string(kCommitChunkMaxMb)
                                        + " (0 = no byte cap); the setting is unchanged");
                return;
            }
            cli::Settings::setCommitChunkMb(n);
            report();
            return;
        }
        long n = 0;
        if (!rows_ok(up, n)) return;
        cli::Settings::setCommitChunkRows(n);
        report();
        return;
    }

    // SET COLUMNAR AUTO|ON|OFF  (columnar lane C2b-1, rulings CS-g + C2b-b,
    // owner approved 2026-12-19 PT). Whether scans may read a FRESH column
    // copy (.xcol, BUILDCOL) beside the table: FOR block walks (C2a) and
    // SQLSEL WHERE scans (C2b-1) skip blocks the copy's zone map proves false.
    // AUTO (default) uses a fresh copy without a word; ON does the same and
    // prints one "XCOL: ..." line for each scan that could not use one; OFF
    // reads rows only. A stale or absent copy is never read, so answers are
    // the same either way. DOTTALK_COLUMNAR=0 starts a process OFF.
    // BUILDCOL SKIP ON|OFF is the C2a synonym. print_line: catalog-free.
    // @dottalk.subusage v1
    // parent: SET
    // sub: COLUMNAR
    // category: index
    // tier: public
    // status: experimental
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // brief: Whether scans may read a fresh column copy (.xcol) to skip
    //   blocks. AUTO (default) uses one when it is fresh, ON also says when
    //   it could not, OFF reads rows only. Answers are the same either way.
    // usage:
    //   SET COLUMNAR
    //   SET COLUMNAR AUTO|ON|OFF
    //   SET COLUMNAR STATUS|CHECK
    //   SET COLUMNAR USAGE|HELP|?
    if (opt == "COLUMNAR") {
        const auto report = [&]() {
            cli::cmdout::print_line(std::string("SET COLUMNAR: ") +
                                    cli::xcol::mode_name(cli::xcol::columnar_mode()));
        };
        std::string tok;
        if (!(args >> tok)) { report(); return; }
        const std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") { report(); return; }
        if (up == "AUTO") { cli::xcol::set_columnar_mode(cli::xcol::Mode::Auto); report(); return; }
        if (up == "ON")   { cli::xcol::set_columnar_mode(cli::xcol::Mode::On);   report(); return; }
        if (up == "OFF")  { cli::xcol::set_columnar_mode(cli::xcol::Mode::Off);  report(); return; }
        cli::cmdout::print_line("Usage: SET COLUMNAR AUTO|ON|OFF   (default AUTO; OFF reads rows only)");
        return;
    }

    // SET PARALLEL <n>|ON|OFF|DEFAULT <n>  (AIF-168: parallel read-only SQLSEL scans)
    // Default OFF (0): every statement runs exactly as before. <n> partitions
    // eligible single-table scans across n worker threads, each holding a
    // PRIVATE DbArea per AIF-120 R21 (workers never share a cursor). Writes,
    // subquery predicates, and memo-bearing rows never enter the pool; those
    // statements report the decline and run serial.
    // WHAT ON MEANS IS CONFIGURABLE (PERF-4, owner ruling 2026-09-22): the
    // compiled default stays 8 (the OQ-P1 ruling -- the curve decided), and
    // `SET PARALLEL DEFAULT <n>` (or DOTTALK_PARALLEL_ON at startup) moves it
    // for the session rather than baking a new number in. Context for the
    // chooser: the post-PERF-4 curve (PIN-PERF4-001) measured 12 beating 8 on
    // BOTH probe statements with no degradation through 22 -- the heap-lock
    // and unwinder-lock walls that made wide counts degrade are gone.
    // print_line keeps it message-catalog-free, like its INDEXTXN sibling.
    // @dottalk.subusage v1
    // parent: SET
    // sub: PARALLEL
    // category: index
    // tier: public
    // status: experimental
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // brief: Worker count for parallel read-only SQLSEL scans (default OFF).
    //   OFF/0 keeps every statement on the serial path. <n> (2..64) fans
    //   eligible single-table scans across n workers with private cursors
    //   (AIF-120 R21). Statements the pool cannot serve honestly (DML,
    //   subquery predicates, memo columns, small tables) report the decline
    //   and run serial. Deliberately message-catalog-free (print_line).
    //   ON resolves to the session's DEFAULT width (compiled 8 per the OQ-P1
    //   curve; movable with SET PARALLEL DEFAULT <n> or DOTTALK_PARALLEL_ON
    //   -- the post-PERF-4 curve measured 12 winning both probe statements
    //   on the reference 185H).
    // usage:
    //   SET PARALLEL
    //   SET PARALLEL <n>|ON|OFF
    //   SET PARALLEL DEFAULT <n>
    //   SET PARALLEL STATUS|CHECK
    //   SET PARALLEL USAGE|HELP|?
    if (opt == "PARALLEL") {
        const auto report = [&]() {
            const int n = S.parallel_workers.load();
            if (n <= 1) cli::cmdout::print_line("SET PARALLEL: OFF");
            else cli::cmdout::print_line("SET PARALLEL: " + std::to_string(n) + " worker(s)");
        };
        const auto usage = [&]() {
            cli::cmdout::print_line("Usage: SET PARALLEL <n>|ON|OFF|DEFAULT <n>   (default OFF; ON = "
                                    + std::to_string(cli::Settings::parallelOnWorkers())
                                    + "; n in 2..64)");
        };
        const auto parse_width = [&](const std::string& u, int& out) -> bool {
            int n = 0;
            if (u.empty()) return false;
            for (char c : u) { if (c < '0' || c > '9') return false; n = n * 10 + (c - '0'); if (n > 1000) break; }
            if (n < 2 || n > 64) return false;
            out = n;
            return true;
        };
        std::string tok;
        if (!(args >> tok)) { report(); return; }
        const std::string up = up_copy(tok);
        if (up == "STATUS" || up == "CHECK") {
            report();
            cli::cmdout::print_line("SET PARALLEL: ON = " + std::to_string(cli::Settings::parallelOnWorkers())
                                    + " worker(s) (SET PARALLEL DEFAULT <n> to change)");
            return;
        }
        if (up == "USAGE" || up == "HELP" || up == "?") { usage(); return; }
        if (up == "DEFAULT") {
            std::string dtok;
            int n = 0;
            if (!(args >> dtok) || !parse_width(up_copy(dtok), n)) { usage(); return; }
            cli::Settings::setParallelOnWorkers(n);
            cli::cmdout::print_line("SET PARALLEL: ON now means " + std::to_string(n)
                                    + " worker(s) (session only; the active width is unchanged)");
            return;
        }
        if (up == "OFF" || up == "0" || up == "1") {
            cli::Settings::setParallelWorkers(0);
            report();
            return;
        }
        if (up == "ON") {
            cli::Settings::setParallelWorkers(cli::Settings::parallelOnWorkers());
            report();
            return;
        }
        int n = 0;
        if (!parse_width(up, n)) { usage(); return; }
        cli::Settings::setParallelWorkers(n);
        report();
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET ERRORSTOP [TO] OFF|WARNING|ERROR
    // Compatibility form of the native STOP_ON_ERROR command. Sets the severity
    // at which a running DotScript aborts. Errors derive from messaging: the
    // threshold is compared against the severity carried by the recorded
    // canonical error code.
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: ERRORSTOP
    // category: script
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Compatibility form of the native STOP_ON_ERROR command. Sets the
    //   severity at which a running DotScript aborts, compared against the
    //   severity carried by the recorded canonical error code. Strips an
    //   inline && comment before parsing. Bare form reports the threshold.
    //   AIF-067: absent from SetUsageText, so previously undiscoverable.
    // usage:
    //   SET ERRORSTOP
    //   SET ERRORSTOP [TO] OFF|WARNING|ERROR
    if (opt == "ERRORSTOP") {
        std::string tail = ltrim_copy(rest(args));
        {
            // Accept an optional leading TO (SET ERRORSTOP TO ERROR).
            std::istringstream ts(tail);
            std::string first;
            ts >> first;
            if (up_copy(first) == "TO") {
                tail = ltrim_copy(rest(ts));
            }
        }

        // Drop an inline "&&" comment and keep the first token as the severity.
        {
            const std::string::size_type amp = tail.find("&&");
            if (amp != std::string::npos) tail.erase(amp);
        }
        std::string sev;
        {
            std::istringstream sev_toks(tail);
            sev_toks >> sev;
        }

        if (sev.empty()) {
            cli::cmdout::print_info(
                "SET ERRORSTOP",
                std::string("threshold is ") +
                    xbase::error::errorstop_level_name(xbase::error::get_errorstop()));
            return;
        }

        bool ok = false;
        const xbase::error::errorstop_level lvl =
            xbase::error::parse_errorstop_level(sev, &ok);
        if (!ok) {
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            cli::cmdout::print_info(
                "SET ERRORSTOP",
                std::string("invalid severity '") + sev + "'; use OFF, WARNING, or ERROR.");
            return;
        }

        xbase::error::set_errorstop(lvl);
        cli::cmdout::print_info(
            "SET ERRORSTOP",
            std::string("threshold set to ") + xbase::error::errorstop_level_name(lvl));
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET CASE
    // Routes Fox-style SET CASE ON|OFF through the SETCASE handler.
    // Direct SETCASE remains available through the command registry.
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: CASE
    // aliases: SETCASE
    // category: settings
    // tier: public
    // status: supported
    // disp-style: routed
    // handler: cmd_SETCASE
    // usage-access: SET USAGE
    // summary:
    //   Fox-style spelling routed to the SETCASE handler. Direct SETCASE
    //   remains independently registered in the command registry, which is
    //   why it resolves through two paths.
    // usage:
    //   SET CASE ON|OFF
    if (opt == "CASE" || opt == "SETCASE") {
        std::istringstream r(rest(args));
        cmd_SETCASE(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET NEAR
    // SEEK remains exact while NEAR is OFF. When NEAR is ON, SEEK/FIND
    // may later use nearest greater/equal ordered-key behavior.
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: NEAR
    // aliases: SETNEAR
    // category: navigation
    // tier: public
    // status: supported
    // disp-style: routed
    // handler: cmd_SETNEAR
    // usage-access: SET USAGE
    // summary:
    //   SEEK stays exact while NEAR is OFF. When ON, SEEK/FIND may use
    //   nearest greater-or-equal ordered-key behaviour.
    // usage:
    //   SET NEAR ON|OFF
    if (opt == "NEAR" || opt == "SETNEAR") {
        std::istringstream r(rest(args));
        cmd_SETNEAR(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET EDITOR TO <value|DEFAULT|OFF>
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: EDITOR
    // category: settings
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Choose the external editor. TO is REQUIRED here, unlike LANGUAGE
    //   or ERRORSTOP where it is optional.
    // usage:
    //   SET EDITOR TO <command>
    //   SET EDITOR TO DEFAULT
    //   SET EDITOR TO OFF
    if (opt == "EDITOR") {
        std::string sub;
        args >> sub;

        if (sub.empty()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetEditorUsageText);
            return;
        }

        sub = up_copy(sub);
        if (sub != "TO") {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetEditorUsageText);
            return;
        }

        std::string tail = ltrim_copy(rest(args));
        if (tail.empty()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetEditorUsageText);
            return;
        }

        const std::string tail_up = up_copy(tail);

        if (tail_up == "OFF") {
            S.editor.mode = cli::EditorMode::Off;
            S.editor.command.clear();
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetEditorOffStatusText);
            return;
        }

        if (tail_up == "DEFAULT") {
            S.editor.mode = cli::EditorMode::Default;
            S.editor.command.clear();
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetEditorDefaultStatusText);
            return;
        }

        S.editor.mode = cli::EditorMode::Custom;
        S.editor.command = tail;

        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetEditorCustomStatusText,
            {{"value", S.editor.command}});
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET DEVICE TO SCREEN|FILE <path>|PRINTER [name]|NULL
    // Fox-style alias for PRN
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: DEVICE
    // category: output
    // tier: public
    // status: supported
    // disp-style: inline
    // handler: cmd_SET
    // usage-access: SET USAGE
    // summary:
    //   Fox-style alias for PRN. TO is required. PRINTER with no name
    //   stages the default printer.
    //   CONSOLE is accepted as a synonym for SCREEN, and OFF for NULL;
    //   neither synonym appears in SetUsageText.
    // usage:
    //   SET DEVICE TO SCREEN|CONSOLE
    //   SET DEVICE TO FILE <path>
    //   SET DEVICE TO PRINTER [name]
    //   SET DEVICE TO NULL|OFF
    if (opt == "DEVICE") {
        std::string sub;
        args >> sub;

        if (up_copy(sub) != "TO") {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetDeviceUsageText);
            return;
        }

        std::string mode;
        args >> mode;
        mode = up_copy(mode);

        if (mode == "SCREEN" || mode == "CONSOLE") {
            R.set_dest_console();
            R.console_note(cli::cmdout::message_text(
                dottalk::helpdata::MessageId::SetPrnConsoleNoteText));
            return;
        }

        if (mode == "NULL" || mode == "OFF") {
            R.console_note(cli::cmdout::message_text(
                dottalk::helpdata::MessageId::SetPrnNullNoteText));
            R.set_dest_null();
            return;
        }

        if (mode == "FILE") {
            std::string path = ltrim_copy(rest(args));
            if (path.empty()) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::SetDeviceFileUsageText);
                return;
            }
            if (!R.set_dest_file(path)) {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SetDeviceFileFailedText,
                    {{"path", path}});
                return;
            }
            R.console_note(cli::cmdout::message_text(
                dottalk::helpdata::MessageId::SetPrnFileNoteText,
                {{"path", R.prn_file_path()}}));
            return;
        }

        if (mode == "PRINTER") {
            std::string printer_name = ltrim_copy(rest(args));
            if (!R.set_dest_printer(printer_name)) {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SetDevicePrinterFailedText);
                return;
            }
            if (R.prn_uses_default_printer()) {
                R.console_note(cli::cmdout::message_text(
                    dottalk::helpdata::MessageId::SetPrnPrinterDefaultStagedNoteText));
            } else {
                R.console_note(cli::cmdout::message_text(
                    dottalk::helpdata::MessageId::SetPrnPrinterNamedStagedNoteText,
                    {{"name", R.prn_printer_name()}}));
            }
            return;
        }

        cli::cmdout::print_message(dottalk::helpdata::MessageId::SetDeviceUsageText);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET UNIQUE
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: UNIQUE
    // category: index
    // tier: public
    // status: supported
    // disp-style: routed
    // handler: cmd_SET_UNIQUE
    // usage-access: SET USAGE
    // summary:
    //   Routed to the SET_UNIQUE handler; see that command for argument
    //   detail. PRIMARY designates the table's primary key (implies ON,
    //   stamped durably into the x64 header; refused where the header
    //   cannot carry it). This line was missing until 2026-09-23 although
    //   the spelling shipped 2026-09-06 -- PKP_G1's comment named the gap.
    //   ON|OFF in a database that keeps SYSRULE/SYSRULEBIND is written to the
    //   field binding's UNIQUE_FLG and survives a restart (AIF-184 P4,
    //   2026-12-08); a text-ruled database is never converted implicitly.
    // usage:
    //   SET UNIQUE FIELD <name> ON|OFF
    //   SET UNIQUE FIELD <name> PRIMARY
    if (opt == "UNIQUE") {
        std::istringstream r(rest(args));
        cmd_SET_UNIQUE(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET AUTOINC
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: AUTOINC
    // category: index
    // tier: public
    // status: supported
    // disp-style: routed
    // handler: cmd_SET_AUTOINC
    // usage-access: SET AUTOINC USAGE
    // summary:
    //   Declares the field whose value the table numbers on every new row,
    //   and lists it when given no field. VFP tables, on an integer (I)
    //   field; the next number is kept in the table file, as Visual FoxPro
    //   keeps it. The field is read-only from then on. An x64 table numbers
    //   its primary key instead (SET UNIQUE FIELD <name> PRIMARY).
    // usage:
    //   SET AUTOINC
    //   SET AUTOINC FIELD <name> [NEXT <n>] [STEP <s>]
    //   SET AUTOINC FIELD <name> OFF
    if (opt == "AUTOINC") {
        std::istringstream r(rest(args));
        cmd_SET_AUTOINC(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET PATH
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: PATH
    // category: workspace
    // tier: public
    // status: supported
    // disp-style: routed
    // handler: cmd_SETPATH
    // usage-access: SET USAGE
    // summary:
    //   Routed to the SETPATH handler. Governs the DBF path protocol:
    //   SETPATH DBF <dir> then BARE table names.
    // usage:
    //   SET PATH <slot> <path>
    if (opt == "PATH") {
        std::istringstream r(rest(args));
        cmd_SETPATH(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET INDEX
    // ─────────────────────────────────────────────────────────────
#if DOTTALK_HAS_XINDEX
    // @dottalk.subusage v1
    // parent: SET
    // sub: INDEX
    // category: index
    // tier: public
    // status: supported
    // disp-style: routed
    // handler: cmd_SETINDEX
    // build-gate: DOTTALK_HAS_XINDEX
    // usage-access: SET USAGE
    // summary:
    //   Routed to the SETINDEX handler. Present only when the index
    //   subsystem is compiled in.
    // usage:
    //   SET INDEX TO <file>
    if (opt == "INDEX") {
        std::istringstream r(rest(args));
        cmd_SETINDEX(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET ORDER
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: ORDER
    // category: index
    // tier: public
    // status: supported
    // disp-style: routed
    // handler: cmd_SETORDER
    // build-gate: DOTTALK_HAS_XINDEX
    // usage-access: SET USAGE
    // summary:
    //   Routed to the SETORDER handler. Tag 0 clears the controlling
    //   order. Present only when the index subsystem is compiled in.
    // usage:
    //   SET ORDER TO [TAG] <tag> [ASC|DESC|ASCENDING|DESCENDING]
    //   SET ORDER TO 0
    if (opt == "ORDER") {
        std::istringstream r(rest(args));
        cmd_SETORDER(A, r);
        return;
    }
#endif

#if DOTTALK_WITH_DEV
    // ─────────────────────────────────────────────────────────────
    // SET FILTER
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: FILTER
    // category: navigation
    // tier: developer
    // status: supported
    // disp-style: routed
    // handler: cmd_SETFILTER
    // build-gate: DOTTALK_WITH_DEV
    // usage-access: SET USAGE
    // summary:
    //   Routed to the SETFILTER handler. Developer/transitional surface.
    // usage:
    //   SET FILTER TO <expr>
    if (opt == "FILTER") {
        std::istringstream r(rest(args));
        cmd_SETFILTER(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET RELATION
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: RELATION
    // category: relations
    // tier: developer
    // status: supported
    // disp-style: routed
    // handler: cmd_SET_RELATION
    // build-gate: DOTTALK_WITH_DEV
    // usage-access: SET USAGE
    // summary:
    //   Singular form, routed to cmd_SET_RELATION. Distinct handler from
    //   the plural SET RELATIONS -- they are not spellings of one another.
    // usage:
    //   SET RELATION <args...>
    if (opt == "RELATION") {
        std::istringstream r(rest(args));
        cmd_SET_RELATION(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET RELATIONS
    // ─────────────────────────────────────────────────────────────
    // CORRECTED 2026-07-27. The contract below previously read
    // "disp-style: routed / handler: cmd_SET_RELATIONS", describing a path the
    // dispatcher never takes -- and it had already been generated into
    // SET USAGE and seeded into SYSSUBCMD before anyone checked.
    //
    // THE ARM BELOW IS DEAD CODE. shell_api_extras.cpp:79 rewrites the line
    // before shell_dispatch runs, so `opt` can never equal "RELATIONS" here.
    // Left in place rather than deleted: removing it is a behaviour change that
    // wants its own lane, and a dead arm that is LABELLED is safer than one
    // silently removed from under a reader who expects it. Tracked as owed.
    //
    // NOTE THIS PROSE SITS ABOVE THE CONTRACT, NOT INSIDE IT. When it followed
    // the `usage:` list, the harvester collected these sentences AS USAGE LINES
    // -- SYSSUBCMD's RELATIONS row shipped with
    // "syntax=SET RELATIONS <args...> | CORRECTED 2026-07-27. This contract
    // previously read". A contract block is a machine-read region; commentary
    // goes before it or after a blank line, never trailing inside it.

    // @dottalk.subusage v1
    // parent: SET
    // sub: RELATIONS
    // category: relations
    // tier: developer
    // status: supported
    // disp-style: rewritten
    // handler: cmd_REL
    // build-gate: DOTTALK_WITH_DEV
    // usage-access: SET USAGE
    // summary:
    //   Plural form. REWRITTEN BEFORE DISPATCH: preprocess_for_dispatch turns
    //   `SET RELATIONS <args>` into `REL <args>`, so this reaches the native
    //   relation engine (the cmd_rel.cpp house-SQL family), NOT the ladder arm
    //   below. Contrast the SINGULAR SET RELATION, which is not rewritten and
    //   is the VFP-compatibility front-end over relations_api.
    // usage:
    //   SET RELATIONS <args...>
    if (opt == "RELATIONS") {
        std::istringstream r(rest(args));
        cmd_SET_RELATIONS(A, r);
        return;
    }

#endif

#if DOTTALK_HAS_XINDEX
    // SET CNX is available in both legacy and LMDB index profiles.
    // @dottalk.subusage v1
    // parent: SET
    // sub: CNX
    // category: index
    // tier: developer
    // status: supported
    // disp-style: routed
    // handler: cmd_SETCNX
    // build-gate: DOTTALK_HAS_XINDEX
    // usage-access: SET USAGE
    // summary:
    //   Available in BOTH legacy and LMDB index profiles, unlike CDX and
    //   LMDB which are LMDB-profile only.
    // usage:
    //   SET CNX [TO] <container.cnx>
    if (opt == "CNX") {
        std::istringstream r(rest(args));
        cmd_SETCNX(A, r);
        return;
    }
#endif

#if DOTTALK_WITH_INDEX
    // SET CDX / LMDB are LMDB-index profile commands.
    // @dottalk.subusage v1
    // parent: SET
    // sub: CDX
    // category: index
    // tier: developer
    // status: supported
    // disp-style: routed
    // handler: cmd_SETCDX
    // build-gate: DOTTALK_WITH_INDEX
    // usage-access: SET USAGE
    // summary:
    //   LMDB-index-profile command, routed to the SETCDX handler.
    // usage:
    //   SET CDX [TO] <container.cdx>
    if (opt == "CDX") {
        std::istringstream r(rest(args));
        cmd_SETCDX(A, r);
        return;
    }

    // ─────────────────────────────────────────────────────────────
    // SET LMDB
    // ─────────────────────────────────────────────────────────────
    // @dottalk.subusage v1
    // parent: SET
    // sub: LMDB
    // category: index
    // tier: developer
    // status: supported
    // disp-style: routed
    // handler: cmd_SETLMDB
    // build-gate: DOTTALK_WITH_INDEX
    // usage-access: SET USAGE
    // summary:
    //   LMDB-index-profile command, routed to the SETLMDB handler.
    //   See AIF-065 for the mapsize ladder defect on the writer side.
    // usage:
    //   SET LMDB <args...>
    if (opt == "LMDB") {
        std::istringstream r(rest(args));
        cmd_SETLMDB(A, r);
        return;
    }
#endif

    print_set_usage();
}
