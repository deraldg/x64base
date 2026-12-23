// @dottalk.file v1
// subsystem: tv
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "tv/foxtalk_output_window.hpp"
#include "tv/foxtalk_log_view.hpp"
#include "tv/foxtalk_util.hpp"

// ---- TVision uses ----
#define Uses_TScrollBar

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

namespace foxtalk {

FoxtalkOutputWindow::FoxtalkOutputWindow(const TRect& bounds, const char* title, ushort number)
    : TWindowInit(&FoxtalkWindow::initSwitchFrame)
    , FoxtalkWindow(bounds, title, number, "Output")
{
    flags |= (wfMove | wfGrow | wfZoom);
    growMode = gfGrowAll;

    const int ww = static_cast<int>(bounds.b.x - bounds.a.x);
    const int wh = static_cast<int>(bounds.b.y - bounds.a.y);

    // Termux opens its side panel on a touch near the left screen edge, so the
    // left arrow stands a few cells in, clear of it.
    constexpr int kSliderInset = 5;
    auto* h = new TScrollBar(TRect(S(1 + kSliderInset), S(wh - 2), S(ww - 2), S(wh - 1)));
    auto* v = new TScrollBar(TRect(S(ww - 2), S(1), S(ww - 1), S(wh - 2)));

    insert(h);
    insert(v);

    logView_ = new FoxtalkLogView(
        TRect(S(1), S(1), S(ww - 2), S(wh - 2)),
        h,
        v
    );
    logView_->setMaxLines(100000);
    insert(logView_);
}

FoxtalkLogView* FoxtalkOutputWindow::logView() const
{
    return logView_;
}

void FoxtalkOutputWindow::sizeLimits(TPoint& min, TPoint& max)
{
    TWindow::sizeLimits(min, max);
    min.y = 3;
}

void FoxtalkOutputWindow::close()
{
    // TWindow::close() would destroy the window and leave TFoxtalkApp's pointer
    // to it dangling; the next refresh or F-key then crashed (found on Termux).
    hide();
}

} // namespace foxtalk