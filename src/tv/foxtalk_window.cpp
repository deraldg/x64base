// @dottalk.file v1
// subsystem: tv
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ---- TVision uses ----
#define Uses_TFrame
#define Uses_TWindow
#define Uses_TEvent
#define Uses_TDrawBuffer
#define Uses_TRect

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

#include "tv/foxtalk_window.hpp"
#include "tv/foxtalk_ids.hpp"
#include "tv/foxtalk_util.hpp"

#include <algorithm>
#include <cstring>

namespace foxtalk {

namespace {

// Top row, counted from either edge (0 is the corner). TFrame draws the close
// and zoom boxes at 2..4. One cell is left between them and the switch buttons
// so a finger that lands a little off does not close or zoom the window.
constexpr int kBoxFirst = 2;
constexpr int kBoxLast = 4;
constexpr int kSwitchFirst = 6;
constexpr int kSwitchLast = 8;
// Cells the title gives up, both sides together, beyond what TFrame reserves.
constexpr int kTitleGiveUp = 4;

// CP437 arrows, the same glyphs the scroll bars use.
const char* const kBackIcon = "[~\x11~]";
const char* const kFrontIcon = "[~\x10~]";

enum class Hit { None, Box, Back, Front };

Hit hitTest(const TPoint& p, int width, bool switchButtons)
{
    if (p.y != 0)
        return Hit::None;

    const int right = width - 1 - p.x;
    if ((p.x >= kBoxFirst && p.x <= kBoxLast) || (right >= kBoxFirst && right <= kBoxLast))
        return Hit::Box;
    if (switchButtons && p.x >= kSwitchFirst && p.x <= kSwitchLast)
        return Hit::Back;
    if (switchButtons && right >= kSwitchFirst && right <= kSwitchLast)
        return Hit::Front;
    return Hit::None;
}

class SwitchFrame : public TFrame {
public:
    explicit SwitchFrame(const TRect& bounds) : TFrame(bounds) {}

    void draw() override
    {
        TFrame::draw();

        if ((state & sfActive) == 0 || !switchButtons())
            return;

        // The same colors TFrame gives the close and zoom boxes.
        const auto color = getColor((state & sfDragging) ? 0x0505 : 0x0503);
        TDrawBuffer b;
        b.moveCStr(0, kBackIcon, color);
        writeLine(S(kSwitchFirst), 0, 3, 1, b);
        b.moveCStr(0, kFrontIcon, color);
        writeLine(S(size.x - 1 - kSwitchLast), 0, 3, 1, b);
    }

    void handleEvent(TEvent& event) override
    {
        if (event.what == evMouseDown && (state & sfActive) != 0) {
            const Hit hit = hitTest(makeLocal(event.mouse.where), size.x, switchButtons());
            if (hit == Hit::Back || hit == Hit::Front) {
                // Act on release, and only if it is still on the button, as the
                // close box does.
                while (mouseEvent(event, evMouse))
                    ;
                if (hitTest(makeLocal(event.mouse.where), size.x, true) == hit) {
                    event.what = evCommand;
                    event.message.command = hit == Hit::Back ? cmPrevWindow : cmNextWindow;
                    event.message.infoPtr = nullptr;
                    putEvent(event);
                }
                clearEvent(event);
                return;
            }
        }

        auto* w = dynamic_cast<FoxtalkWindow*>(owner);
        FoxtalkWindow::Grip grip{};
        if (!w || event.what != evMouseDown || !gripAt(event, grip)) {
            TFrame::handleEvent(event);
            return;
        }

        const TPoint where = event.mouse.where;
        const TRect before = w->getBounds();
        TFrame::handleEvent(event);  // returns once the button is released
        if (!w->raisedByPress() && w->getBounds() == before)
            w->pickUp(grip, where);
    }

private:
    bool gripAt(const TEvent& event, FoxtalkWindow::Grip& grip)
    {
        if ((state & sfActive) == 0 || (event.mouse.buttons & mbLeftButton) == 0 ||
            (event.mouse.eventFlags & meDoubleClick) != 0)
            return false;

        const TPoint p = makeLocal(event.mouse.where);
        if (p.y == 0) {
            grip = FoxtalkWindow::Grip::Title;
            return hitTest(p, size.x, switchButtons()) == Hit::None;
        }
        if (p.y != size.y - 1)
            return false;
        if (p.x >= size.x - 2)
            grip = FoxtalkWindow::Grip::RightCorner;
        else if (p.x <= 1)
            grip = FoxtalkWindow::Grip::LeftCorner;
        else
            return false;
        return true;
    }

    bool switchButtons() const
    {
        const auto* w = dynamic_cast<const FoxtalkWindow*>(owner);
        return w && w->hasSwitchButtons();
    }
};

} // namespace

FoxtalkWindow::FoxtalkWindow(const TRect& bounds, const char* title, short number,
                             const char* shortTitle)
    : TWindowInit(&FoxtalkWindow::initSwitchFrame)
    , TWindow(bounds, title, number)
    , shortTitle_(shortTitle)
{
}

TFrame* FoxtalkWindow::initSwitchFrame(TRect bounds)
{
    return new SwitchFrame(bounds);
}

bool FoxtalkWindow::fitsBesideButtons(const char* name) const
{
    // Each side: corner to button, the button, one blank before the title.
    const int length = name ? static_cast<int>(std::strlen(name)) : 0;
    return size.x >= length + 2 * (kSwitchLast + 2);
}

bool FoxtalkWindow::hasSwitchButtons() const
{
    return fitsBesideButtons(shortTitle_ ? shortTitle_ : title);
}

const char* FoxtalkWindow::getTitle(short maxSize)
{
    if (shortTitle_ && !fitsBesideButtons(title))
        return shortTitle_;
    return TWindow::getTitle(maxSize);
}

short FoxtalkWindow::titleRoom(short maxSize) const
{
    return hasSwitchButtons() ? S(maxSize - kTitleGiveUp) : maxSize;
}

void FoxtalkWindow::handleEvent(TEvent& event)
{
    if (event.what == evMouseDown)
        raisedByPress_ = (state & sfSelected) == 0;
    if (event.what == evMouseDown && raisedByPress_) {
        // An inactive window does not draw its boxes and buttons, so a press
        // where they would be only selects it. Any other press goes through.
        const Hit hit = hitTest(makeLocal(event.mouse.where), size.x, hasSwitchButtons());
        if (hit == Hit::None)
            options |= ofFirstClick;
        else
            options &= ~ofFirstClick;
    }
    TWindow::handleEvent(event);
}

void FoxtalkWindow::pickUp(Grip grip, TPoint where)
{
    grip_ = grip;
    gripAt_ = where;

    TEvent ev{};
    ev.what = evCommand;
    ev.message.command = cmPickUpWindow;
    ev.message.infoPtr = this;
    putEvent(ev);
}

bool FoxtalkWindow::pickedUpAt(TPoint where) const
{
    return where == gripAt_;
}

void FoxtalkWindow::cancelPickUp()
{
    setState(sfDragging, False);
}

void FoxtalkWindow::dropAt(TPoint where)
{
    setState(sfDragging, False);
    if (!owner)
        return;

    // The menu bar covers the desktop's first row and the status line its last.
    const int right = owner->size.x;
    const int bottom = owner->size.y - 1;
    const int dx = where.x - gripAt_.x;
    const int dy = where.y - gripAt_.y;

    TPoint least, most;
    sizeLimits(least, most);
    TRect r = getBounds();

    if (grip_ == Grip::Title) {
        // The title row stays in reach; the bottom may go under the edge.
        const int x = clampInt(r.a.x + dx, 0, std::max(0, right - size.x));
        const int y = clampInt(r.a.y + dy, 1, std::max(1, bottom - 1));
        r = TRect(x, y, x + size.x, y + size.y);
    } else {
        r.b.y = clampInt(r.b.y + dy, r.a.y + least.y, std::max(r.a.y + least.y, bottom));
        if (grip_ == Grip::RightCorner)
            r.b.x = clampInt(r.b.x + dx, r.a.x + least.x, std::max(r.a.x + least.x, right));
        else
            r.a.x = clampInt(r.a.x + dx, std::min(0, r.b.x - least.x), r.b.x - least.x);
    }
    locate(r);
}

} // namespace foxtalk
