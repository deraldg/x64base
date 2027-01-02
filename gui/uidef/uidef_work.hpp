// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: input screens that do a piece of work: a form that is rows, and the app's own program that does the step
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_work.hpp -- owner 2026-12-26: "what about the application
// itself, the input screens, and report screens?" A list with Add row and
// Commit edits changes one table. A step of a business changes several at once,
// by rules: taking an order, reporting a step of work, sending an invoice. Such
// a step is a work form here: its boxes are rows of a table, and one program in
// the app's folder does it, the same rules the command line uses.
//
// Prior art: a transaction screen in SAP (VA01, CO11N) with its Simulate button;
// FoxPro's action queries behind a form. As there, the screen holds no rules.
//
// The table (HOUSE_Apps column Work) is <Folder>/work/<Work>.dbf, all character
// but Ordinal:
//   Form_ID   the name a menu row's target or a button's Target uses
//   Ordinal   order of the boxes; the form's own row is the one with no Field
//   Field     the name the program gets the value by
//   Caption   beside the box; on the form's row: its title
//   Kind      choice, text, number, date, check or secret (a password: dots, and
//             never in the request)
//   Choices   for a choice: a View of the app's screens. Its first column is the
//             value; what is shown is the others, or the first when it is alone
//   Take      a field of the list on screen: the box starts with the selected row's
//   Preset    what the box starts with otherwise; on the form's row: the button
//   Needed    Y: it cannot be left empty
//   Help      under the pointer; on the form's row: what the step does
//
// The program is <Folder>/work/work.py, always: a row cannot name another one.
// It is run as  python -I work.py <request> <answer>. The request has lines
// Name=value: form, try (1 = write nothing, only say what would happen), dbf and
// lmdb (the app's folders), then the fields. The answer's first line is OK, NO
// (refused: nothing was written) or WRONG; then what to show. A line
// "OPEN <path>" shows a page it made, which must be in the app's data copy.
//
// A secret reaches the program in its environment, as UIDEF_SECRET_<Name>, and
// nowhere else. A line "SIGNEDIN <Name> <who>" in an OK answer says that it was
// right: the app keeps it in memory, and gives it to every later step as
// UIDEF_SECRET, with UIDEF_WHO=<who>. So each step can ask the engine again.
// "SIGNEDIN" alone forgets it, and so does closing the app. Nothing of it is on disk.
//
// The app lets go of its tables while the program runs (Provider::step_aside)
// and reads its lists again afterwards. Not over a server: the tables are the
// server's then.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

class wxFrame;
struct wxExecuteEnv;

namespace uidef::data { class Provider; }

namespace uidef::work {

struct Field { std::string name, caption, kind, choices, take, preset, help; bool needed = false; };
struct Form { std::string id, title, about, button; std::vector<Field> fields; };
struct Forms {
    std::map<std::string, Form> all;       // by id in upper case
    std::vector<std::string> problems;     // a sentence each; such a row is left out
    std::string error;                     // why the table cannot be used; empty = it can
    // What the forms say to a person, as Document::say() (uidef_document.hpp). A
    // caption or button the table left empty is not the table's text, so it is not asked about.
    void say(const std::function<std::string(const std::string&)>& say);
};
// has_view: is there such a View? For the checker and the app alike.
Forms read(const std::string& path, const std::function<bool(const std::string&)>& has_view);

// Empty: the target names a form.
std::string refuse(const Forms& forms, const std::string& target);

#ifdef UIDEF_WORK_WINDOW
// Runs another program over the app's tables and waits: the app lets go of them
// first and opens them again afterwards. why: it did not start, and nothing ran.
// back: what could not be opened again. its: the environment it gets, when that
// is not simply the app's own (a sign-in goes only there).
struct Ran { std::string why, back; long code = -1; long long ms = 0; };
Ran run_aside(uidef::data::Provider& data, const std::vector<std::string>& words, const wxExecuteEnv* its = nullptr);

struct Setup {
    Forms forms;
    std::string program;                                                // work.py
    std::function<std::string(const std::string& view)> select;         // a View's SELECT
};
void open(wxFrame* frame, uidef::data::Provider& data, const Setup& setup, const std::string& form);
#endif

} // namespace uidef::work
