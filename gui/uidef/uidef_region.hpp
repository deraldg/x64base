// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: how a region writes dates and numbers, a row of HOUSE_Regions, for the desktop apps
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_region.hpp -- owner "agree and accept al" 2027-01-01 PT, step 3
// of the optional pieces. dottalkpp/data/apps/README.md, "Language, region and time
// zone", has the columns and the order of what counts. The web page follows the
// same rules (gui/web/lib/region.js), and gui/web/test/region_cases.txt is run
// against both. No toolkit here.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "cli/picture.hpp"
#include "uidef_rows.hpp"

namespace uidef::region {

struct Region {
    std::string id, title;       // de-DE; Germany (German)
    cli::picture::Style style;
};

struct Table {
    std::vector<Region> rows;           // in the order of Ordinal
    std::vector<std::string> problems;  // a sentence for each row that is left out
    std::string error;                  // why the table cannot be used; empty = it can
};

Table read(const std::string& path);
Table plan(std::vector<uidef::rows::Row> rows);   // the rules alone

// The row for a code as a computer may write it (de-DE, de_DE.UTF-8, zh-Hant-TW):
// the same language and country, else the country, else the language, else null.
const Region* find(const Table& table, const std::string& code);

// What decides, the later ones first: the app's own Region ("auto" = the
// computer's), the person's region, the person's date format. Empty = nothing said.
struct Wishes { std::string app, computer, person, format; };
const Region* own(const Table& table, const Wishes& wishes);      // without the person's
const Region* chosen(const Table& table, const Wishes& wishes);
cli::picture::Style style(const Table& table, const Wishes& wishes);

// The date formats by their SET DATE names (AIF-182 ruling 3): name, order, mark.
struct Format { const char *name, *order, *mark; };
const std::vector<Format>& formats();

// 31 December 2026, and a number, written like that: what a choice shows.
std::string day_like(const cli::picture::Style& style);
std::string number_like(const cli::picture::Style& style);

} // namespace uidef::region
