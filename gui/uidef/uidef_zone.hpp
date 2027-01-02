// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: how a moment (a T field, stored in UTC) reads in a person's time zone, for the desktop apps
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_zone.hpp -- owner "start time zones" 2027-01-01 PT, step 6 of the
// optional pieces. dottalkpp/data/apps/README.md, "Time zone", has the rules. The web
// page follows the same ones (gui/web/lib/zone.js), and gui/web/test/zone_cases.txt is
// run against both. The zones and their clock changes are the system's own (IANA): on
// Windows from Windows 10 1903 on, elsewhere /usr/share/zoneinfo. Display only.
// No toolkit here.
#pragma once

#include <string>
#include <vector>

#include "cli/picture.hpp"

namespace uidef::zone {

// Does this system say what time zones there are? Without a list every moment reads as UTC.
bool listed();
// Is it a zone's IANA name? Without a list only how it is written counts.
bool known(const std::string& name);
// The zone under its present name (Asia/Calcutta is Asia/Kolkata), or as it came.
std::string present_name(const std::string& name);
// What can be picked: UTC, then every place the system lists, by name.
std::vector<std::string> names();
// This computer's own zone; empty when it does not say.
std::string computer();

// What decides, the later ones first: the app's own Time_Zone ("auto" = the
// computer's), the person's zone. A name that is no zone is passed over; then UTC.
std::string chosen(const std::string& app, const std::string& computer, const std::string& person);

// "America/Los Angeles (UTC-8)", with the difference it has now: what a choice shows.
std::string title(const std::string& name);

// A T field shown without a picture, or through one with room for more than a day,
// is a moment. Through any other picture it is a day, and a day never moves.
bool is_moment(const std::string& picture);

// 20261231214505 or "20261231 21:45:05", in UTC, as the zone's clocks showed it, with
// the difference: 12/31/2026 13:45:05 UTC-8. What is not a time comes back as it is.
std::string shown(const std::string& stored, const std::string& picture, const std::string& zone, const cli::picture::Style& style);

} // namespace uidef::zone
