// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what a row of HOUSE_Regions means to a desktop app, and which one counts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental
#include "uidef_region.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace uidef::region {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// "zh_Hant_TW.UTF-8" to language zh and country tw; a part that is not there is empty.
struct Code { std::string language, country; };
Code code_of(const std::string& text) {
    std::string s = lower(text.substr(0, text.find_first_of(".@")));
    std::replace(s.begin(), s.end(), '_', '-');
    Code out;
    for (std::size_t at = 0, n = 0; at <= s.size(); ++n) {
        const std::size_t end = std::min(s.find('-', at), s.size());
        const std::string part = s.substr(at, end - at);
        at = end + 1;
        if (n == 0) out.language = part;
        else if (part.size() == 2 && out.country.empty()) out.country = part;
    }
    return out;
}

const Region* exact(const Table& table, const std::string& id) {
    for (const auto& r : table.rows) if (lower(r.id) == lower(id)) return &r;
    return nullptr;
}

} // namespace

Table read(const std::string& path) {
    auto found = uidef::rows::read(path, "table of regions", {"region_id", "ordinal", "title", "date_order", "date_mark", "decimal_mark", "thousands_mark"});
    if (found.error.empty()) return plan(std::move(found.rows));
    Table out;
    out.error = found.error;
    return out;
}

Table plan(std::vector<uidef::rows::Row> rows) {
    Table out;
    std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {
        return std::atoi(a.at("ordinal").c_str()) < std::atoi(b.at("ordinal").c_str());
    });
    const auto one_of = [](const std::string& s, std::initializer_list<const char*> all) {
        return std::any_of(all.begin(), all.end(), [&](const char* a) { return s == a; });
    };
    for (const auto& r : rows) {
        Region g{r.at("region_id"), r.at("title"), {r.at("date_order"), r.at("date_mark"), r.at("decimal_mark"), r.at("thousands_mark")}};
        const auto say = [&](const std::string& what) { out.problems.push_back("Region " + g.id + ": " + what + " It is left out."); };
        auto& s = g.style;
        if (code_of(g.id).country.empty()) { say("Region_ID must be a language and a country, such as de-DE."); continue; }
        if (exact(out, g.id)) { say("another row has the same Region_ID."); continue; }
        if (!one_of(s.date_order, {"DMY", "MDY", "YMD"})) { say("Date_Order must be DMY, MDY or YMD, not \"" + s.date_order + "\"."); continue; }
        if (!one_of(s.date_mark, {"/", ".", "-"})) { say("Date_Mark must be / . or -, not \"" + s.date_mark + "\"."); continue; }
        if (!one_of(s.decimal, {".", ","})) { say("Decimal_Mark must be a point or a comma, not \"" + s.decimal + "\"."); continue; }
        if (!one_of(s.thousands, {".", ",", "'", "space"}) || s.thousands == s.decimal) {
            say("Thousands_Mark must be a point, a comma, ' or the word space, and not the decimal mark; not \"" + s.thousands + "\".");
            continue;
        }
        if (s.thousands == "space") s.thousands = "\xC2\xA0";   // one that no line breaks at
        if (g.title.empty()) g.title = g.id;
        out.rows.push_back(std::move(g));
    }
    if (out.rows.empty()) out.error = "The table of regions has no row this app can use.";
    return out;
}

const Region* find(const Table& table, const std::string& code) {
    const Code want = code_of(code);
    const Region *country = nullptr, *language = nullptr;
    for (const auto& r : table.rows) {
        const Code has = code_of(r.id);
        const bool c = has.country == want.country, l = has.language == want.language;
        if (c && l) return &r;
        if (c && !country) country = &r;
        if (l && !language) language = &r;
    }
    return country ? country : language;
}

const Region* own(const Table& table, const Wishes& w) {
    const std::string& code = lower(w.app) == "auto" ? w.computer : w.app;
    return code.empty() ? nullptr : find(table, code);
}

const Region* chosen(const Table& table, const Wishes& w) {
    const Region* mine = exact(table, w.person);
    return mine ? mine : own(table, w);
}

cli::picture::Style style(const Table& table, const Wishes& w) {
    const Region* r = chosen(table, w);
    cli::picture::Style out = r ? r->style : cli::picture::Style{};
    for (const auto& f : formats()) if (lower(f.name) == lower(w.format)) { out.date_order = f.order; out.date_mark = f.mark; }
    return out;
}

const std::vector<Format>& formats() {
    static const std::vector<Format> all = {
        {"AMERICAN", "MDY", "/"}, {"ANSI", "YMD", "."}, {"BRITISH", "DMY", "/"}, {"FRENCH", "DMY", "/"}, {"GERMAN", "DMY", "."}, {"ITALIAN", "DMY", "-"},
        {"JAPAN", "YMD", "/"}, {"TAIWAN", "YMD", "/"}, {"USA", "MDY", "-"}, {"MDY", "MDY", "/"}, {"DMY", "DMY", "/"}, {"YMD", "YMD", "/"},
    };
    return all;
}

std::string day_like(const cli::picture::Style& s) { return cli::picture::apply_for_type("20261231", 'D', "@D", s); }
std::string number_like(const cli::picture::Style& s) { return cli::picture::apply_for_type("1234.56", 'N', "9,999.99", s); }

} // namespace uidef::region
