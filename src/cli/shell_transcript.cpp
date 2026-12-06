// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.contract v1
// component: shell_transcript
// role: implementation of shared shell transcript capture service
// owner: DotTalk++ CLI / SelfDoc command infrastructure
// first_consumer: DOTSCRIPT OUT/OUTPUT transcript capture
// behavior: TranscriptTeeBuf duplicates stream writes; ScopedShellTranscript owns start/stop lifecycle
// safety: restores std::cout/std::cerr buffers on scope exit; nested calls reuse active transcript instead of replacing it
// mutation_boundary: no DBF/CDX/LMDB/HELP/CMDHELPCHK/MANSTAR mutation; source service only
// interface: shell_transcript::ScopedShellTranscript
// syntax: ScopedShellTranscript(path, append, tee_console, capture_cerr, error_out)
// output: transcript file receives std::cout AND routed (cli::cmdout) output via the OutputRouter capture; std::cout only when that capture is already taken
// console: tee_console=true preserves interactive console visibility
// provenance: MDO-377G v1.1 shell transcript service source patch
// @dottalk.contract.end

#include "shell_transcript.hpp"
#include "cli/output_router.hpp"

#include <iostream>
#include <mutex>

namespace shell_transcript {
namespace {
std::mutex g_mutex;
bool g_active = false;
} // namespace

TranscriptTeeBuf::TranscriptTeeBuf(std::streambuf* primary, std::streambuf* secondary)
    : primary_(primary), secondary_(secondary)
{
}

int TranscriptTeeBuf::overflow(int ch)
{
    if (ch == traits_type::eof()) {
        return sync() == 0 ? traits_type::not_eof(ch) : traits_type::eof();
    }

    bool ok = true;
    if (primary_) ok = ok && (primary_->sputc(static_cast<char>(ch)) != traits_type::eof());
    if (secondary_) ok = ok && (secondary_->sputc(static_cast<char>(ch)) != traits_type::eof());
    return ok ? ch : traits_type::eof();
}

int TranscriptTeeBuf::sync()
{
    bool ok = true;
    if (primary_) ok = ok && (primary_->pubsync() == 0);
    if (secondary_) ok = ok && (secondary_->pubsync() == 0);
    return ok ? 0 : -1;
}

ScopedShellTranscript::ScopedShellTranscript(
    const std::filesystem::path& transcript_path,
    bool append,
    bool tee_console,
    bool capture_cerr,
    std::string* error_out
) {
    std::lock_guard<std::mutex> lock(g_mutex);

    if (g_active) {
        nested_existing_ = true;
        ok_ = true;
        return;
    }

    try {
        const auto parent = transcript_path.parent_path();
        if (!parent.empty()) std::filesystem::create_directories(parent);

        const auto mode = std::ios::out | (append ? std::ios::app : std::ios::trunc);
        file_.open(transcript_path, mode);
        if (!file_) {
            if (error_out) *error_out = "unable to open transcript file: " + transcript_path.string();
            return;
        }

        // CAPTURE AT THE ROUTER, NOT ONLY AT std::cout (2026-12-06).
        //
        // The std::cout tee used here before saw only std::cout. Command
        // messages -- REPLACE, COUNT, LOCATE/FIND/SEEK, PACK, SET ORDER,
        // INDEX, ECHO, DISPLAY -- go through cli::cmdout, whose sink is
        // OutputRouter::out(), and that writes straight to the console buffer
        // the router saved at startup. So DOTSCRIPT OUT documented a full
        // transcript and wrote LIST and STRUCT rows only (user-manual proof
        // run 2026-12-06). The router's independent capture (AIF-174, the
        // channel REGRESSION ... LOG uses) sees both channels in one stream,
        // in order, once std::cout is pointed at the router as well.
        //
        // It is taken as a TAP, not as the capture itself: the capture refuses
        // nesting, and REGRESSION ... LOG may already hold it. A tap does not.
        // TranscriptTeeBuf is no longer used here; it stays as a service.
        auto& router = cli::OutputRouter::instance();
        router.add_tap(file_.rdbuf());
        router_capture_ = true;
        // std::cout is NOT re-pointed. Inside a shell command it already flows
        // through the router (shell.cpp ShellCommandRouteGuard), and anything
        // teeing it on the way -- REGRESSION's validator tee -- keeps working;
        // re-pointing it here would cut that tee out, and teeing it again would
        // write every line twice. std::cerr is not routed by the shell, so it is.
        if (capture_cerr) {
            capture_cerr_ = true;
            old_cerr_ = std::cerr.rdbuf();
            std::cerr.rdbuf(router.out().rdbuf());
        }
        (void)tee_console;   // the router keeps the console; a tap never silences it
        g_active = true;
        started_here_ = true;
        ok_ = true;
    } catch (const std::exception& ex) {
        if (error_out) *error_out = ex.what();
        stop();
    } catch (...) {
        if (error_out) *error_out = "unknown transcript open failure";
        stop();
    }
}

ScopedShellTranscript::~ScopedShellTranscript()
{
    stop();
}

void ScopedShellTranscript::stop() noexcept
{
    if (!started_here_) return;

    try {
        if (cout_tee_) cout_tee_->pubsync();
        if (cerr_tee_) cerr_tee_->pubsync();

        std::cout.flush();
        std::cerr.flush();
        if (old_cout_) std::cout.rdbuf(old_cout_);
        if (capture_cerr_ && old_cerr_) std::cerr.rdbuf(old_cerr_);
        if (router_capture_) {
            cli::OutputRouter::instance().remove_tap(file_.rdbuf());
            router_capture_ = false;
        }

        if (file_) {
            file_.flush();
            file_.close();
        }
    } catch (...) {
        // Destructors must not throw. Stream restoration has already been attempted.
    }

    cout_tee_.reset();
    cerr_tee_.reset();
    old_cout_ = nullptr;
    old_cerr_ = nullptr;
    started_here_ = false;
    ok_ = false;

    std::lock_guard<std::mutex> lock(g_mutex);
    g_active = false;
}

bool active() noexcept
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_active;
}

} // namespace shell_transcript
