// @dottalk.file v1
// subsystem: tv
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "tv/tv_console_session.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#endif

#define Uses_TProgram
#define Uses_TScreen
#define Uses_TEventQueue
#define Uses_TSystemError
#include <tvision/tv.h>

namespace dottalk::tui {

namespace {
// True once a session handed the console back. The first application takes the
// console by itself; every later one needs the library resumed first.
bool handedBack = false;

// What the shell had before the application started and the library does not put
// back by itself. One copy is enough: a nested session never touches it.
#ifdef _WIN32
bool haveInputMode = false;
DWORD inputMode = 0;   // Ctrl-C handling and quick edit

void saveShellState()
{
    haveInputMode = GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &inputMode) != 0;
}

void restoreShellState()
{
    if (haveInputMode)
        SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), inputMode);
}
#else
// Curses leaves its own handlers behind. Its SIGWINCH handler interrupts the
// shell's pending read, so resizing the terminal at the prompt would read as end
// of input and close the program.
constexpr int kSignals[] = { SIGWINCH, SIGINT, SIGTERM, SIGTSTP };
constexpr int kSignalCount = sizeof kSignals / sizeof kSignals[0];
struct sigaction savedAction[kSignalCount];
bool haveAction[kSignalCount] = {};

void saveShellState()
{
    for (int i = 0; i < kSignalCount; ++i)
        haveAction[i] = sigaction(kSignals[i], nullptr, &savedAction[i]) == 0;
}

void restoreShellState()
{
    for (int i = 0; i < kSignalCount; ++i)
        if (haveAction[i])
            sigaction(kSignals[i], &savedAction[i], nullptr);
}
#endif
} // namespace

TvConsoleSession::TvConsoleSession()
    : nested_(TProgram::application != nullptr)
{
    if (nested_)
        return;

    saveShellState();

    if (handedBack) {
        // Same order as TApplication::resume(), but before the application is
        // built, so it is laid out for the terminal's present size.
        TScreen::resume();
        TEventQueue::resume();
        TSystemError::resume();
        handedBack = false;
    }
}

TvConsoleSession::~TvConsoleSession()
{
    if (nested_)
        return;

    // Same order as TApplication::suspend().
    TSystemError::suspend();
    TEventQueue::suspend();
    TScreen::suspend();
    handedBack = true;

    restoreShellState();
}

} // namespace dottalk::tui
