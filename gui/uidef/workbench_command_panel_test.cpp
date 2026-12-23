// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the TupTalk page's model: a verb added only to a contract shows as a form; the line each form builds; the state report
// project: project.x64base.gui
// lane: self-describing-objects
// owner: member.derald
// status: candidate
//
// DQ-0069 step 3. The HELP store is a private one, built here from a copy of
// the real src/cli/cmd_tuptalk.cpp plus two usage lines that no code knows. They
// must come out as forms, which is the point of the page. --keep leaves the
// data folder and prints it, for the page's own smoke (verify_workbench.py).
#include "workbench_session.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
namespace fs = std::filesystem;
using namespace dottalk::workbench;
using nlohmann::ordered_json;
static void require(bool value, const std::string& why) { if (!value) throw std::runtime_error(why); }
static std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    require(static_cast<bool>(in), "cannot read " + file.string());
    return {std::istreambuf_iterator<char>(in), {}};
}
static void write(const fs::path& file, const std::string& text) {
    std::ofstream(file, std::ios::binary) << text;
    require(text_of(file) == text, "cannot write " + file.string());
}
static const PanelForm& form(const PanelCommand& c, const std::string& line) {
    const auto it = std::find_if(c.forms.begin(), c.forms.end(), [&](const auto& f) { return f.line == line; });
    require(it != c.forms.end(), "no form '" + line + "'");
    return *it;
}
// want empty: the line must be refused, for a reason that says `why`.
static void builds(const PanelForm& f, const std::vector<std::string>& values, const std::string& want, const std::string& why = {}) {
    std::string line, said;
    const bool ok = build_command_line(f, values, line, said);
    require(ok == why.empty(), f.line + ": '" + line + "' / '" + said + "'");
    if (ok) require(line == want, f.line + " built '" + line + "', want '" + want + "'");
    else require(said.find(why) != std::string::npos, f.line + " refused with '" + said + "', want '" + why + "'");
}

int main(int argc, char** argv) {
    const bool keep = argc > 1 && std::string(argv[1]) == "--keep";
    fs::path root;
    try {
        const fs::path source = fs::path(DOTTALK_SOURCE_ROOT);
        root = fs::temp_directory_path() / ("workbench_panel_" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto data = root / "data";
        for (const char* dir : {"help", "dbf", "indexes", "lmdb", "workspaces", "sys", "tmp", "scripts"})
            require(fs::create_directories(data / dir), "fixture folders");
        fs::create_directories(root / "bin");

        const auto real = text_of(source / "src/cli/cmd_tuptalk.cpp");
        const std::string last = "//   TUPTALK PUSH ROW\n";
        const auto usage = real.find("// usage:");
        const auto at = real.find(last, usage);
        require(usage != std::string::npos && at != std::string::npos, "TUPTALK's usage lines moved; update this test");
        // Two steps, as in life: the store as it is, then a contract with new lines.
        const auto contract = root / "cmd_tuptalk.cpp";
        write(contract, real);
        const auto sample = source / "dottalkpp/data/systems/describe_command_fixture/describe_command_sample.cpp";

        WorkbenchSession session;
        auto submit = [&](Request r) {
            auto value = session.submit(std::move(r)).get();
            require(value.ok(), value.error + "\n" + value.transcript);
            return value;
        };
        auto command = [&](const std::string& line) { Request r; r.action = Action::Command; r.name = line; return submit(std::move(r)); };
        auto panel = [&](const std::string& name, const std::string& line = {}) {
            Request r; r.action = Action::CommandPanel; r.name = name; r.payload = line;
            auto value = submit(std::move(r));
            require(value.panel.filled, "the snapshot answers the page");
            return value;
        };
        const auto help = (data / "help").generic_string();
        const std::string build = "CMDHELP BUILD " + help + " " + contract.generic_string() + " " + sample.generic_string() +
            " " + (source / "src/cli/cmd_tupvalidate.cpp").generic_string() + " " + (source / "src/cli/cmd_tupexport.cpp").generic_string();
        command(build);
        command("SET PATH HELP " + help);

        // Opening the page: forms, what the command changes, the store's date,
        // an empty buffer. Nothing in the transcript, because nothing ran.
        auto s = panel("TUPTALK");
        const auto before = s.panel.command.forms.size();
        require(s.panel.command.ok(), s.panel.command.error);
        require(s.transcript.empty(), "opening the page ran something: " + s.transcript);
        require(s.panel.command.changes == "Can change: tuptalk-buffer filesystem", s.panel.command.changes);
        require(s.panel.command.state_report == "TUPTALK LIST AS JSON", "state report: " + s.panel.command.state_report);
        require(s.panel.command.warning.empty(), s.panel.command.warning);
        require(s.panel.command.store_built.size() == 10 && s.panel.command.store_built.rfind("20", 0) == 0,
            "store date: " + s.panel.command.store_built);
        require(s.panel.report.error.empty() && s.panel.report.rows.empty() && s.panel.report.note == "0 entries",
            "empty buffer: " + s.panel.report.note + s.panel.report.error);
        for (const auto& f : s.panel.command.forms) require(f.readable, f.line + ": " + f.why_not);
        require(std::find(panel_commands().begin(), panel_commands().end(), "TUPTALK") != panel_commands().end(), "TUPTALK is offered");

        // Every form of TUPTALK, filled in.
        const auto& tt = s.panel.command;
        builds(form(tt, "TUPTALK"), {}, "TUPTALK");
        builds(form(tt, "TUPTALK ADD N <len> <dec> <raw>"), {"10", "2", "1,234.50"}, "TUPTALK ADD N 10 2 1,234.50");
        builds(form(tt, "TUPTALK ADD N <len> <dec> <raw>"), {"10", " ", "x"}, "", "Fill in dec.");
        builds(form(tt, "TUPTALK ADD N <len> <dec> <raw>"), {"10", "2", "one\ntwo"}, "", "one line");
        builds(form(tt, "TUPTALK ADD <C|D|L> <len> <raw>"), {"C", "20", "two words"}, "TUPTALK ADD C 20 two words");
        builds(form(tt, "TUPTALK ADD <C|D|L> <len> <raw>"), {"", "20", "x"}, "", "Pick C|D|L.");
        builds(form(tt, "TUPTALK ADD <C|D|L> <len> <raw>"), {"N", "20", "x"}, "", "listed values");
        builds(form(tt, "TUPTALK ADD <C|D|L> <len> <raw>"), {"C", "20", "a // b"}, "", "starts a comment");
        builds(form(tt, "TUPTALK EXPORT CSV <path>"), {"\"C:/my files//out.csv\""}, "TUPTALK EXPORT CSV \"C:/my files//out.csv\"");

        // THE POINT: two lines added to the contract and nowhere else. After
        // CMDHELP BUILD they are forms, with their blanks, in contract order.
        const std::string added = "TUPTALK ZZTEST <thing> [TO <place>]", plain = "TUPTALK ZZPLAIN";
        std::string text = real;
        text.insert(at + last.size(), "//   " + added + "\n//   " + plain + "\n");
        write(contract, text);
        command(build);
        s = panel("TUPTALK");
        require(s.panel.command.forms.size() == before + 2, "two more forms, got " + std::to_string(s.panel.command.forms.size()));
        require(s.panel.command.forms[before].line == added && s.panel.command.forms[before + 1].line == plain, "in contract order");
        const auto& zz = form(s.panel.command, added);
        require(zz.readable && zz.inputs.size() == 2 && zz.inputs[0].label == "thing" && zz.inputs[0].required &&
            zz.inputs[1].label == "place" && !zz.inputs[1].required, "the added form's blanks");
        builds(zz, {"a", ""}, "TUPTALK ZZTEST a");
        builds(zz, {"a", "b"}, "TUPTALK ZZTEST a TO b");
        builds(zz, {"", "b"}, "", "Fill in thing.");

        // Run: the line's own output in the transcript, the report only in the grid.
        s = panel("TUPTALK", "TUPTALK ADD N 10 2 1,234.50");
        require(s.transcript.rfind("> TUPTALK ADD N 10 2 1,234.50\n", 0) == 0, s.transcript);
        require(s.transcript.find("describe_v1") == std::string::npos, "the report is not in the transcript");
        panel("TUPTALK", "TUPTALK ADD N 5 0 12ABC");
        s = panel("TUPTALK", "TUPTALK NORMALIZE");
        const auto& r = s.panel.report;
        require(r.error.empty(), r.error);
        const std::vector<std::string> columns{"index", "name", "source", "type", "length", "decimals", "raw", "norm", "state"};
        require(r.columns == columns, "the report's own keys are the columns");
        require(r.note == "2 entries: 1 ok, 1 invalid", r.note);
        require(r.rows.size() == 2 && r.rows[0][6] == "1,234.50" && r.rows[0][7] == "1234.5" && r.rows[0][8] == "ok" &&
            r.rows[1][6] == "12ABC" && r.rows[1][8] == "invalid",
            "both entries: '" + r.rows[0][6] + "' '" + r.rows[0][7] + "' " + r.rows[0][8] + ", '" + r.rows[1][6] + "' " + r.rows[1][8]);

        // The command box and the page share the engine, so the page sees this.
        command("TUPTALK RESET");
        require(panel("TUPTALK").panel.report.rows.empty(), "the buffer is the engine's own");

        // The reader is general: a sample command with options, a repeated
        // blank, lines it refuses, and no state report.
        s = panel("DSCSAMPLE");
        const auto& ds = s.panel.command;
        require(ds.ok() && ds.state_report.empty() && s.panel.report.columns.empty(), "no state report");
        require(ds.changes == "This command changes nothing.", ds.changes);
        const auto& onoff = form(ds, "DSCSAMPLE [ON | OFF]");
        builds(onoff, {""}, "DSCSAMPLE");
        builds(onoff, {"OFF"}, "DSCSAMPLE OFF");
        const auto& copy = form(ds, "DSCSAMPLE COPY <file>... [TO <folder> [NEW]]");
        require(copy.inputs.size() == 3 && copy.inputs[0].repeats && copy.inputs[2].is_switch && copy.inputs[2].label == "NEW", "COPY's inputs");
        builds(copy, {"a b", "", ""}, "DSCSAMPLE COPY a b");
        builds(copy, {"a", "out", ""}, "DSCSAMPLE COPY a TO out");
        builds(copy, {"a", "out", "on"}, "DSCSAMPLE COPY a TO out NEW");
        builds(copy, {"a", "", "on"}, "", "Fill in folder.");
        const auto& refused = form(ds, "DSCSAMPLE RUN SELECT ...");
        require(!refused.readable && refused.inputs.empty(), "an unreadable line is text");
        builds(refused, {}, "", "Not read as a form");

        // Step 4: the two siblings. Every line reads as a form; neither has a buffer.
        require(panel_commands() == std::vector<std::string>{"TUPTALK", "TUPVALIDATE", "TUPEXPORT"}, "the commands offered");
        s = panel("TUPVALIDATE");
        const auto tv = s.panel.command;
        require(tv.ok() && tv.state_report.empty() && tv.warning.empty() && tv.changes == "Can change: cursor", "TUPVALIDATE: " + tv.error + tv.changes);
        for (const auto& f : tv.forms) require(f.readable, f.line + ": " + f.why_not);
        const auto& check = form(tv, "TUPVALIDATE [<tuple-spec>] [FOR <expr>] [MAX <n>] [TRACE]");
        builds(check, {"", "", "", ""}, "TUPVALIDATE");
        builds(check, {"", "NUM > 1", "", ""}, "TUPVALIDATE FOR NUM > 1");
        builds(check, {"LNAME,NUM", "NUM > 1", "5", "on"}, "TUPVALIDATE LNAME,NUM FOR NUM > 1 MAX 5 TRACE");
        s = panel("TUPEXPORT");
        const auto te = s.panel.command;
        require(te.ok() && te.state_report.empty() && te.warning.empty() && te.changes == "Can change: filesystem", "TUPEXPORT: " + te.error + te.changes);
        for (const auto& f : te.forms) require(f.readable, f.line + ": " + f.why_not);
        const auto& csv = form(te, "TUPEXPORT CSV <path> [<tuple-spec>] [FOR <expr>]");
        builds(csv, {"", "*", ""}, "", "Fill in path.");
        builds(csv, {"out.csv", "", "NUM > 1"}, "TUPEXPORT CSV out.csv FOR NUM > 1");
        builds(form(te, "TUPEXPORT CSV <path> FIELDS <field-list> [FOR <expr>]"), {"\"a b.csv\"", "LNAME,NUM", ""},
            "TUPEXPORT CSV \"a b.csv\" FIELDS LNAME,NUM");
        s = panel("TUPEXPORT", "TUPEXPORT CSV out.csv");
        require(s.transcript.find("TUPEXPORT: no file open") != std::string::npos && s.panel.report.columns.empty(), s.transcript);

        // A command the store does not have says so; the page stays usable.
        s = panel("NOSUCH");
        require(!s.panel.command.ok() && s.panel.command.error.find("NOSUCH") != std::string::npos, "unknown command: " + s.panel.command.error);

        // The page runs the report without being asked, so a declared report
        // that is not one of the command's own lines is refused.
        const auto doc = ordered_json::parse(R"({"object":{"name":"X"},"summary":"","notes":[],"mutates":null,
            "state_report":"ERASE ALL","forms":[{"line":"X","readable":true,"why_not":null,"parts":[{"word":"X"}],"arguments":[]}]})");
        const auto x = read_panel_command(doc, "");
        require(x.ok() && x.state_report.empty() && x.warning.find("ERASE ALL") != std::string::npos, "foreign report refused: " + x.error);
        require(x.changes.find("does not say") != std::string::npos, x.changes);
        require(!read_panel_command(ordered_json::parse(R"({"object":{}})"), "").ok(), "a broken description is an error");

        // NULL, blank and nothing-to-say are three different things.
        const auto nulls = read_panel_report(R"({"entry_count":{"all":2,"new":2},"entries":[{"name":null,"raw":null},{"name":"A","raw":""}]})");
        require(nulls.rows[0][0].empty() && nulls.rows[0][1] == ".NULL." && nulls.rows[1][1].empty(), "null cells");
        require(!read_panel_report("no JSON here").error.empty(), "text is not a report");

        session.shutdown();
        std::fprintf(stdout, "PASS command panel: %zu TUPTALK forms; two lines added only to the contract came out as forms\n", before);
        if (keep) std::fprintf(stdout, "panel_root=%s\npanel_verb=%s\n", data.generic_string().c_str(), added.c_str());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "command panel: FAIL: %s\n", e.what());
        std::error_code ec; if (!root.empty()) fs::remove_all(root, ec);
        return 1;
    }
    std::error_code ec; if (!keep) fs::remove_all(root, ec);
    return 0;
}
