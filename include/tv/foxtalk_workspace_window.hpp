// @dottalk.file v1
// subsystem: tv
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

// ---- TVision uses ----
#define Uses_TWindow
#define Uses_TRect

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

#include "tv/foxtalk_window.hpp"

namespace foxtalk {

class FoxtalkWorkspaceView;
struct WorkspaceSnapshot;

class FoxtalkWorkspaceWindow : public FoxtalkWindow {
public:
    // The app keeps a pointer to this window for its whole life, so the close
    // box hides it (F2/F3/F4 or Ctrl-Q show it again) instead of destroying it.
    void close() override;
    FoxtalkWorkspaceWindow(const TRect& bounds, const char* title, ushort number = 0);

    FoxtalkWorkspaceView* workspaceView() const;
    void setSnapshot(const WorkspaceSnapshot& snapshot);
    void clearSnapshot();

private:
    FoxtalkWorkspaceView* workspaceView_{nullptr};
};

} // namespace foxtalk
