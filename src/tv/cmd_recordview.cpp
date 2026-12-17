// @dottalk.file v1
// subsystem: tv
// layer: command
// owns: RECORDVIEW / TUI browse grid with stored display hints and DESCRIBE FIT widths
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_recordview.cpp
// RECORDVIEW (readonly) ? RECORD (edit/modify) ? BROWSETV (TV grid)
// Now with visible selection highlight for the active field/row.

// @dottalk.usage v1
// owner: UI|RECORDVIEW
// command: RECORDVIEW
// category: turbo-vision-ui
// status: supported-conditional
// noargs: current-record-view
// effect: report-or-interactive
// mutates: cursor
// usage-access: HELP RECORDVIEW
// summary:
//   Display the current or selected record vertically, using a TV window when available.
// usage:
//   RECORDVIEW [<recno>]
// notes:
//   The command may move to the requested record but does not edit table data.
// related:
//   RECORD, BROWSETV
//
// @dottalk.usage v1
// owner: UI|RECORD
// command: RECORD
// category: turbo-vision-ui
// status: supported-conditional
// noargs: interactive-edit
// effect: mixed
// mutates: table-data-when-arguments-supplied
// usage-access: HELP RECORD
// summary:
//   Open the current-record editor or delegate supplied field updates to REPLACE.
// usage:
//   RECORD
//   RECORD <field> WITH <value>
// notes:
//   Arguments delegate to REPLACE and may mutate table data; no arguments require the UI editor.
// related:
//   RECORDVIEW, REPLACE
//
// @dottalk.usage v1
// owner: UI|BROWSETV
// command: BROWSETV
// category: turbo-vision-developer-ui
// status: developer
// noargs: interactive-launch
// effect: interactive
// mutates: cursor
// usage-access: HELP BROWSETV
// summary:
//   Open the Turbo Vision grid browser for the current table.
// usage:
//   BROWSETV [ALL]
// notes:
//   In ArcticTalk this opens a read-only child grid on the active desktop.
//   Navigation moves the active work-area record cursor; ALL includes deleted records.
// related:
//   RECORDVIEW, BROWSE
//

#include "xbase.hpp"
#include "textio.hpp"
#include "cli/field_display.hpp"
#include "cli/field_fit.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/record_view.hpp"

#include <iostream>
#include <sstream>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdint> // for int32_t

using namespace xbase;

static inline short S(int v){ return static_cast<short>(v); }
static std::string trim(std::string s){
    auto sp=[](unsigned char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
    while(!s.empty()&&sp((unsigned char)s.front())) s.erase(s.begin());
    while(!s.empty()&&sp((unsigned char)s.back()))  s.pop_back();
    return s;
}

// Forward to existing REPLACE engine (edit path).
extern void cmd_REPLACE(xbase::DbArea&, std::istringstream&);

#if defined(DOTTALK_WITH_TV) || defined(DOTTALK_TV_AVAILABLE)
  #define Uses_TProgram
  #define Uses_TRect
  #define Uses_TScrollBar
  #define Uses_TScroller
  #define Uses_TDrawBuffer
  #define Uses_TWindow
  #define Uses_TEvent
  #define Uses_TKeys
  #define Uses_TScreen
  #define Uses_TDeskTop
  #define Uses_TDialog
  #define Uses_TInputLine
  #define Uses_TButton
  #define Uses_TStaticText
  #include <tvision/tv.h>
#endif

// ---------- shared helpers ----------
//
// Stored display hints (AIF-201 phase U6). The windows below read the same
// self-description DESCRIBE prints: describe_fields (derived) with the table's
// database display catalog laid over it (stored properties and domains, U3
// reader). What they use, and only when the database states it:
//   caption  -> column header (browse) and field label (record windows)
//   format   -> the cell text, through RecordView::formatted (TRANSFORM picture)
//   hidden   -> the browse grid leaves the column out; the record windows keep
//               every field, because the edit window addresses fields by place
// A table with no stored hints looks exactly as before. The edit window shows
// captions but RAW values: it edits the stored value, not a picture of it.
// The CLI fallback (cli_record_dump) stays raw, like LIST and DISPLAY.
using cli::fielddisp::FieldDescription;

static std::vector<FieldDescription> displayDescs(const DbArea& a){
    auto ds = cli::fielddisp::describe_fields(a);
    try {
        std::string source;
        (void)dottalk::display::overlay_all(a, ds, source);
    } catch (const std::exception&) {
        // An unreadable catalog leaves the derived description: the table
        // still browses, under its field names.
    }
    return ds;
}

static bool hasStoredCaption(const FieldDescription& d){
    return d.caption_prov != "default:name" && !d.caption.empty();
}

static std::string displayLabel(const FieldDescription& d){
    return hasStoredCaption(d) ? d.caption : d.name;
}

// The value as a user interface shows it: formatted when the database gives
// the field a format, the raw stored text otherwise (unchanged from before).
static std::string displayValue(DbArea& a, const FieldDescription& d){
    if (d.format.empty()) return a.get(d.ordinal);
    try { return RecordView(a).formatted(d.ordinal - 1, d); }
    catch (const std::exception&) { return a.get(d.ordinal); }
}

struct ColSpec { std::string name; int width; FieldDescription desc; };

// Column widths come from DESCRIBE FIT (AIF-201 D3b, cli/field_fit.hpp): the
// same rule DESCRIBE ... FIT reports, max(display width, header), hidden
// fields left out. Before D3b this grid sized a column from the STORED length,
// so a DateTime (8 bytes, 14 shown) or an Integer (4 bytes, 11 shown) was cut,
// the shape AIF-197 fixed in LIST. The look is otherwise unchanged: same
// characters, one blank between columns. The grid asks for the widest screen
// FIT accepts, because GridView's horizontal scrollbar reaches wide records
// instead of cutting or paging them.
static std::vector<ColSpec> columnsFrom(const DbArea& a){
    const auto ds = displayDescs(a);
    const auto fitted = cli::fielddisp::fit(ds, cli::fielddisp::kFitMaxCols, cli::fielddisp::kFitMinRows);
    std::vector<ColSpec> cols;
    std::size_t next = 0;
    for (const auto& d : ds){
        if (d.hidden) continue;
        const int w = (next < fitted.columns.size()) ? std::max(1, fitted.columns[next].width) : 1;
        ++next;
        cols.push_back({displayLabel(d), w, d});
    }
    return cols;
}

static std::string rowAsString(DbArea& a, const std::vector<ColSpec>& cols, int recw, bool del){
    std::string s; s.push_back(del?'*':' '); s.push_back(' ');
    std::string r = std::to_string(a.recno());
    if ((int)r.size() < recw) s.append((size_t)(recw-(int)r.size()), ' ');
    s += r; s.push_back(' ');
    for (const auto& c : cols){
        std::string v = displayValue(a, c.desc);
        if (!c.desc.format.empty() && c.desc.align == "right" && (int)v.size() < c.width)
            v.insert(v.begin(), (size_t)(c.width-(int)v.size()), ' ');
        if ((int)v.size() > c.width) v.resize((size_t)c.width);
        if ((int)v.size() < c.width) v.append((size_t)(c.width-(int)v.size()), ' ');
        s += v; s.push_back(' ');
    }
    return s;
}

// `ds` is the window's cached description (displayDescs); `formatValues`
// is false for the edit window, which shows the stored value it edits.
static std::vector<std::string> recordLines(DbArea& a, const std::vector<FieldDescription>& ds,
                                            bool formatValues){
    std::vector<std::string> lines;
    lines.push_back(std::string("Record ") + std::to_string(a.recno()));
    int nameW=0; for (auto& d:ds) nameW=std::max(nameW,(int)displayLabel(d).size());
    auto pad=[&](const std::string& s,int w){ return s + std::string((size_t)std::max(0,w-(int)s.size()),' '); };
    for (const auto& d : ds){
        std::string v = formatValues ? displayValue(a, d) : a.get(d.ordinal);
        const size_t Limit=120;
        if (v.size()>Limit){ v.resize(Limit); v+=" ?"; }
        lines.push_back(" " + pad(displayLabel(d), nameW) + " : " + v);
    }
    if (lines.size()==1) lines.push_back("(no fields)");
    return lines;
}

static std::vector<std::string> recordLinesHighlighted(DbArea& a, const std::vector<FieldDescription>& ds,
                                                       int hiIdx){
    auto lines = recordLines(a, ds, false);
    if (hiIdx >= 0 && hiIdx+1 < (int)lines.size())
        lines[(size_t)hiIdx+1][0] = '>'; // leading marker for clarity
    return lines;
}

#if defined(DOTTALK_WITH_TV) || defined(DOTTALK_TV_AVAILABLE)
// ---------- TV widgets ----------
class LinesView : public TScroller {
public:
    LinesView(const TRect& r,TScrollBar* h,TScrollBar* v):TScroller(r,h,v){
        options |= ofFramed;
        options &= ~(ofSelectable|ofFirstClick|ofPreProcess|ofPostProcess); // window handles keys
        growMode = gfGrowHiX|gfGrowHiY;
    }
    void set(std::vector<std::string> lines){
        lines_=std::move(lines);
        short w=1; for(auto&s:lines_) w=std::max<short>(w,(short)s.size());
        setLimit(std::max<short>(S(1),w), std::max<short>(S(1),(short)lines_.size()));
        drawView();
    }
    void setHighlight(int row){ hi_ = std::max(-1,row); drawView(); }
    void ensureVisible(int row){
        if(row<0) return;
        const int top = delta.y;
        const int bot = delta.y + size.y - 1;
        if(row < top)       scrollTo(delta.x, S(row));
        else if(row > bot)  scrollTo(delta.x, S(row - (int)size.y + 1));
    }
    void draw() override{
        TDrawBuffer b;
        for(short row=0; row<size.y; ++row){
            const int idx=delta.y+row;
            std::string text=(idx>=0&&idx<(int)lines_.size())?lines_[(size_t)idx]:std::string();
            const int sx=(int)size.x;
            int tlen=(int)text.size();
            if(tlen<sx) text.append((size_t)(sx-tlen),' '); else if(tlen>sx) text.resize((size_t)sx);
            const ushort color = getColor(idx==hi_ ? 0x0303 : 0x0301); // 0x0303 = selection
            b.moveStr(S(0), text.c_str(), color); // cast to short to avoid C4244
            writeLine(S(0),row,size.x,S(1),b);
        }
    }
private:
    std::vector<std::string> lines_;
    int hi_{-1}; // absolute row index within lines_
};

class GridView : public TScroller {
public:
    GridView(const TRect& r,TScrollBar* h,TScrollBar* v):TScroller(r,h,v){
        options |= ofFramed;
        options &= ~(ofSelectable|ofFirstClick|ofPreProcess|ofPostProcess);
        growMode = gfGrowHiX|gfGrowHiY;
    }
    void set(std::vector<std::string> lines){
        lines_=std::move(lines);
        short w=1; for(auto&s:lines_) w=std::max<short>(w,(short)s.size());
        setLimit(std::max<short>(S(1),w), std::max<short>(S(1),(short)lines_.size())); drawView();
    }
    void setHighlight(int row){ hi_=std::max(-1,row); drawView(); }
    void scrollHorizontal(int amount){
        scrollTo(S(std::max(0, (int)delta.x+amount)), delta.y);
    }
    void ensureVisible(int row){
        if(row<0) return;
        const int top = delta.y;
        const int bot = delta.y + size.y - 1;
        if(row < top)       scrollTo(delta.x, S(row));
        else if(row > bot)  scrollTo(delta.x, S(row - (int)size.y + 1));
    }
    void draw() override{
        TDrawBuffer b;
        for(short row=0; row<size.y; ++row){
            const int idx=delta.y+row;
            std::string text=(idx>=0&&idx<(int)lines_.size())?lines_[(size_t)idx]:std::string();
            const int sx=(int)size.x;
            int tlen=(int)text.size();
            if(tlen<sx) text.append((size_t)(sx-tlen),' '); else if(tlen>sx) text.resize((size_t)sx);
            const ushort color = getColor(idx==hi_ ? 0x0303 : 0x0301);
            b.moveStr(S(0), text.c_str(), color); // cast to short to avoid C4244
            writeLine(S(0),row,size.x,S(1),b);
        }
    }
private:
    std::vector<std::string> lines_;
    int hi_{-1};
};

static int clampInt(int v, int lo, int hi){
    if(hi < lo) return lo;
    return std::max(lo, std::min(v, hi));
}

static int tvDeskW(){
    return TProgram::deskTop ? (int)TProgram::deskTop->size.x : TScreen::screenWidth;
}

static int tvDeskH(){
    return TProgram::deskTop ? (int)TProgram::deskTop->size.y : TScreen::screenHeight;
}

static int maxLineWidth(const std::vector<std::string>& lines){
    int w = 1;
    for(const auto& line : lines) w = std::max(w, (int)line.size());
    return w;
}

static TRect centeredRecordRect(DbArea* a, const std::string& footerText, int minW, int minH){
    const int sw = std::max(20, tvDeskW());
    const int sh = std::max(10, tvDeskH());

    int contentW = (int)footerText.size();
    int lineCount = 4;
    if(a){
        a->readCurrent();
        auto lines = recordLines(*a, displayDescs(*a), true);
        contentW = std::max(contentW, maxLineWidth(lines));
        lineCount = std::max(1, (int)lines.size());
    }

    // Window geometry includes frame, a one-line footer, and a horizontal scrollbar.
    // Content view height is (h - 4), so lineCount + 4 fits records without waste.
    const int maxW = std::max(minW, sw - 2);
    const int maxH = std::max(minH, sh - 2);
    const int w = clampInt(contentW + 4, minW, maxW);
    const int h = clampInt(lineCount + 4, minH, maxH);
    const int L = std::max(0, (sw - w) / 2);
    const int T = std::max(0, (sh - h) / 2);
    return TRect(S(L), S(T), S(L + w), S(T + h));
}

static void insertScrollBarsAndFooter(TWindow* win, int w, int h,
                                      TScrollBar*& hsb, TScrollBar*& vsb,
                                      const char* footerText){
    const TRect hRect(S(1), S(h-2), S(w-2), S(h-1));
    const TRect vRect(S(w-2), S(1), S(w-1), S(h-2));
    hsb = new TScrollBar(hRect);
    vsb = new TScrollBar(vRect);

    // Keep chrome attached to the current window edges after manual resize.
    hsb->growMode = gfGrowHiX | gfGrowLoY | gfGrowHiY;
    vsb->growMode = gfGrowLoX | gfGrowHiX | gfGrowHiY;

    win->insert(hsb);
    win->insert(vsb);

    auto* footer = new TStaticText(TRect(S(1), S(h-3), S(w-2), S(h-2)), footerText);
    footer->growMode = gfGrowHiX | gfGrowLoY | gfGrowHiY;
    win->insert(footer);
}

class RecordViewWindow : public TWindow {
public:
    RecordViewWindow(DbArea* a,long rec)
    : TWindow(TRect(0,0,S(60),S(12)),"Record (read-only)",0), TWindowInit(&TWindow::initFrame), a_(a)
    {
        flags|=wfGrow|wfZoom; growMode=gfGrowAll;
        if(a_) descs_ = displayDescs(*a_);   // read once: the catalog is on disk
        if(a_&&rec>=1&&rec<=a_->recCount()) a_->gotoRec((int32_t)rec);

        const char* footerText = "~?/?~ rec   ~PgUp/PgDn/Home/End~   ~Esc~ close";
        TRect rc = centeredRecordRect(a_, footerText, 44, 8);
        locate(rc);
        const int w = (int)(rc.b.x - rc.a.x);
        const int h = (int)(rc.b.y - rc.a.y);

        TScrollBar* hsb=nullptr; TScrollBar* vsb=nullptr;
        insertScrollBarsAndFooter(this, w, h, hsb, vsb, footerText);

        const TRect vr(S(1),S(1),S(w-2),S(h-3)); view_=new LinesView(vr,hsb,vsb); insert(view_);
        reload();
    }

    void reload(){ if(!a_) return; a_->readCurrent(); view_->set(recordLines(*a_, descs_, true)); }

    void handleEvent(TEvent& ev) override{
        TWindow::handleEvent(ev);
        if(ev.what==evKeyDown && a_){
            const int32_t total=a_->recCount(); bool moved=false;
            switch(ev.keyDown.keyCode){
                case kbPgUp: case kbUp:   moved=a_->gotoRec(std::max<int32_t>(1,a_->recno()-1)); break;
                case kbPgDn: case kbDown: moved=a_->gotoRec(std::min<int32_t>(total,a_->recno()+1)); break;
                case kbHome: moved=a_->top(); break;
                case kbEnd:  moved=a_->bottom(); break;
                case kbEsc:  close(); clearEvent(ev); return;
                default: break;
            }
            if(moved){ reload(); clearEvent(ev); }
        }
    }
private: DbArea* a_{nullptr}; LinesView* view_{nullptr}; std::vector<FieldDescription> descs_;
};

class RecordEditWindow : public TWindow {
public:
    explicit RecordEditWindow(DbArea* a)
    : TWindow(TRect(0,0,S(60),S(12)),"Record (edit)",0), TWindowInit(&TWindow::initFrame), a_(a)
    {
        flags|=wfGrow|wfZoom; growMode=gfGrowAll;
        if(a_) descs_ = displayDescs(*a_);   // read once: the catalog is on disk

        const char* footerText = "~?/?~ field   ~Enter~ edit   ~PgUp/PgDn/Home/End~ rec   ~Esc~ close";
        TRect rc = centeredRecordRect(a_, footerText, 58, 10);
        locate(rc);
        const int w = (int)(rc.b.x - rc.a.x);
        const int h = (int)(rc.b.y - rc.a.y);

        TScrollBar* hsb=nullptr; TScrollBar* vsb=nullptr;
        insertScrollBarsAndFooter(this, w, h, hsb, vsb, footerText);

        const TRect vr(S(1),S(1),S(w-2),S(h-3)); view_=new LinesView(vr,hsb,vsb); insert(view_);

        sel_ = 0;
        reload();
    }

    void handleEvent(TEvent& ev) override{
        TWindow::handleEvent(ev);
        if(ev.what!=evKeyDown || !a_) return;

        const int32_t total=a_->recCount();
        bool handled=true, moved=false;

        switch(ev.keyDown.keyCode){
            case kbUp:   if(sel_>0) --sel_; else { moved=a_->gotoRec(std::max<int32_t>(1,a_->recno()-1)); sel_ = std::max(0, fieldsCount()-1); } break;
            case kbDown: if(sel_<fieldsCount()-1) ++sel_; else { moved=a_->gotoRec(std::min<int32_t>(total,a_->recno()+1)); sel_=0; } break;

            case kbPgUp: moved=a_->gotoRec(std::max<int32_t>(1, a_->recno()-std::max(1,fieldsCount()))); break;
            case kbPgDn: moved=a_->gotoRec(std::min<int32_t>(total, a_->recno()+std::max(1,fieldsCount()))); break;
            case kbHome: moved=a_->top(); sel_=0; break;
            case kbEnd:  moved=a_->bottom(); sel_=0; break;

            case kbEnter: editCurrentField(); break;

            case kbEsc:  close(); clearEvent(ev); return;

            default: handled=false; break;
        }

        // Update highlight & visibility after any change
        view_->setHighlight(sel_+1);
        view_->ensureVisible(sel_+1);

        if(moved) reload();
        if(handled) clearEvent(ev);
    }

private:
    int fieldsCount() const { return (int)a_->fields().size(); }

    void reload(){
        if(!a_) return;
        a_->readCurrent();
        view_->set(recordLinesHighlighted(*a_, descs_, sel_));
        view_->setHighlight(sel_+1);          // first row is the header
        view_->ensureVisible(sel_+1);
    }

    void editCurrentField(){
        if(!a_ || sel_<0 || sel_>=fieldsCount()) return;
        const auto& f = a_->fields()[(size_t)sel_];

        std::string cur = a_->get(sel_+1);
        auto rtrim=[&](std::string& s){ while(!s.empty() && (unsigned char)s.back()==' ') s.pop_back(); };
        rtrim(cur);

        const int w = 52;
        TDialog* dlg = new TDialog(TRect(0,0,S(w),S(7)), "Edit Field");
        dlg->options |= ofCentered;

        TInputLine* in = new TInputLine(TRect(S(2),S(3),S(w-2),S(4)), 255);
        dlg->insert(in);
        if(!cur.empty()) in->setData((void*)cur.c_str()); // TVision copies data

        dlg->insert(new TButton(TRect(S(w-20),S(4),S(w-10),S(6)), "~O~K", cmOK, bfDefault));
        dlg->insert(new TButton(TRect(S(w-10),S(4),S(w-2), S(6)), "~C~ancel", cmCancel, bfNormal));

        ushort res = TProgram::deskTop->execView(dlg);
        std::string newVal;
        if(res==cmOK){
            const char* raw = in->data;
            newVal = raw ? std::string(raw) : std::string();
        }
        destroy(dlg);
        if(res!=cmOK) return;

        std::ostringstream cmd;
        cmd << " " << f.name << " WITH ";
        bool needsQuote = (f.type=='C' || f.type=='D' || f.type=='M');
        if(needsQuote) cmd << "\"" << newVal << "\"";
        else cmd << newVal;

        std::istringstream iss(cmd.str());
        cmd_REPLACE(*a_, iss);

        reload();
    }

    DbArea* a_{nullptr};
    LinesView* view_{nullptr};
    std::vector<FieldDescription> descs_;
    int sel_{0};
};

class BrowseGridWindow : public TWindow {
public:
    explicit BrowseGridWindow(DbArea* a,bool showAll=false)
    : TWindow(TRect(0,0,S(80),S(20)),"Browse (TV)",0), TWindowInit(&TWindow::initFrame), a_(a), showAll_(showAll)
    {
        flags|=wfGrow|wfZoom; growMode=gfGrowAll;
        const int sw=TScreen::screenWidth, sh=TScreen::screenHeight;
        const int w=std::min(std::max(80,sw-6), sw-2);
        const int h=std::min(std::max(20,sh-6), sh-2);
        const int L=(sw-w)/2, T=(sh-h)/2;
        TRect rc(S(L),S(T),S(L+w),S(T+h)); locate(rc);

        const TRect hRect(S(1),S(h-2),S(w-2),S(h-1)), vRect(S(w-2),S(1),S(w-1),S(h-2));
        auto* hsb=new TScrollBar(hRect); auto* vsb=new TScrollBar(vRect); insert(hsb); insert(vsb);

        const TRect vr(S(1),S(1),S(w-2),S(h-3)); view_=new GridView(vr,hsb,vsb); insert(view_);

        insert(new TStaticText(TRect(S(1),S(h-3),S(w-2),S(h-2)),
            "~Up/Dn/Pg/Home/End~ row  ~Left/Right~ columns  ~Enter~ record  ~A~ ALL  ~R~ refresh  ~Esc~ close"));

        recw_=1; for(int n=std::max(1,a_->recCount()); n>9; n/=10) ++recw_;
        recw_=std::max(5, recw_);
        if(a_->recCount()>0)
            cur_=clampInt(a_->recno(), 1, a_->recCount());
        else
            cur_=0;
        reload();
    }

    void handleEvent(TEvent& ev) override{
        TWindow::handleEvent(ev); if(!a_||ev.what!=evKeyDown) return;
        const int32_t total=a_->recCount();
        const int page=std::max<int>(1, (int)view_->size.y-2);
        bool handled=true;
        bool refresh=false;
        switch(ev.keyDown.keyCode){
            case kbHome: moveToEdge(1); refresh=true; break;
            case kbEnd:  moveToEdge(total); refresh=true; break;
            case kbUp:   moveBy(-1); refresh=true; break;
            case kbDown: moveBy(1); refresh=true; break;
            case kbPgUp: moveBy(-page); refresh=true; break;
            case kbPgDn: moveBy(page); refresh=true; break;
            case kbLeft: view_->scrollHorizontal(-4); break;
            case kbRight:view_->scrollHorizontal(4); break;
            case kbEnter: openRecord(); break;
            default: handled=false; break;
        }
        if(!handled){
            const ushort ch=ev.keyDown.charScan.charCode;
            if(ch=='A'||ch=='a'){ showAll_=!showAll_; handled=true; refresh=true; }
            else if(ch=='R'||ch=='r'){ handled=true; refresh=true; }
            else if(ch==27){ close(); clearEvent(ev); return; }
        }
        if(handled){
            if(refresh)
                reload();
            clearEvent(ev);
        }
    }

private:
    bool visibleRecord(int32_t rn){
        if(!a_ || rn<1 || rn>a_->recCount())
            return false;
        if(!a_->gotoRec(rn) || !a_->readCurrent())
            return false;
        return showAll_ || !a_->isDeleted();
    }

    int32_t findVisible(int32_t start, int step){
        if(!a_ || step==0)
            return 0;
        const int32_t total=a_->recCount();
        for(int32_t rn=start; rn>=1 && rn<=total; ){
            if(visibleRecord(rn))
                return rn;
            if((step>0 && rn==total) || (step<0 && rn==1))
                break;
            rn+=step;
        }
        return 0;
    }

    void moveToEdge(int32_t edge){
        if(!a_ || a_->recCount()<1){
            cur_=0;
            return;
        }
        const int step=edge<=1 ? 1 : -1;
        const int32_t found=findVisible(edge<=1 ? 1 : a_->recCount(), step);
        if(found)
            cur_=found;
    }

    void moveBy(int amount){
        if(!a_ || amount==0 || a_->recCount()<1)
            return;
        const int step=amount<0 ? -1 : 1;
        int count=amount<0 ? -amount : amount;
        int32_t next=cur_;
        while(count-- > 0){
            if((step>0 && next>=a_->recCount()) || (step<0 && next<=1))
                break;
            const int32_t found=findVisible(next+step, step);
            if(!found)
                break;
            next=found;
        }
        cur_=next;
    }

    void openRecord(){
        if(cur_<1||cur_>a_->recCount())
            return;
        a_->gotoRec(cur_);
        a_->readCurrent();
        auto* w=new RecordViewWindow(a_,cur_);
        TProgram::deskTop->insert(w);
        w->select();
    }

    void reload(){
        std::vector<std::string> lines;
        if(!colsReady_){ cols_=columnsFrom(*a_); colsReady_=true; }
        const auto& cols=cols_;
        std::string hdr = "D ";
        std::string recTitle = "RECNO";
        if((int)recTitle.size()<recw_)
            recTitle.insert(recTitle.begin(), (size_t)(recw_-(int)recTitle.size()), ' ');
        hdr += recTitle;
        hdr.push_back(' ');
        for(auto& c:cols){
            std::string n=c.name;
            if((int)n.size()>c.width) n.resize((size_t)c.width);
            if((int)n.size()<c.width) n.append((size_t)(c.width-(int)n.size()), ' ');
            hdr+=n; hdr.push_back(' ');
        }
        if(showAll_)
            hdr += "[ALL]";
        lines.push_back(hdr);

        const int32_t total=a_->recCount();
        if(total<1){
            cur_=0;
            lines.push_back("(no rows)");
            view_->set(std::move(lines));
            view_->setHighlight(-1);
            return;
        }

        cur_=clampInt(cur_, 1, total);
        if(!visibleRecord(cur_)){
            const int32_t next=cur_<total ? findVisible(cur_+1, 1) : 0;
            const int32_t prev=cur_>1 ? findVisible(cur_-1, -1) : 0;
            cur_=next ? next : prev;
        }
        if(!cur_){
            lines.push_back("(no visible rows; press A to show deleted records)");
            view_->set(std::move(lines));
            view_->setHighlight(-1);
            return;
        }

        const int rows=std::max<int>(1, (int)view_->size.y-1);
        int32_t first=cur_;
        for(int i=0; i<rows/2; ++i){
            const int32_t prev=first>1 ? findVisible(first-1, -1) : 0;
            if(!prev)
                break;
            first=prev;
        }

        std::vector<int32_t> visibleRows;
        int32_t rn=first;
        while(rn && (int)visibleRows.size()<rows){
            visibleRows.push_back(rn);
            rn=rn<total ? findVisible(rn+1, 1) : 0;
        }
        while((int)visibleRows.size()<rows && !visibleRows.empty()){
            const int32_t prev=visibleRows.front()>1 ? findVisible(visibleRows.front()-1, -1) : 0;
            if(!prev)
                break;
            visibleRows.insert(visibleRows.begin(), prev);
        }

        int highlight=-1;
        for(const int32_t visibleRn : visibleRows){
            rn=visibleRn;
            visibleRecord(rn);
            lines.push_back(rowAsString(*a_, cols, recw_, a_->isDeleted()));
            if(rn==cur_)
                highlight=(int)lines.size()-1;
        }

        // Keep the shared work-area cursor aligned with the highlighted row;
        // scanning the surrounding viewport above temporarily moves it.
        a_->gotoRec(cur_);
        a_->readCurrent();

        view_->set(std::move(lines));
        view_->setHighlight(highlight);
        view_->ensureVisible(highlight);
    }

    DbArea* a_{nullptr};
    GridView* view_{nullptr};
    std::vector<ColSpec> cols_;   // read once: the catalog is on disk
    bool colsReady_{false};
    int recw_{3};
    int32_t cur_{1};
    bool showAll_{false};
};
#endif // TV

// ---------- CLI fallbacks ----------
static void cli_record_dump(DbArea& a, long rn){
    if(rn>=1) a.gotoRec((int32_t)rn);
    if(!a.readCurrent()){ std::cout<<"(no record)\n"; return; }
    std::cout<<"Record "<<a.recno()<<"\n";
    for(int i=0;i<(int)a.fields().size();++i){
        std::string v=a.get(i+1); const size_t Limit=120; if(v.size()>Limit){ v.resize(Limit); v+=" ?"; }
        std::cout<<"  "<<a.fields()[(size_t)i].name<<" = "<<v<<"\n";
    }
}
static void cli_browse_hint(){ std::cout<<"(No UI) Use existing CLI BROWSE / BROWSE ALL.\n"; }

// ---------- Commands ----------
void cmd_RECORDVIEW(DbArea& a, std::istringstream& iss){
    if(!a.isOpen()){ std::cout<<"No table open.\n"; return; }
    long rn=0; iss>>rn;
#if defined(DOTTALK_WITH_TV) || defined(DOTTALK_TV_AVAILABLE)
    if(TProgram::application){
        auto* w=new RecordViewWindow(&a, rn>=1?rn:a.recno());
        TProgram::deskTop->insert(w); w->select();
        return;
    }
#endif
    cli_record_dump(a, rn);
}

void cmd_RECORD(DbArea& a, std::istringstream& iss){
    if(!a.isOpen()){ std::cout<<"No table open.\n"; return; }
    std::string peek; std::streampos pos = iss.tellg();
    if(iss >> peek){ iss.clear(); iss.seekg(pos); cmd_REPLACE(a, iss); return; }

#if defined(DOTTALK_WITH_TV) || defined(DOTTALK_TV_AVAILABLE)
    if(TProgram::application){
        auto* w = new RecordEditWindow(&a);
        TProgram::deskTop->insert(w); w->select();
        return;
    }
#endif
    std::cout<<"RECORD (edit): no UI available. Use: RECORD <field> WITH <value>\n";
}

void cmd_BROWSETV(DbArea& a, std::istringstream& iss){
    if(!a.isOpen()){ std::cout<<"No table open.\n"; return; }
    std::string tok; bool all=false; if(iss>>tok) all = textio::ieq(tok,"ALL");
#if defined(DOTTALK_WITH_TV) || defined(DOTTALK_TV_AVAILABLE)
    if(TProgram::application){ auto* w=new BrowseGridWindow(&a, all); TProgram::deskTop->insert(w); w->select(); return; }
#endif
    cli_browse_hint();
}
