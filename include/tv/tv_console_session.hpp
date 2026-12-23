// @dottalk.file v1
// subsystem: tv
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

namespace dottalk::tui {

// Gives the console to a Turbo Vision app for one run and hands it back.
//
// Turbo Vision takes the console when the first application is built and gives
// it back only when the whole program exits. Our screens return to the shell
// instead, so without this the prompt after Alt-X has a console it cannot use:
// on Linux the terminal stays in raw mode (no echo, Enter ignored); on Windows
// Turbo Vision's own screen buffer stays in front of the one the shell prints to.
//
// Declare it BEFORE the application object, so the application is gone (and its
// output capture undone) when the console is handed back. Inside another running
// Turbo Vision app it does nothing: that app still owns the console.
class TvConsoleSession {
public:
    TvConsoleSession();
    ~TvConsoleSession();

    TvConsoleSession(const TvConsoleSession&) = delete;
    TvConsoleSession& operator=(const TvConsoleSession&) = delete;

private:
    bool nested_;
};

} // namespace dottalk::tui
