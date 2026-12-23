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
#define Uses_TFrame
#define Uses_TRect
#define Uses_TEvent

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

namespace foxtalk {

// Base of the Output, Command and Workspace windows.
//
// - The upper corners carry two buttons beside the close and zoom boxes: the
//   left one sends this window to the back, the right one brings the rearmost
//   window to the front. Pressing either repeatedly visits every window.
// - A tap does what a drag does, in two steps: tap the title or a bottom corner
//   to pick it up, then tap where it goes. Termux sends a finger or stylus
//   swipe as wheel steps and never as a drag, so a phone has only taps.
// - One press both selects a window and acts on it. Turbo Vision spends the
//   first press on selecting, so dragging an inactive window's title only
//   raised it, and it took a second drag to move it.
class FoxtalkWindow : public TWindow {
public:
    // shortTitle must outlive the window; null means the title is short enough.
    FoxtalkWindow(const TRect& bounds, const char* title, short number,
                  const char* shortTitle = nullptr);

    void handleEvent(TEvent& event) override;

    // The title, or the short title where the full one leaves the switch
    // buttons no room (a phone shows about 37 columns).
    const char* getTitle(short maxSize) override;

    // False when the window is too narrow for the buttons and its short title.
    bool hasSwitchButtons() const;

    static TFrame* initSwitchFrame(TRect bounds);

    enum class Grip { Title, RightCorner, LeftCorner };

    // Called by the frame after a tap on a grip of the already active window.
    // The app is told with cmPickUpWindow and calls dropAt() on the next press.
    void pickUp(Grip grip, TPoint where);
    void dropAt(TPoint where);
    void cancelPickUp();
    bool pickedUpAt(TPoint where) const;

    // True while the current press is the one that made this window active.
    bool raisedByPress() const { return raisedByPress_; }

protected:
    // Title room left by the frame, less what the switch buttons take.
    short titleRoom(short maxSize) const;

private:
    bool fitsBesideButtons(const char* name) const;

    const char* shortTitle_{nullptr};
    bool raisedByPress_{false};
    Grip grip_{Grip::Title};
    TPoint gripAt_{};
};

} // namespace foxtalk
