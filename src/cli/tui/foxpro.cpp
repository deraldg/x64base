// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: orthogonal Turbo Vision shell
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

// Boundary: presentation only. This TUI does not register commands and does
// not touch engine state itself. Each entered line goes to shell_execute_line
// with a DbArea reference, the same path browsetui_dispatch_line uses.
// The screen is the real console during that call, so the command can read
// stdin. cout, cerr, and C stdout/stderr are copied into the window after.
//
// The class is dottalk::tui::TDotTalkApp so it does not collide with the
// TDotTalkApp already defined in src/tv/cmd_foxpro.cpp.

#if DOTTALK_TV_AVAILABLE

#include "xbase.hpp"
#include "shell_api.hpp"
#include "cli/shell_exit_request.hpp"
#include "foxpro.hpp"

#include <cstring>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>

#include <cerrno>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

extern "C" xbase::XBaseEngine* shell_engine();

namespace dottalk {
namespace tui {
namespace {

constexpr ushort cmDotTalkRun = 2100;
constexpr ushort cmDotTalkHelp = 2101;
constexpr ushort cmDotTalkAbout = 2102;
constexpr ushort cmDotTalkFocus = 2103;

std::string trim_copy(const std::string& s)
{
    const std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return {};
    const std::size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

xbase::DbArea& current_area(xbase::DbArea& fallback)
{
    if (xbase::XBaseEngine* eng = shell_engine())
        return eng->area(eng->currentArea());
    return fallback;
}

class TCommandDialog;

class TCommandInput : public TInputLine {
public:
    TCommandInput(const TRect& r, int limit)
        : TInputLine(r, limit)
    {
    }

    void handleEvent(TEvent& ev) override;
};

void write_all(int fd, const char* p, int n)
{
    while (n > 0) {
#ifdef _WIN32
        const int w = _write(fd, p, n);
#else
        const int w = static_cast<int>(::write(fd, p, static_cast<size_t>(n)));
#endif
        if (w <= 0)
            return;
        p += w;
        n -= w;
    }
}

// Stock TTerminal draws from column 0 and never sets limit.x, so a horizontal
// bar would not move. This subclass scrolls on x and records the widest line.
class TCommandTerminal : public TTerminal {
public:
    TCommandTerminal(const TRect& bounds, TScrollBar* h, TScrollBar* v, ushort buf)
        : TTerminal(bounds, h, v, buf)
    {
    }

    int do_sputn(const char* s, int count) override
    {
        const int n = TTerminal::do_sputn(s, count);
        int wide = widestLine();
        if (wide < size.x)
            wide = size.x;
        if (wide != limit.x)
            setLimit(wide, limit.y);
        return n;
    }

    void draw() override
    {
        TDrawBuffer b;
        char s[256];
        TColorAttr color = mapColor(1);
        setCursor(-1, -1);

        ushort endLine = queFront;
        const ushort bottomLine = static_cast<ushort>(size.y + delta.y);
        if (limit.y > bottomLine) {
            endLine = prevLines(queFront, static_cast<ushort>(limit.y - bottomLine));
            bufDec(endLine);
        }

        int y = 0;
        if (limit.y > size.y)
            y = size.y - 1;
        else {
            for (y = limit.y; y < size.y; ++y)
                writeChar(0, static_cast<short>(y), ' ', 1, static_cast<ushort>(size.x));
            y = limit.y - 1;
        }

        for (; y >= 0; --y) {
            int x = 0;
            int skip = delta.x;
            ushort begLine = prevLines(endLine, 1);
            ushort linePos = begLine;
            while (linePos != endLine) {
                size_t sLen = 0;
                if (endLine >= linePos) {
                    sLen = endLine - linePos;
                    if (sLen > sizeof(s) - 1)
                        sLen = sizeof(s) - 1;
                    std::memcpy(s, &buffer[linePos], sLen);
                } else {
                    size_t first = bufSize - linePos;
                    if (first > sizeof(s) - 1)
                        first = sizeof(s) - 1;
                    size_t second = endLine;
                    if (second > sizeof(s) - 1 - first)
                        second = sizeof(s) - 1 - first;
                    std::memcpy(s, &buffer[linePos], first);
                    if (second > 0)
                        std::memcpy(&s[first], buffer, second);
                    sLen = first + second;
                }
                if (linePos >= bufSize - sLen)
                    linePos = static_cast<ushort>(sLen - (bufSize - linePos));
                else
                    linePos = static_cast<ushort>(linePos + sLen);

                if (skip >= static_cast<int>(sLen)) {
                    skip -= static_cast<int>(sLen);
                    continue;
                }
                const ushort off = static_cast<ushort>(skip);
                skip = 0;
                if (x < size.x) {
                    const ushort room = static_cast<ushort>(size.x - x);
                    x += b.moveStr(static_cast<ushort>(x), TStringView(s, sLen), color, room, off);
                }
            }
            b.moveChar(static_cast<ushort>(x), ' ', color, static_cast<ushort>(size.x > x ? size.x - x : 0));
            writeBuf(0, static_cast<short>(y), static_cast<ushort>(size.x), 1, b);
            if (endLine == queFront)
                setCursor(static_cast<short>(x), static_cast<short>(y));
            endLine = begLine;
            bufDec(endLine);
        }
    }

private:
    int widestLine() const
    {
        int best = 0;
        int col = 0;
        auto feed = [&](char ch) {
            if (ch == '\n') {
                if (col > best)
                    best = col;
                col = 0;
                return;
            }
            if (ch != '\r')
                ++col;
        };
        if (queFront >= queBack) {
            for (ushort i = queBack; i != queFront; ++i)
                feed(buffer[i]);
        } else {
            for (ushort i = queBack; i < bufSize; ++i)
                feed(buffer[i]);
            for (ushort i = 0; i != queFront; ++i)
                feed(buffer[i]);
        }
        if (col > best)
            best = col;
        return best;
    }
};

void append_terminal(TCommandTerminal* term, const std::string& text)
{
    if (!term || text.empty())
        return;
    const int chunk = 8000;
    size_t i = 0;
    while (i < text.size()) {
        size_t n = text.size() - i;
        if (n > static_cast<size_t>(chunk))
            n = static_cast<size_t>(chunk);
        term->do_sputn(text.data() + i, static_cast<int>(n));
        i += n;
    }
}

// Copies fd 1 and fd 2 into a string and back onto the real console.
// The reader threads never touch a Turbo Vision view.
class ConsoleCapture {
public:
    ConsoleCapture()
        : installed_(false)
        , oldOut_(-1)
        , oldErr_(-1)
    {
        pipeOut_[0] = pipeOut_[1] = -1;
        pipeErr_[0] = pipeErr_[1] = -1;
    }

    ~ConsoleCapture()
    {
        restore();
    }

    void install()
    {
        if (installed_)
            return;
        std::cout.flush();
        std::cerr.flush();
        std::fflush(stdout);
        std::fflush(stderr);
        start_fd(1, pipeOut_, threadOut_, oldOut_);
        start_fd(2, pipeErr_, threadErr_, oldErr_);
        installed_ = oldOut_ >= 0 || oldErr_ >= 0;
    }

    std::string take()
    {
        restore();
        std::lock_guard<std::mutex> lock(mu_);
        std::string out;
        out.swap(text_);
        return out;
    }

private:
    void append(const char* p, int n)
    {
        std::lock_guard<std::mutex> lock(mu_);
        text_.append(p, p + n);
    }

    void start_fd(int fd, int pipefd[2], std::thread& th, int& saved)
    {
        saved = -1;
        pipefd[0] = pipefd[1] = -1;
#ifdef _WIN32
        const int duped = _dup(fd);
        if (duped < 0)
            return;
        int ends[2] = {-1, -1};
        if (_pipe(ends, 64 * 1024, _O_TEXT) != 0) {
            _close(duped);
            return;
        }
        if (_dup2(ends[1], fd) != 0) {
            _close(ends[0]);
            _close(ends[1]);
            _close(duped);
            return;
        }
#else
        const int duped = ::dup(fd);
        if (duped < 0)
            return;
        int ends[2] = {-1, -1};
        if (::pipe(ends) != 0) {
            ::close(duped);
            return;
        }
        if (::dup2(ends[1], fd) != 0) {
            ::close(ends[0]);
            ::close(ends[1]);
            ::close(duped);
            return;
        }
#endif
        saved = duped;
        pipefd[0] = ends[0];
        pipefd[1] = ends[1];
        const int readFd = ends[0];
        th = std::thread([this, readFd, saved] {
            char buf[4096];
            for (;;) {
#ifdef _WIN32
                const int n = _read(readFd, buf, sizeof buf);
#else
                const int n = static_cast<int>(::read(readFd, buf, sizeof buf));
#endif
                if (n > 0) {
                    write_all(saved, buf, n);
                    append(buf, n);
                    continue;
                }
                if (n < 0 && errno == EINTR)
                    continue;
                break;
            }
        });
    }

    void close_write_ends()
    {
#ifdef _WIN32
        if (pipeOut_[1] >= 0) {
            _close(pipeOut_[1]);
            pipeOut_[1] = -1;
        }
        if (pipeErr_[1] >= 0) {
            _close(pipeErr_[1]);
            pipeErr_[1] = -1;
        }
#else
        if (pipeOut_[1] >= 0) {
            ::close(pipeOut_[1]);
            pipeOut_[1] = -1;
        }
        if (pipeErr_[1] >= 0) {
            ::close(pipeErr_[1]);
            pipeErr_[1] = -1;
        }
#endif
    }

    void restore()
    {
        if (!installed_)
            return;
        installed_ = false;
        std::cout.flush();
        std::cerr.flush();
        std::fflush(stdout);
        std::fflush(stderr);
#ifdef _WIN32
        if (oldOut_ >= 0)
            _dup2(oldOut_, 1);
        if (oldErr_ >= 0)
            _dup2(oldErr_, 2);
#else
        if (oldOut_ >= 0)
            ::dup2(oldOut_, 1);
        if (oldErr_ >= 0)
            ::dup2(oldErr_, 2);
#endif
        close_write_ends();
        if (threadOut_.joinable())
            threadOut_.join();
        if (threadErr_.joinable())
            threadErr_.join();
#ifdef _WIN32
        if (pipeOut_[0] >= 0) {
            _close(pipeOut_[0]);
            pipeOut_[0] = -1;
        }
        if (pipeErr_[0] >= 0) {
            _close(pipeErr_[0]);
            pipeErr_[0] = -1;
        }
        if (oldOut_ >= 0) {
            _close(oldOut_);
            oldOut_ = -1;
        }
        if (oldErr_ >= 0) {
            _close(oldErr_);
            oldErr_ = -1;
        }
#else
        if (pipeOut_[0] >= 0) {
            ::close(pipeOut_[0]);
            pipeOut_[0] = -1;
        }
        if (pipeErr_[0] >= 0) {
            ::close(pipeErr_[0]);
            pipeErr_[0] = -1;
        }
        if (oldOut_ >= 0) {
            ::close(oldOut_);
            oldOut_ = -1;
        }
        if (oldErr_ >= 0) {
            ::close(oldErr_);
            oldErr_ = -1;
        }
#endif
    }

    bool installed_;
    int oldOut_;
    int oldErr_;
    int pipeOut_[2];
    int pipeErr_[2];
    std::thread threadOut_;
    std::thread threadErr_;
    std::mutex mu_;
    std::string text_;
};

class TCommandDialog : public TDialog {
public:
    TCommandDialog(const TRect& r, xbase::DbArea& area)
        : TWindowInit(&TWindow::initFrame)
        , TDialog(r, "DotTalk")
        , area_(&area)
        , input_(nullptr)
        , term_(nullptr)
    {
        palette = dpCyanDialog;
        flags = static_cast<uchar>(flags & ~wfClose);

        const int width = r.b.x - r.a.x;
        const int height = r.b.y - r.a.y;
        int right = width - 1;
        if (right < 8)
            right = 8;
        int inputY = height - 2;
        if (inputY < 1)
            inputY = 1;

        // Output fills the window. The command line sits on the last interior row.
        if (inputY >= 5 && right >= 4) {
            auto* hbar = new TScrollBar(TRect(1, inputY - 1, right - 1, inputY));
            hbar->options |= ofPostProcess;
            insert(hbar);
            auto* vbar = new TScrollBar(TRect(right - 1, 1, right, inputY - 1));
            vbar->options |= ofPostProcess;
            insert(vbar);
            term_ = new TCommandTerminal(TRect(1, 1, right - 1, inputY - 1), hbar, vbar, 32000);
            insert(term_);
        } else if (inputY >= 4 && right >= 4) {
            auto* vbar = new TScrollBar(TRect(right - 1, 1, right, inputY));
            vbar->options |= ofPostProcess;
            insert(vbar);
            term_ = new TCommandTerminal(TRect(1, 1, right - 1, inputY), nullptr, vbar, 32000);
            insert(term_);
        }

        input_ = new TCommandInput(TRect(1, inputY, right, inputY + 1), 255);
        insert(input_);
        input_->select();
    }

    void submit();

private:
    xbase::DbArea* area_;
    TCommandInput* input_;
    TCommandTerminal* term_;
};

void TCommandInput::handleEvent(TEvent& ev)
{
    if (ev.what == evKeyDown && ev.keyDown.keyCode == kbEnter) {
        static_cast<TCommandDialog*>(owner)->submit();
        clearEvent(ev);
        return;
    }
    if (ev.what == evKeyDown && ev.keyDown.keyCode == kbEsc) {
        static char empty[] = "";
        setData(empty);
        selectAll(True);
        clearEvent(ev);
        return;
    }
    TInputLine::handleEvent(ev);
}

void TCommandDialog::submit()
{
    if (!input_ || !input_->data || !area_)
        return;

    const std::string line = trim_copy(input_->data);
    static char empty[] = "";
    input_->setData(empty);
    input_->selectAll(True);
    if (line.empty())
        return;

    xbase::DbArea& area = current_area(*area_);

    // Suspend first so stdin is the real console, then copy fd 1 and fd 2.
    // finish() restores the descriptors and the TUI even if the dispatcher throws.
    struct RunGuard {
        ConsoleCapture cap;
        bool suspended;
        bool done;
        RunGuard()
            : suspended(false)
            , done(false)
        {
            if (TProgram::application) {
                TProgram::application->suspend();
                suspended = true;
            }
            cap.install();
        }
        std::string finish()
        {
            if (done)
                return {};
            done = true;
            std::string text = cap.take();
            if (suspended && TProgram::application) {
                TProgram::application->resume();
                TProgram::application->redraw();
            }
            return text;
        }
        ~RunGuard()
        {
            finish();
        }
        RunGuard(const RunGuard&) = delete;
        RunGuard& operator=(const RunGuard&) = delete;
    };

    bool leave = false;
    std::string shown;
    {
        RunGuard guard;
        std::cout << "\n> " << line << "\n";
        const bool ok = shell_execute_line(area, line);
        if (!ok)
            std::cout << "Command failed.\n";
        leave = xbase::shell_exit_requested();
        if (leave)
            xbase::clear_shell_exit_request();
        shown = guard.finish();
    }
    append_terminal(term_, shown);

    if (input_)
        input_->select();

    if (leave && TProgram::application) {
        TEvent quit{};
        quit.what = evCommand;
        quit.message.command = cmQuit;
        TProgram::application->putEvent(quit);
    }
}

} // namespace

TDotTalkApp::TDotTalkApp(xbase::DbArea& area)
    : TProgInit(&TDotTalkApp::initStatusLine,
                &TDotTalkApp::initMenuBar,
                &TDotTalkApp::initDeskTop)
    , area_(&area)
    , command_(nullptr)
    , restoreTitle_(false)
{
    rememberConsoleTitle();
    openCommandDialog();
}

TDotTalkApp::~TDotTalkApp()
{
    restoreConsoleTitle();
}

void TDotTalkApp::rememberConsoleTitle()
{
#ifdef _WIN32
    savedTitle_[0] = '\0';
    const DWORD n = GetConsoleTitleA(savedTitle_, static_cast<DWORD>(sizeof savedTitle_));
    if (n > 0)
        restoreTitle_ = true;
    SetConsoleTitleA("DotTalk");
#else
    std::fputs("\033]0;DotTalk\007", stdout);
    std::fflush(stdout);
#endif
}

void TDotTalkApp::restoreConsoleTitle()
{
#ifdef _WIN32
    if (restoreTitle_)
        SetConsoleTitleA(savedTitle_);
#else
    (void)restoreTitle_;
#endif
}

void TDotTalkApp::openCommandDialog()
{
    int sw = static_cast<int>(TScreen::screenWidth);
    int sh = static_cast<int>(TScreen::screenHeight);
    if (sw < 4)
        sw = 4;
    if (sh < 4)
        sh = 4;

    int w = sw / 2;
    int h = sh / 2;
    if (w < 24)
        w = sw;
    if (h < 8)
        h = sh;

    auto* dialog = new TCommandDialog(TRect(0, 0, w, h), *area_);
    dialog->options |= ofCentered;
    command_ = dialog;
    if (deskTop)
        deskTop->insert(dialog);
    dialog->select();
}

void TDotTalkApp::focusCommand()
{
    if (command_)
        command_->select();
}

void TDotTalkApp::showHelp()
{
    messageBox(
        "DotTalk\n\n"
        "Type a command and press Enter.\n"
        "Output stays in the command window.\n"
        "Scroll long lines with the bottom bar.\n"
        "F1 Help    Alt-X Exit    F10 Menu\n"
        "File / Exit also returns to the shell.",
        mfInformation | mfOKButton);
}

void TDotTalkApp::showAbout()
{
    messageBox(
        "DotTalk\n\n"
        "FoxPro-style command shell.\n"
        "Commands run through the shell dispatcher.",
        mfInformation | mfOKButton);
}

void TDotTalkApp::handleEvent(TEvent& event)
{
    TApplication::handleEvent(event);
    if (event.what != evCommand)
        return;

    switch (event.message.command) {
    case cmDotTalkHelp:
        showHelp();
        clearEvent(event);
        break;
    case cmDotTalkAbout:
        showAbout();
        clearEvent(event);
        break;
    case cmDotTalkFocus:
        focusCommand();
        clearEvent(event);
        break;
    default:
        break;
    }
}

TMenuBar* TDotTalkApp::initMenuBar(TRect r)
{
    r.b.y = r.a.y + 1;
    return new TMenuBar(r,
        *new TSubMenu("~F~ile", kbAltF) +
            *new TMenuItem("E~x~it", cmQuit, kbAltX, hcNoContext, "Alt-X") +
        *new TSubMenu("~E~dit", kbAltE) +
            *new TMenuItem("~C~ommand", cmDotTalkFocus, kbNoKey) +
        *new TSubMenu("~R~ecord", kbAltR) +
            *new TMenuItem("~C~ommand", cmDotTalkFocus, kbNoKey) +
        *new TSubMenu("~V~iew", kbAltV) +
            *new TMenuItem("~C~ommand", cmDotTalkFocus, kbNoKey) +
        *new TSubMenu("~P~rogram", kbAltP) +
            *new TMenuItem("~C~ommand", cmDotTalkFocus, kbNoKey) +
        *new TSubMenu("~W~indow", kbAltW) +
            *new TMenuItem("~C~ommand", cmDotTalkFocus, kbNoKey) +
        *new TSubMenu("~S~ystem", kbAltS) +
            *new TMenuItem("~A~bout", cmDotTalkAbout, kbNoKey) +
        *new TSubMenu("~H~elp", kbAltH) +
            *new TMenuItem("~H~elp", cmDotTalkHelp, kbF1, hcNoContext, "F1")
    );
}

TStatusLine* TDotTalkApp::initStatusLine(TRect r)
{
    r.a.y = r.b.y - 1;
    return new TStatusLine(r,
        *new TStatusDef(0, 0xFFFF) +
            *new TStatusItem("~F1~ Help", kbF1, cmDotTalkHelp) +
            *new TStatusItem("~Alt-X~ Exit", kbAltX, cmQuit) +
            *new TStatusItem("~F10~ Menu", kbF10, cmMenu)
    );
}

TPalette& TDotTalkApp::getPalette() const
{
    // Indexes 1..7 of the application palette are the desktop, the menu
    // (bar and pulldowns), and the status line. FoxPro MS-DOS is a blue
    // desktop with black-on-cyan menus and a white-on-blue selection.
    static char colorBytes[sizeof(cpAppColor)];
    static int ready = 0;
    if (!ready) {
        std::memcpy(colorBytes, cpAppColor, sizeof(cpAppColor));
        colorBytes[0] = '\x17'; // white on blue
        colorBytes[1] = '\x30'; // black on cyan
        colorBytes[2] = '\x38'; // gray on cyan
        colorBytes[3] = '\x3E'; // yellow on cyan
        colorBytes[4] = '\x1F'; // bright white on blue
        colorBytes[5] = '\x17'; // white on blue
        colorBytes[6] = '\x1E'; // yellow on blue
        // Cyan-dialog scroller normal text is app index 0x65 (stock yellow
        // on cyan). FoxPro command text is black on cyan.
        colorBytes[0x64] = '\x30';
        // Cyan-dialog input line uses app index 0x1F. Bright white on blue
        // keeps the command line distinct from the output.
        colorBytes[0x1E] = '\x1F';
        ready = 1;
    }

    static TPalette color(colorBytes, sizeof(cpAppColor) - 1);
    static TPalette blackwhite(cpAppBlackWhite, sizeof(cpAppBlackWhite) - 1);
    static TPalette monochrome(cpAppMonochrome, sizeof(cpAppMonochrome) - 1);
    static TPalette* palettes[] = { &color, &blackwhite, &monochrome };
    return *(palettes[appPalette]);
}

} // namespace tui
} // namespace dottalk

#endif // DOTTALK_TV_AVAILABLE
