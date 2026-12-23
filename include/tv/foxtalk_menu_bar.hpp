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
#define Uses_TRect
#define Uses_TEvent
#define Uses_TMenu
#define Uses_TMenuItem
#define Uses_TMenuBar

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

#include <utility>
#include <vector>

namespace foxtalk {

// Menu bar that keeps every menu and item in reach on a small screen.
//
// Turbo Vision drops the menus that do not fit on the bar, and lets a box that
// is too wide or too tall run off the left or the top. Here, whatever does not
// fit moves into a last entry, "More", and a box that is too wide leaves out
// its right-hand column of command names. On a large enough screen nothing
// changes.
class FoxtalkMenuBar : public TMenuBar {
public:
    FoxtalkMenuBar(const TRect& bounds, TMenu* root);
    ~FoxtalkMenuBar();

    void draw() override;
    void handleEvent(TEvent& event) override;

private:
    void fit();
    void unfit();
    void fitBar();
    void fitBox(TMenu* box, int columns, int rows);
    void moveToMore(TMenu* from, TMenuItem* lastKept);
    void hideCommandNames(TMenu* box);
    bool isHiddenMenuKey(const TEvent& event);

    std::vector<std::pair<TMenu*, TMenuItem*>> split_;  // menu, its last kept item
    std::vector<std::pair<TMenuItem*, const char*>> hiddenNames_;
    TPoint fittedTo_{};
    bool open_{false};
};

} // namespace foxtalk
