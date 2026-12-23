// @dottalk.file v1
// subsystem: tv
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

// ---- TVision uses ----
#define Uses_TScroller
#define Uses_TScrollBar
#define Uses_TEvent
#define Uses_TRect
#define Uses_TDrawBuffer
#define Uses_TKeys

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

namespace foxtalk {

class FoxtalkLogView : public TScroller {
public:
    FoxtalkLogView(const TRect& bounds, TScrollBar* hScroll, TScrollBar* vScroll);

    void setMaxLines(std::size_t n);
    void appendBatch(const std::vector<std::string>& chunks);
    void clearAll();
    // Ends a line left without a newline, so the next chunk starts a new one.
    void endLine() { lineOpen_ = false; }
    // Scrolls by one wheel step, whether or not this view has the focus.
    void wheel(TEvent& ev);

    void draw() override;
    void handleEvent(TEvent& ev) override;
    void changeBounds(const TRect& bounds) override;
    void setState(ushort aState, Boolean enable) override;

private:
    void appendInternal(const std::string& s);
    void finalizeAppend();
    // Shows each scroll bar only while the text is longer or wider than the
    // view. TScroller ties them to focus instead, and focus goes back to the
    // Command window after every command, so they were hidden when needed.
    void updateScrollBars();

private:
    std::deque<std::string> lines_;
    std::size_t maxLines_{100000};
    int maxWidth_{0};
    bool lineOpen_{false};
};

} // namespace foxtalk