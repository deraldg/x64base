// @dottalk.file v1
// subsystem: tv
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ---- TVision uses ----
#define Uses_TRect
#define Uses_TEvent
#define Uses_TKeys
#define Uses_TGroup
#define Uses_TMenu
#define Uses_TMenuItem
#define Uses_TMenuBar

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

#include "tv/foxtalk_menu_bar.hpp"

#include <algorithm>

namespace foxtalk {

namespace {

const char* const kMore = "~M~ore";

bool isSeparator(const TMenuItem* item)
{
    return item->name == nullptr;
}

bool hasSubMenu(const TMenuItem* item)
{
    return item->name != nullptr && item->command == 0;
}

// Cells an entry takes on the bar: its name and a blank on each side.
int barWidth(const char* name)
{
    return cstrlen(name) + 2;
}

// The width TMenuBox gives a box, with or without its command names.
int boxWidth(const TMenu* box, bool commandNames)
{
    int width = 10;
    for (const TMenuItem* p = box->items; p; p = p->next) {
        if (isSeparator(p))
            continue;
        int w = cstrlen(p->name) + 6;
        if (hasSubMenu(p))
            w += 3;
        else if (commandNames && p->param)
            w += cstrlen(p->param) + 2;
        width = std::max(width, w);
    }
    return width;
}

} // namespace

FoxtalkMenuBar::FoxtalkMenuBar(const TRect& bounds, TMenu* root)
    : TMenuBar(bounds, root)
{
}

FoxtalkMenuBar::~FoxtalkMenuBar()
{
    unfit();  // the items own their command names again before they are deleted
}

void FoxtalkMenuBar::draw()
{
    fit();
    TMenuBar::draw();
}

void FoxtalkMenuBar::handleEvent(TEvent& event)
{
    if (open_) {
        TMenuBar::handleEvent(event);
        return;
    }

    // Alt and a letter finds only the menus on the bar itself, so put them all
    // back for as long as a menu that sits under More is open.
    if (isHiddenMenuKey(event))
        unfit();
    else
        fit();

    // The base class runs an open menu before it returns. Its items must stay
    // as they are until then, also when the screen changes size.
    open_ = true;
    TMenuBar::handleEvent(event);
    open_ = false;

    const TPoint before = fittedTo_;
    fit();  // does something after a change of size, or after unfit() above
    if (!(before == fittedTo_))
        drawView();
}

bool FoxtalkMenuBar::isHiddenMenuKey(const TEvent& event)
{
    if (event.what != evKeyDown || split_.empty() || split_.front().first != menu)
        return false;

    const char letter = getAltChar(event.keyDown.keyCode);
    if (letter == 0 || findItem(letter))
        return false;

    const TMenuItem* more = split_.front().second->next;
    for (const TMenuItem* p = more->subMenu->items; p; p = p->next)
        if (hasSubMenu(p) && p->keyCode == event.keyDown)
            return true;
    return false;
}

void FoxtalkMenuBar::fit()
{
    if (open_ || !menu || !owner || fittedTo_ == owner->size)
        return;

    unfit();
    fitBar();

    // A box opens below the bar and may cover everything under it.
    for (TMenuItem* p = menu->items; p; p = p->next)
        if (hasSubMenu(p))
            fitBox(p->subMenu, owner->size.x, owner->size.y - size.y);
    fittedTo_ = owner->size;
}

void FoxtalkMenuBar::unfit()
{
    for (const auto& [item, name] : hiddenNames_)
        item->param = name;
    hiddenNames_.clear();

    // Last split first: a later one may be inside what an earlier one moved.
    for (auto it = split_.rbegin(); it != split_.rend(); ++it) {
        TMenuItem* more = it->second->next;
        it->second->next = more->subMenu->items;
        more->subMenu->items = nullptr;
        it->first->deflt = it->first->items;
        delete more;
    }
    split_.clear();
    fittedTo_ = TPoint{};
}

void FoxtalkMenuBar::fitBar()
{
    // As TMenuBar draws it: from column 1, the last blank may be cut off.
    const int room = size.x;
    int all = 1;
    for (const TMenuItem* p = menu->items; p; p = p->next)
        all += barWidth(p->name);
    if (all - 1 <= room)
        return;

    TMenuItem* last = menu->items;
    int x = 1 + barWidth(last->name);
    while (last->next && x + barWidth(last->next->name) + barWidth(kMore) - 1 <= room) {
        last = last->next;
        x += barWidth(last->name);
    }
    moveToMore(menu, last);
}

void FoxtalkMenuBar::fitBox(TMenu* box, int columns, int rows)
{
    if (boxWidth(box, true) > columns)
        hideCommandNames(box);

    int count = 0;
    for (const TMenuItem* p = box->items; p; p = p->next)
        ++count;

    const int most = std::max(3, rows - 2);  // less the frame
    if (count > most) {
        // Keep one row for More, and do not start the rest with a separator.
        TMenuItem* last = box->items;
        TMenuItem* previous = last;
        for (int kept = 1; kept < most - 1; ++kept) {
            previous = last;
            last = last->next;
        }
        if (isSeparator(last->next))
            last = previous;
        moveToMore(box, last);
    }

    for (TMenuItem* p = box->items; p; p = p->next)
        if (hasSubMenu(p))
            fitBox(p->subMenu, columns, rows);
}

void FoxtalkMenuBar::moveToMore(TMenu* from, TMenuItem* lastKept)
{
    TMenu* rest = new TMenu();
    rest->items = lastKept->next;
    rest->deflt = rest->items;
    lastKept->next = new TMenuItem(kMore, kbNoKey, rest);
    from->deflt = from->items;
    split_.emplace_back(from, lastKept);
}

void FoxtalkMenuBar::hideCommandNames(TMenu* box)
{
    for (TMenuItem* p = box->items; p; p = p->next)
        if (!isSeparator(p) && !hasSubMenu(p) && p->param) {
            hiddenNames_.emplace_back(p, p->param);
            p->param = nullptr;
        }
}

} // namespace foxtalk
