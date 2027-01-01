// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof of what a wrong row in a designed screen's table does: it is named, and the rest is kept
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_document_test.cpp -- uidef::document over rows made here.
// Draws nothing and opens no file.
#include "uidef_document.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

using uidef::rows::Row;

Row object(const std::string& id, const std::string& parent, int ordinal, const std::string& kind,
           const std::string& binding = {}, const std::string& props = {}, const std::string& flow = "column") {
    return {{"reckind", "OBJ"}, {"objid", id}, {"parent", parent}, {"ordinal", std::to_string(ordinal)}, {"kind", kind},
            {"flow", flow}, {"binding", binding}, {"fontref", ""}, {"props", props}, {"origin", ""}, {"source", ""}};
}

std::vector<Row> good() {
    Row doc = object("DOC", "", 0, "");
    doc["reckind"] = "DOC";
    doc["source"] = "Alias = pets\r\nTable = PETS.dbf\r\nAlias = visits\nTable = VISITS.dbf\n"
                    "Relation = pets -> visits ON PET_ID\n"
                    "View = v_All AS SELECT * FROM PETS p JOIN VISITS v ON v.PET_ID = p.PET_ID\n"
                    "View = v_Late AS SELECT * FROM v_All WHERE LATE\n"
                    "View = v_Named AS SELECT a.X FROM v_all a";
    return {doc, object("W", "", 1, "form", "", "Caption = \"Pets\"\nNote"), object("TABS", "W", 1, "pageset"),
            object("P2", "TABS", 2, "page", "", "Caption = \"Visits\""), object("P1", "TABS", 1, "page", "", "Caption = \"Pets\""),
            object("G1", "P1", 1, "grid", "pets.*", "ReadOnly = .F."), object("G2", "P2", 1, "grid", "visits.PET_ID, visits.DAY"),
            object("NAME", "P1", 2, "text", "pets.name")};
}

uidef::document::Document read(const std::vector<Row>& rows) { return uidef::document::from({rows, {}}, "PETS_Screen"); }

// The good document with one row more, or one changed: what is said, and that the rest is still there.
void wrong(const std::string& what, const Row& row, const std::string& says) {
    auto rows = good();
    bool changed = false;
    for (auto& r : rows) if (r.at("objid") == row.at("objid")) { r = row; changed = true; }
    if (!changed) rows.push_back(row);
    const auto d = read(rows);
    std::string all = d.error;
    for (const auto& p : d.problems) all += p + " ";
    std::printf("  %s\n", all.c_str());
    check(d.error.empty() && all.find(says) != std::string::npos && !d.children.at("P1").empty(), what);
}

} // namespace

int main() {
    const auto d = read(good());
    check(d.error.empty() && d.problems.empty() && d.form == "W", "a good document has nothing wrong");
    check(d.tables == std::vector<std::string>{"PETS.dbf", "VISITS.dbf"} && d.slot("visits") == 1 && d.slot("owners") == -1 && d.anchor() == "PETS",
          "its tables, in order");
    check(d.relations.size() == 1 && d.relations[0].parent == "PETS" && d.relations[0].child == "VISITS" && d.relations[0].on == "PET_ID", "its relation");
    check(d.views.at("v_late").select == "SELECT * FROM (SELECT * FROM PETS p JOIN VISITS v ON v.PET_ID = p.PET_ID) AS v_All WHERE LATE" &&
          d.views.at("v_named").select == "SELECT a.X FROM (SELECT * FROM PETS p JOIN VISITS v ON v.PET_ID = p.PET_ID) a",
          "a SELECT that reads another is whole");
    const auto screens = d.screens();
    check(screens.size() == 2 && screens[0].id == "P1" && screens[0].path == "Pets" && screens[1].id == "P2", "its tabs, in ORDINAL order");
    check(d.record_alias == "pets" && d.record_fields.at("NAME") == "NAME", "the box's field");
    check(d.objects.at("W").prop("caption") == "Pets" && d.objects.at("W").props.size() == 1, "a value without its quotes; a line that is no property");

    {
        auto spoken = d;
        std::string heard;
        spoken.say([&](const std::string& s) { heard += s + ";"; return s == "Pets" ? std::string("Tiere") : s; });
        check(spoken.objects.at("W").prop("caption") == "Tiere" && spoken.screens()[0].path == "Tiere" && spoken.objects.at("P1").id == "P1" && heard.find(";;") == std::string::npos,
              "its captions in another language, its ids as they were: " + heard);
    }

    wrong("a kind that cannot be drawn", object("T", "P1", 3, "tree"), "T is left out: a tree cannot be drawn");
    wrong("a kind that is not one", object("T", "P1", 3, "gird"), "a gird cannot be drawn");
    wrong("a parent that is not there", object("T", "P9", 3, "label"), "T is left out: it is not in the window W");
    wrong("a row inside itself", object("T", "T", 3, "panel"), "T is left out: it is not in the window W");
    wrong("a list inside a label", object("T", "NAME", 3, "grid", "pets.*"), "it is inside a text");
    wrong("a page outside a pageset", object("T", "P1", 3, "page"), "a page must be in a pageset");
    wrong("a list of a table SOURCE does not open", object("G2", "P2", 1, "grid", "owners.*"), "SOURCE opens no table owners");
    wrong("a list of two tables", object("G2", "P2", 1, "grid", "pets.NAME, visits.DAY"), "must name one table");
    wrong("a list of nothing", object("G2", "P2", 1, "grid"), "names no table");
    wrong("a list that is edited but not whole", object("G2", "P2", 1, "grid", "visits.DAY", "ReadOnly = .F."), "must show its table whole");
    wrong("a limit that is no number", object("G2", "P2", 1, "grid", "visits.*", "RowLimit = many"), "RowLimit many");
    wrong("a row selector in the middle", object("G2", "P2", 1, "grid", "visits.*", "RowSelector = middle"), "RowSelector middle");
    wrong("a view that is not there", object("G2", "P2", 1, "grid", "visits.*", "View = v_None"), "no View v_None");
    wrong("a layout that cannot be drawn", object("T", "P1", 3, "panel", "", "", "grid"), "FLOW grid");
    wrong("a box of a second table", object("DAY", "P1", 3, "text", "visits.day"), "DAY shows no data");

    wrong("a button that does nothing", object("B", "P1", 3, "button", "", "Caption = Go"), "a button needs an Action");
    wrong("a button with an action nobody has", object("B", "P1", 3, "button", "", "Action = file.burn"), "no action named file.burn");
    {
        auto more = good();
        more.push_back(object("B", "P1", 3, "button", "", "Caption = Deliver\nAction = work.form\nTarget = DELIVER"));
        const auto b = read(more);
        check(b.problems.empty() && b.objects.at("B").prop("target") == "DELIVER", "a button with a menu row's action is drawn");
    }

    auto rows = good();
    rows.push_back(object("G1", "P2", 9, "label"));
    check(read(rows).problems.size() == 1, "two rows with one OBJID");
    rows = good();
    rows[1]["kind"] = "panel";
    check(read(rows).error.find("has no window") != std::string::npos, "no window at all");
    rows = good();
    rows[0]["source"] = "View = v_A AS SELECT * FROM v_B\nView = v_B AS SELECT * FROM v_A";
    check(read(rows).error.find("reads itself") != std::string::npos, "views that read each other");
    check(uidef::document::read("NOPE.dbf").error.find("There is no screen at NOPE.dbf") == 0, "a missing table is said");
    std::printf("%s\n", g_fail ? "uidef_document_test: FAIL" : "uidef_document_test: PASS");
    return g_fail ? 1 : 0;
}
