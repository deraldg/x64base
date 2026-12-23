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
#include <vector>

// ---- TVision uses ----
#define Uses_TWindow
#define Uses_TRect

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

#include "tv/foxtalk_window.hpp"

namespace foxtalk {

class TCmdInput;
class TMsgLine;

class FoxtalkCommandWindow : public FoxtalkWindow {
public:
    // The app keeps a pointer to this window for its whole life, so the close
    // box hides it (F2/F3/F4 or Ctrl-Q show it again) instead of destroying it.
    void close() override;
    // TWindow's minimum is 6 rows, which made the 4-row default Command window
    // grow past the bottom of the screen, out of reach of its resize corner.
    void sizeLimits(TPoint& min, TPoint& max) override;
    // The title carries the version and build, in the longest form that fits
    // maxSize. This window holds the title because nothing covers it at start
    // (the Workspace window sits on the Output window's title) and it stays on
    // screen at phone width, where the ends of the menu and status bars are cut.
    const char* getTitle(short maxSize) override;
    FoxtalkCommandWindow(const TRect& bounds, const char* title, ushort number = 0);

    TCmdInput* input() const;
    TMsgLine* messageLine() const;

    std::string getInputText() const;
    void setInputText(const std::string& s);
    void focusInput();
    void setMessage(const std::string& s);
    void clearMessage();

private:
    TCmdInput* input_{nullptr};
    TMsgLine* msgLine_{nullptr};
    // Longest first. Built once: the build cannot change while it runs.
    std::vector<std::string> titles_;
};

} // namespace foxtalk