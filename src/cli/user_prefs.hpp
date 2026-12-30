// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: saved member preferences at the console (USER PREF, and their effect at USER LOGIN)
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: supported

#pragma once

#include <sstream>

namespace cli::user_prefs {

// USER PREF [LIST | SET <name> <value> | CLEAR <name> | APPLY]
void command(std::istringstream& args);

// Put the logged-in member's saved preferences into effect and say so in one line.
void apply_saved();

// Undo what apply_saved() and USER PREF SET changed. A setting changed since then by its own
// command (SET LANGUAGE, COLOR) is the newer choice and stays.
void restore_session();

} // namespace cli::user_prefs
