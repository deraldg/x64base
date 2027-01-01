// @dottalk.file v1
// subsystem: gui
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "gui/core/localization.hpp"

#include "gui/core/generated_gui_messages.hpp"
#include "help/helpdata_messages.hpp"

#include <cstdlib>
#include <sstream>

namespace dottalk::gui {
namespace {

const generated::GuiMessageSeed* find_text(GuiTextId id) {
    for (const auto& row : generated::k_gui_message_seed) {
        if (row.id == id) {
            return &row;
        }
    }
    return nullptr;
}

const generated::GuiMessageSeed* find_text(std::string_view key) {
    for (const auto& row : generated::k_gui_message_seed) {
        if (key == row.key) {
            return &row;
        }
    }
    return nullptr;
}

std::string row_text(const generated::GuiMessageSeed& row, std::string_view locale) {
    const std::string normalized = normalize_locale(locale);
    if (normalized == "es") {
        return row.es;
    }
    if (normalized == "fr") {
        return row.fr;
    }
    if (normalized == "de") {
        return row.de;
    }
    if (normalized == "it") {
        return row.it;
    }
    if (normalized == "pt-BR") {
        return row.pt_br;
    }
    if (normalized == "nl") {
        return row.nl;
    }
    return row.en_us;
}

GuiTextId severity_id(Severity severity) {
    switch (severity) {
    case Severity::info:
        return GuiTextId::SeverityInfo;
    case Severity::warning:
        return GuiTextId::SeverityWarning;
    case Severity::error:
        return GuiTextId::SeverityError;
    }
    return GuiTextId::SeverityInfo;
}

} // namespace

// Which codes there are, and which other spellings mean one, is the engine's list
// (dottalk::helpdata::normalize_locale); there is no second one here. A language
// the Workbench has no texts for shows in English.
std::string normalize_locale(std::string_view locale) {
    // LANG on Linux: de_AT.UTF-8 or ca_ES@euro. What follows is not the language.
    const std::string code = helpdata::normalize_locale(std::string(locale.substr(0, locale.find_first_of(".@"))));
    for (const auto* known : generated::k_gui_message_locales) {
        if (code == known) {
            return code;
        }
    }
    return "en-US";
}

std::vector<std::string> available_gui_message_locales() {
    std::vector<std::string> locales;
    for (const auto* locale : generated::k_gui_message_locales) {
        locales.emplace_back(locale);
    }
    return locales;
}

bool is_gui_message_locale_supported(std::string_view locale) {
    const std::string normalized = normalize_locale(locale);
    for (const auto& supported : available_gui_message_locales()) {
        if (normalized == supported) {
            return true;
        }
    }
    return false;
}

LocaleContext locale_context_from_message_locale(std::string_view locale) {
    LocaleContext context;
    context.message_locale = normalize_locale(locale);
    context.display_locale = context.message_locale;
    context.parse_locale = context.message_locale;
    return context;
}

LocaleContext locale_context_from_environment() {
    const char* value = std::getenv("DOTTALK_GUI_LOCALE");
    if (!value || !*value) {
        value = std::getenv("DOTTALK_LOCALE");
    }
    if (!value || !*value) {
        value = std::getenv("LANG");
    }
    return locale_context_from_message_locale(value ? value : "en-US");
}

std::string gui_text_key(GuiTextId id) {
    const auto* row = find_text(id);
    return row ? row->key : std::string {};
}

std::string gui_text(GuiTextId id, const LocaleContext& locale) {
    const auto* row = find_text(id);
    return row ? row_text(*row, locale.message_locale) : std::string {};
}

std::string gui_text(std::string_view key, const LocaleContext& locale) {
    const auto* row = find_text(key);
    return row ? row_text(*row, locale.message_locale) : std::string {};
}

std::string render_label(std::string_view label_code,
                         std::string_view fallback,
                         const LocaleContext& locale) {
    if (!label_code.empty()) {
        const std::string resolved = gui_text(label_code, locale);
        if (!resolved.empty()) {
            return resolved;
        }
    }
    return std::string(fallback);
}

std::string render_status_text(const StatusMessage& message, const LocaleContext& locale) {
    const std::string resolved = gui_text(message.text_key.empty() ? message.code : message.text_key, locale);
    if (!resolved.empty()) {
        return resolved;
    }
    return message.text;
}

std::string render_status_line(const StatusMessage& message, const LocaleContext& locale) {
    std::ostringstream line;
    line << gui_text(severity_id(message.severity), locale) << ": ";
    if (!message.code.empty()) {
        line << '[' << message.code << "] ";
    }
    line << render_status_text(message, locale);
    if (!message.detail.empty()) {
        line << ' ' << message.detail;
    }
    return line.str();
}

} // namespace dottalk::gui
