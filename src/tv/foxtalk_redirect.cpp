// @dottalk.file v1
// subsystem: tv
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "tv/foxtalk_redirect.hpp"

#include "cli/output_router.hpp"

#include <chrono>
#include <iostream>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <cerrno>
#include <cstdio>
#include <unistd.h>
#endif

namespace foxtalk {

FoxtalkCoutRedirectBuf::FoxtalkCoutRedirectBuf(IOutputSink* sink,
                                               std::streambuf* original,
                                               OutputMode mode)
    : sink_(sink), original_(original), mode_(mode)
{
    setp(buf_, buf_ + sizeof(buf_) - 1);
}

void FoxtalkCoutRedirectBuf::setMode(OutputMode m)
{
    mode_ = m;
}

int FoxtalkCoutRedirectBuf::sync()
{
    flushBuffer();
    return 0;
}

int FoxtalkCoutRedirectBuf::overflow(int ch)
{
    if (ch != EOF) {
        *pptr() = static_cast<char>(ch);
        pbump(1);
    }

    if (ch == '\n') {
        flushBuffer();
        return ch;
    }

    if (pptr() >= epptr())
        flushBuffer();

    return ch;
}

void FoxtalkCoutRedirectBuf::flushBuffer()
{
    if (pptr() == pbase())
        return;

    const std::string s(pbase(), pptr());
    pbump(-static_cast<int>(pptr() - pbase()));

    if ((mode_ == OutputMode::ToWindow || mode_ == OutputMode::ToBoth) && sink_)
        sink_->enqueueChunk(s);

    if ((mode_ == OutputMode::ToConsole || mode_ == OutputMode::ToBoth) && original_) {
        original_->sputn(s.data(), static_cast<std::streamsize>(s.size()));
        original_->pubsync();
    }
}

RedirectController::RedirectController(IOutputSink* sink)
    : sink_(sink)
{
}

RedirectController::~RedirectController()
{
    restore();
}

void RedirectController::install(OutputMode mode)
{
    mode_ = mode;

    oldCout_ = std::cout.rdbuf();
    oldCerr_ = std::cerr.rdbuf();

    // Commands print through std::cout or through the output router. Both must
    // write to the one buffer: the router used to go out by fd 1 and the reader
    // thread, which put a CALC result above its own "> CALC ..." line.
    // The passthrough is the router's old console, not oldCout_: the shell runs
    // this app with std::cout already pointing at the router, so oldCout_ would
    // lead straight back here.
    auto& router = cli::OutputRouter::instance();
    oldRouterConsole_ = router.swap_console_buf(nullptr);
    coutBuf_ = std::make_unique<FoxtalkCoutRedirectBuf>(sink_, oldRouterConsole_, mode_);
    router.swap_console_buf(coutBuf_.get());
    cerrBuf_ = std::make_unique<FoxtalkCoutRedirectBuf>(sink_, oldCerr_, mode_);

    std::cout.rdbuf(static_cast<std::streambuf*>(coutBuf_.get()));
    std::cerr.rdbuf(static_cast<std::streambuf*>(cerrBuf_.get()));

    startCStdCapture();
}

void RedirectController::restore()
{
    stopCStdCapture();

    if (oldRouterConsole_) {
        cli::OutputRouter::instance().swap_console_buf(oldRouterConsole_);
        oldRouterConsole_ = nullptr;
    }

    if (oldCout_) {
        std::cout.rdbuf(oldCout_);
        oldCout_ = nullptr;
    }

    if (oldCerr_) {
        std::cerr.rdbuf(oldCerr_);
        oldCerr_ = nullptr;
    }

    coutBuf_.reset();
    cerrBuf_.reset();
}

void RedirectController::setMode(OutputMode mode)
{
    mode_ = mode;

    if (coutBuf_)
        coutBuf_->setMode(mode_);

    if (cerrBuf_)
        cerrBuf_->setMode(mode_);
}

#ifdef _WIN32

void RedirectController::readerThreadLoop(RedirectController* self, int fd)
{
    char buf[64 * 1024];

    while (self->running_.load(std::memory_order_relaxed)) {
        const int n = _read(fd, buf, static_cast<unsigned>(sizeof(buf)));
        if (n <= 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
            continue;
        }

        if (self->sink_)
            self->sink_->enqueueChunk(std::string(buf, buf + n));
    }
}

void RedirectController::startCStdCapture()
{
    running_.store(true, std::memory_order_relaxed);

    oldStdout_ = _dup(1);
    oldStderr_ = _dup(2);

    if (_pipe(pipeOut_, 64 * 1024, _O_TEXT) == 0) {
        _dup2(pipeOut_[1], 1);
        tOut_ = std::thread(&RedirectController::readerThreadLoop, this, pipeOut_[0]);
    }

    if (_pipe(pipeErr_, 64 * 1024, _O_TEXT) == 0) {
        _dup2(pipeErr_[1], 2);
        tErr_ = std::thread(&RedirectController::readerThreadLoop, this, pipeErr_[0]);
    }
}

void RedirectController::stopCStdCapture()
{
    running_.store(false, std::memory_order_relaxed);

    if (oldStdout_ != -1) {
        _dup2(oldStdout_, 1);
        _close(oldStdout_);
        oldStdout_ = -1;
    }

    if (oldStderr_ != -1) {
        _dup2(oldStderr_, 2);
        _close(oldStderr_);
        oldStderr_ = -1;
    }

    if (pipeOut_[1] != -1) {
        _close(pipeOut_[1]);
        pipeOut_[1] = -1;
    }

    if (pipeErr_[1] != -1) {
        _close(pipeErr_[1]);
        pipeErr_[1] = -1;
    }

    if (tOut_.joinable())
        tOut_.join();

    if (tErr_.joinable())
        tErr_.join();

    if (pipeOut_[0] != -1) {
        _close(pipeOut_[0]);
        pipeOut_[0] = -1;
    }

    if (pipeErr_[0] != -1) {
        _close(pipeErr_[0]);
        pipeErr_[0] = -1;
    }
}

#else

// A pipe makes stdout fully buffered, so printf would sit until the buffer
// filled. Unbuffered mode lets the output window see it while the shell is
// still up. The reader only enqueues. It does not write the saved fd.
// dup2 returns the new descriptor on success, or -1 on error.
void RedirectController::readerThreadLoop(RedirectController* self, int fd)
{
    char buf[64 * 1024];

    for (;;) {
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (n == 0)
            break;

        if (self->sink_)
            self->sink_->enqueueChunk(std::string(buf, buf + static_cast<std::size_t>(n)));
    }
}

void RedirectController::startCStdCapture()
{
    running_.store(true, std::memory_order_relaxed);

    std::fflush(stdout);
    std::fflush(stderr);

    oldStdout_ = ::dup(1);
    if (oldStdout_ >= 0) {
        int ends[2] = {-1, -1};
        if (::pipe(ends) != 0) {
            ::close(oldStdout_);
            oldStdout_ = -1;
        } else if (::dup2(ends[1], 1) < 0) {
            ::close(ends[0]);
            ::close(ends[1]);
            ::close(oldStdout_);
            oldStdout_ = -1;
        } else {
            pipeOut_[0] = ends[0];
            pipeOut_[1] = ends[1];
            std::setvbuf(stdout, nullptr, _IONBF, 0);
            tOut_ = std::thread(&RedirectController::readerThreadLoop, this, pipeOut_[0]);
        }
    }

    oldStderr_ = ::dup(2);
    if (oldStderr_ >= 0) {
        int ends[2] = {-1, -1};
        if (::pipe(ends) != 0) {
            ::close(oldStderr_);
            oldStderr_ = -1;
        } else if (::dup2(ends[1], 2) < 0) {
            ::close(ends[0]);
            ::close(ends[1]);
            ::close(oldStderr_);
            oldStderr_ = -1;
        } else {
            pipeErr_[0] = ends[0];
            pipeErr_[1] = ends[1];
            std::setvbuf(stderr, nullptr, _IONBF, 0);
            tErr_ = std::thread(&RedirectController::readerThreadLoop, this, pipeErr_[0]);
        }
    }
}

void RedirectController::stopCStdCapture()
{
    running_.store(false, std::memory_order_relaxed);

    // Push any libc buffer into the pipe before fd 1 and fd 2 are restored.
    std::fflush(stdout);
    std::fflush(stderr);

    if (oldStdout_ >= 0 && ::dup2(oldStdout_, 1) >= 0) {
        ::close(oldStdout_);
        oldStdout_ = -1;
        std::setvbuf(stdout, nullptr, ::isatty(1) ? _IOLBF : _IOFBF, 0);
    }

    if (oldStderr_ >= 0 && ::dup2(oldStderr_, 2) >= 0) {
        ::close(oldStderr_);
        oldStderr_ = -1;
        std::setvbuf(stderr, nullptr, _IONBF, 0);
    }

    if (pipeOut_[1] >= 0) {
        ::close(pipeOut_[1]);
        pipeOut_[1] = -1;
    }

    if (pipeErr_[1] >= 0) {
        ::close(pipeErr_[1]);
        pipeErr_[1] = -1;
    }

    if (tOut_.joinable())
        tOut_.join();

    if (tErr_.joinable())
        tErr_.join();

    if (pipeOut_[0] >= 0) {
        ::close(pipeOut_[0]);
        pipeOut_[0] = -1;
    }

    if (pipeErr_[0] >= 0) {
        ::close(pipeErr_[0]);
        pipeErr_[0] = -1;
    }
}

#endif

} // namespace foxtalk