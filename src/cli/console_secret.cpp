// @dottalk.file v1
// subsystem: cli
// layer: support
// owns: cli::console::read_secret_no_echo
// project: project.x64base.runtime
// lane: moodle_command
// owner: member.derald
// status: experimental

#include "cli/console_secret.hpp"

#include <iostream>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <termios.h>
#  include <unistd.h>
#endif

namespace cli::console {

namespace {

class EchoOff {
public:
    EchoOff() {
#ifdef _WIN32
        h_ = GetStdHandle(STD_INPUT_HANDLE);
        if (h_ != INVALID_HANDLE_VALUE && h_ != nullptr && GetConsoleMode(h_, &mode_)) {
            ok_ = SetConsoleMode(h_, mode_ & ~static_cast<DWORD>(ENABLE_ECHO_INPUT)) != 0;
        }
#else
        if (::tcgetattr(STDIN_FILENO, &saved_) == 0) {
            termios quiet = saved_;
            quiet.c_lflag &= ~static_cast<tcflag_t>(ECHO);
            ok_ = ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &quiet) == 0;
        }
#endif
    }
    ~EchoOff() {
        if (!ok_) return;
#ifdef _WIN32
        SetConsoleMode(h_, mode_);
#else
        ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_);
#endif
    }
    bool ok() const { return ok_; }
    EchoOff(const EchoOff&) = delete;
    EchoOff& operator=(const EchoOff&) = delete;
private:
    bool ok_ = false;
#ifdef _WIN32
    HANDLE h_ = nullptr;
    DWORD mode_ = 0;
#else
    termios saved_{};
#endif
};

} // namespace

bool can_prompt_for_secret()
{
#ifdef _WIN32
    DWORD mode = 0;
    const HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    return h != INVALID_HANDLE_VALUE && h != nullptr && GetConsoleMode(h, &mode) != 0;
#else
    termios t{};
    return ::isatty(STDIN_FILENO) != 0 && ::tcgetattr(STDIN_FILENO, &t) == 0;
#endif
}

bool read_secret_no_echo(const char* prompt, std::string& out)
{
    out.clear();
    bool got = false;
    {
        EchoOff quiet;
        if (!quiet.ok()) return false;
        std::cout << prompt << std::flush;
        got = static_cast<bool>(std::getline(std::cin, out));
    }
    std::cout << "\n";
    if (!got) { std::cin.clear(); out.clear(); return false; }
    if (!out.empty() && out.back() == '\r') out.pop_back();
    return true;
}

} // namespace cli::console
