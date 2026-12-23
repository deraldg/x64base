// @dottalk.file v1
// subsystem: tv
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <string>

// ---- TVision uses ----
#define Uses_TWindow
#define Uses_TRect

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

#include "tv/foxtalk_window.hpp"

namespace foxtalk {

class FoxtalkLogView;

class FoxtalkOutputWindow : public FoxtalkWindow {
public:
    // The app keeps a pointer to this window for its whole life, so the close
    // box hides it (F2/F3/F4 or Ctrl-Q show it again) instead of destroying it.
    void close() override;
    // TWindow's minimum is 6 rows, which made the 4-row default Command window
    // grow past the bottom of the screen, out of reach of its resize corner.
    void sizeLimits(TPoint& min, TPoint& max) override;
    FoxtalkOutputWindow(const TRect& bounds, const char* title, ushort number = 0);

    FoxtalkLogView* logView() const;

private:
    FoxtalkLogView* logView_{nullptr};
};

} // namespace foxtalk