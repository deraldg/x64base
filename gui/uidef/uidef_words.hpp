// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the shared words of the house apps in the person's language
// project: project.x64base.gui
// lane: AIF-120, AIF-201
// owner: member.derald
// status: experimental

// gui/uidef/uidef_words.hpp -- owner "you are free to proceed" 2027-01-01 PT
// (step 4 of the optional pieces). The words are the rows of
// dottalkpp/data/messaging/app_messages.csv; tools/gui/generate_gui_messages.py
// writes generated_app_words.hpp from it, and the web page's copy. The English
// text is the key (ruling P-c), so code reads as it did before, and a text with no
// row, or one whose English changed, shows in English. A program that never calls
// use() speaks English. tools/gui/check_app_words.py lists a text that goes round this.
#pragma once

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "generated_app_words.hpp"

namespace uidef::words {

inline std::size_t& column() { static std::size_t now = 0; return now; }

// A code of kLanguages, as helpdata::normalize_locale() writes it; false when
// there are no words in it, and nothing changes.
inline bool use(std::string_view code) {
    for (std::size_t i = 0; i < std::size(generated::kLanguages); ++i)
        if (code == generated::kLanguages[i].code) { column() = i; return true; }
    return false;
}
inline const char* language() { return generated::kLanguages[column()].code; }

// The text as it stands in the table, or the English.
inline std::string tr(std::string_view english) {
    if (column() == 0) return std::string(english);
    const auto* end = std::end(generated::kWords);   // sorted by the English
    const auto* at = std::lower_bound(std::begin(generated::kWords), end, english,
                                      [](const auto& row, std::string_view key) { return std::string_view(row[0]) < key; });
    return at != end && english == (*at)[0] ? std::string((*at)[column()]) : std::string(english);
}

// The same with {name} replaced by its value. A value is not looked at again.
inline std::string tr(std::string_view english, std::initializer_list<std::pair<const char*, std::string>> values) {
    const std::string text = tr(english);
    std::string out;
    for (std::size_t at = 0; at < text.size();) {
        const auto open = text.find('{', at), close = open == std::string::npos ? open : text.find('}', open);
        if (close == std::string::npos) { out += text.substr(at); break; }
        out += text.substr(at, open - at);
        const auto name = std::string_view(text).substr(open + 1, close - open - 1);
        const auto* value = std::find_if(values.begin(), values.end(), [&](const auto& v) { return name == v.first; });
        out += value != values.end() ? value->second : text.substr(open, close - open + 1);
        at = close + 1;
    }
    return out;
}

// The app's own words (owner "yess" 2027-01-01 PT, step 5): its title, its menu, its
// fields' captions and help. They are rows of the table its own row names in Words
// (uidef_app.hpp), for the language above, and the English text is the key here too.
inline std::map<std::string, std::string, std::less<>>& own_words() { static std::map<std::string, std::string, std::less<>> all; return all; }
inline std::string own(const std::string& english) {
    const auto at = own_words().find(english);
    return at == own_words().end() ? english : at->second;
}
// The same for what a table says about its fields (cli::fielddisp::FieldDescription).
template <class Fields> void own_fields(Fields& fields) {
    for (auto& f : fields) { f.caption = own(f.caption); f.help = own(f.help); }
}

} // namespace uidef::words
