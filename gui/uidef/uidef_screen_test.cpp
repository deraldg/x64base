// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that a screen drawn from its table is the window its generated C++ makes
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_screen_test.cpp -- one document, drawn twice over the same
// fake data: by the C++ uidef_wx.py generated from it (UIDEF_GENERATED), and
// from its table (UIDEF_DOCUMENT). Then compared: every control with its place,
// size, words, font and style, every sizer, and every question asked of the
// data while each tab is visited. Needs a display; exits 77 (skipped) without one.
#include <wx/wx.h>
#undef wxIMPLEMENT_APP
#define wxIMPLEMENT_APP(name)
#include UIDEF_GENERATED

#include <wx/statusbr.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "uidef_document.hpp"
#include "uidef_record.hpp"
#include "uidef_screen.hpp"

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

std::vector<std::string> g_asked, g_related;   // what the window asked of its data; how its tables are related
std::set<int> g_open;                         // slots with a cursor
int g_early = 0;                              // descriptions asked for before that

// A list's two columns, and the fields FoxPro's students form shows.
const char* const kFields[] = {"ID", "NAME", "SID", "LNAME", "FNAME", "DOB", "GENDER", "MAJOR", "ENROLL_D", "GPA", "EMAIL"};

struct FakeCursor : uidef::data::Cursor {
    FakeCursor(std::string name, int slot) : name_(std::move(name)), slot_(slot) {}
    int slot() const override { return slot_; }
    void set_order_physical() override { g_asked.push_back(name_ + " physical"); }
    void set_order_ordered() override { g_asked.push_back(name_ + " ordered"); }
    void set_filter(const std::string& f) override { g_asked.push_back(name_ + " filter " + f); }
    void focus() override {}
    std::vector<dottalk::TupleRow> page(std::size_t max_rows) override {
        g_asked.push_back(name_ + " rows " + std::to_string(max_rows));
        dottalk::TupleRow t;
        for (const char* f : kFields) {
            dottalk::TupleColumn c; c.name = f; c.field = f; c.area_slot = slot_;
            t.columns.push_back(c);
            t.values.push_back("7");
        }
        dottalk::TupleFragment fr; fr.area_slot = slot_; fr.recno = 1;
        t.fragments.push_back(fr);
        return {t};
    }
    std::string status(std::uint64_t record) override { return name_ + " record " + std::to_string(record); }
    bool field_text(const std::string&, std::string& value, char& type) override { value = "7"; type = 'N'; return true; }
    std::string name_;
    int slot_;
};

struct FakeProvider : uidef::data::Provider {
    void attach(const std::vector<uidef::data::Relation>& relations, const std::string& anchor) override {
        g_related.assign(1, "first " + anchor);
        for (const auto& r : relations) g_related.push_back(r.parent + " " + r.child + " " + r.on);
    }
    std::unique_ptr<uidef::data::Cursor> cursor(const std::string& spec, int slot, const std::string& anchor) override {
        g_asked.push_back("cursor " + spec + " " + std::to_string(slot) + " " + anchor);
        g_open.insert(slot);
        return std::make_unique<FakeCursor>(spec, slot);
    }
    std::unique_ptr<uidef::data::Cursor> view(const std::string& name, const std::string& select, const std::string& table, int slot) override {
        g_asked.push_back("view " + name + " " + table + " " + std::to_string(slot) + ": " + select);
        g_open.insert(slot);
        return std::make_unique<FakeCursor>(name, slot);
    }
    void home() override { g_asked.push_back("home"); }
    std::vector<cli::fielddisp::FieldDescription> describe(int slot) override {
        std::vector<cli::fielddisp::FieldDescription> d;
        if (!g_open.count(slot)) { std::cout << "early: slot " << slot << "\n"; ++g_early; return d; }   // as the server's: it knows a slot by its cursor
        for (const char* f : kFields) { d.emplace_back(); d.back().name = f; d.back().type = 'C'; }
        d[1].caption = "Name";
        return d;
    }
    uidef::data::EditField edit_begin(int, std::uint64_t record, const std::string& field) override {
        uidef::data::EditField f;
        f.field_name = field; f.record = record; f.text = "7"; f.editable = field != "ID";
        return f;
    }
    std::string edit_stage(int, const uidef::data::EditField&, const std::string&) override { return {}; }
    std::string edit_finish(int, bool) override { return {}; }
    uidef::data::EditField row_delete_begin(int, std::uint64_t) override { return {}; }
    std::string row_delete(int, const uidef::data::EditField&) override { return {}; }
    uidef::data::NewRow row_add_begin(int) override { return {}; }
    std::string row_add(int, const std::vector<std::pair<std::string, std::string>>&, std::string&) override { return {}; }
    std::uint64_t row_of_key(int, const std::string&) override { return 0; }
    int match_count(const std::string&) override { return 0; }
    std::vector<std::string> tree_lines(int) override { return {}; }
    void detach() override {}
    void close_all() override {}
    void shutdown() override {}
} g_data;

std::string at(const wxRect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.width) + "x" + std::to_string(r.height);
}

void tell(const wxSizer* s, const std::string& in, std::vector<std::string>& out) {
    if (!s) return;
    out.push_back(in + "sizer " + std::string(wxString(s->GetClassInfo()->GetClassName()).utf8_str()));
    for (const auto* i : s->GetChildren()) {
        out.push_back(in + "  item weight " + std::to_string(i->GetProportion()) + " flags " + std::to_string(i->GetFlag()) +
                      " border " + std::to_string(i->GetBorder()));
        tell(i->GetSizer(), in + "  ", out);
    }
}

void tell(wxWindow* w, const std::string& in, std::vector<std::string>& out) {
    std::ostringstream s;
    s << in << wxString(w->GetClassInfo()->GetClassName()).utf8_str() << " \"" << w->GetName().utf8_str() << "\" \"" << w->GetLabel().utf8_str()
      << "\" " << at(w->GetRect()) << " style " << w->GetWindowStyleFlag() << " font " << w->GetFont().GetNativeFontInfoDesc().utf8_str()
      << (w->IsThisEnabled() ? "" : " off");
    if (auto* box = dynamic_cast<wxTextCtrl*>(w)) s << " holds \"" << box->GetValue().utf8_str() << "\"" << (box->IsEditable() ? "" : " locked");
    if (auto* list = dynamic_cast<wxListCtrl*>(w)) {
        for (int c = 0; c < list->GetColumnCount(); ++c) {
            wxListItem head;
            head.SetMask(wxLIST_MASK_TEXT);
            list->GetColumn(c, head);
            s << " |" << head.GetText().utf8_str() << " " << list->GetColumnWidth(c);
        }
        s << " rows " << list->GetItemCount();
    }
    if (auto* bar = dynamic_cast<wxStatusBar*>(w)) s << " says \"" << bar->GetStatusText().utf8_str() << "\"";
    if (auto* book = dynamic_cast<wxBookCtrlBase*>(w))
        for (std::size_t p = 0; p < book->GetPageCount(); ++p) s << " |" << book->GetPageText(p).utf8_str();
    out.push_back(s.str());
    tell(w->GetSizer(), in + "  ", out);
    for (wxWindow* c : w->GetChildren()) tell(c, in + "  ", out);
}

// Every tab once, so every list is read and every master moves its details.
void visit(wxWindow* w) {
    if (auto* book = dynamic_cast<wxBookCtrlBase*>(w)) {
        for (std::size_t p = 0; p < book->GetPageCount(); ++p) {
            book->SetSelection(p);
            wxTheApp->Yield();
            visit(book->GetPage(p));
        }
        return;
    }
    for (wxWindow* c : w->GetChildren()) visit(c);
}

struct Told { std::vector<std::string> window, asked; };
Told look(wxFrame* frame) {
    for (int i = 0; i < 20; ++i) { wxTheApp->Yield(); wxMilliSleep(10); }
    visit(frame);
    for (int i = 0; i < 20; ++i) { wxTheApp->Yield(); wxMilliSleep(10); }
    Told t;
    frame->SetPosition(wxPoint(0, 0));
    tell(frame, "", t.window);
    t.asked = g_asked;
    return t;
}

void same(const std::vector<std::string>& generated, const std::vector<std::string>& table, const std::string& what) {
    std::size_t i = 0;
    while (i < generated.size() && i < table.size() && generated[i] == table[i]) ++i;
    const bool ok = generated == table;
    check(ok && !table.empty(), what + ", " + std::to_string(table.size()) + " line(s)");
    if (!ok) std::printf("  line %zu\n  generated: %s\n  table:     %s\n", i + 1, i < generated.size() ? generated[i].c_str() : "(none)",
                         i < table.size() ? table[i].c_str() : "(none)");
}

class Test final : public App {
public:
    bool OnInit() override {
        uidef_attach_source();
        if (!App::OnInit()) return false;
        const auto lists = [](const std::string& start) {
            return std::count_if(g_asked.begin(), g_asked.end(), [&](const std::string& a) { return a.rfind(start, 0) == 0; }); };
        const auto at_start = lists("cursor ") + lists("view ");
        auto* first = wxDynamicCast(GetTopWindow(), wxFrame);
        const Told generated = look(first);
        const auto in_all = lists("cursor ") + lists("view ");
        check(in_all < 10 || at_start * 5 < in_all, "a window of many lists makes few of them before it opens: " +
              std::to_string(at_start) + " of " + std::to_string(in_all));
        const std::vector<std::string> tables = uidef_source_tables(), related = g_related;
        uidef::grid::clear();
        uidef::record::clear();
        first->Hide();
        g_asked.clear();
        g_open.clear();

        const auto doc = uidef::document::read(UIDEF_DOCUMENT);
        check(doc.error.empty() && doc.problems.empty(), "nothing is wrong with the table " + doc.error + (doc.problems.empty() ? "" : doc.problems.front()));
        if (doc.error.empty()) {
            check(doc.tables == tables, "it opens the same tables, " + std::to_string(tables.size()));
            g_data.attach(doc.relations, doc.anchor());
            same(related, g_related, "the same relations");
            const Told read = look(uidef::screen::open(doc, g_data));
            same(generated.window, read.window, "the same window");
            same(generated.asked, read.asked, "the same questions to the data");
            check(g_early == 0, "no field is described before its table is open");
        }
        std::printf("%s\n", g_fail ? "uidef_screen_test: FAIL" : "uidef_screen_test: PASS");
        std::fflush(nullptr);
        std::_Exit(g_fail ? 1 : 0);   // two windows over one set of lists: nothing here to take apart in order
    }
};

} // namespace

// What the host gives (wx_host.cpp), without an engine, a menu or a text size.
extern "C" void uidef_host_frame(wxFrame*) {}
extern "C" void uidef_host_frame_ready(wxFrame*) {}
extern "C" void uidef_host_dress(wxWindow*) {}
extern "C" void uidef_host_page(wxWindow*, const std::function<void()>& make) { make(); }
namespace uidef::data { Provider& provider() { return g_data; } }

wxIMPLEMENT_APP_NO_MAIN(Test);

int main(int argc, char** argv) {
#ifdef __WXGTK__
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) { std::printf("SKIP no display\n"); return 77; }
#endif
    return wxEntry(argc, argv);
}
