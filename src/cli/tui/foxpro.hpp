// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: orthogonal Turbo Vision shell
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

// Boundary: presentation only. This TUI does not register commands and does
// not touch engine state itself. Each entered line goes to shell_execute_line
// with a DbArea reference, the same path browsetui_dispatch_line uses.
//
// The class is dottalk::tui::TDotTalkApp so it does not collide with the
// TDotTalkApp already defined in src/tv/cmd_foxpro.cpp.

#pragma once

namespace xbase { class DbArea; }

#if DOTTALK_TV_AVAILABLE

#define Uses_TApplication
#define Uses_TProgram
#define Uses_TEvent
#define Uses_TRect
#define Uses_TKeys
#define Uses_TMenuBar
#define Uses_TSubMenu
#define Uses_TMenuItem
#define Uses_TStatusLine
#define Uses_TStatusItem
#define Uses_TStatusDef
#define Uses_TDeskTop
#define Uses_TDialog
#define Uses_TWindow
#define Uses_TInputLine
#define Uses_TScrollBar
#define Uses_TTerminal
#define Uses_TDrawBuffer
#define Uses_TScreen
#define Uses_MsgBox
#include <tvision/tv.h>

namespace dottalk {
namespace tui {

class TDotTalkApp : public TApplication {
public:
    explicit TDotTalkApp(xbase::DbArea& area);
    ~TDotTalkApp() override;

    void handleEvent(TEvent& event) override;
    TPalette& getPalette() const override;

    static TMenuBar* initMenuBar(TRect r);
    static TStatusLine* initStatusLine(TRect r);

private:
    void openCommandDialog();
    void focusCommand();
    void showHelp();
    void showAbout();
    void rememberConsoleTitle();
    void restoreConsoleTitle();

    xbase::DbArea* area_;
    TDialog* command_;
    bool restoreTitle_;
#ifdef _WIN32
    char savedTitle_[1024];
#endif
};

} // namespace tui
} // namespace dottalk

#endif // DOTTALK_TV_AVAILABLE
