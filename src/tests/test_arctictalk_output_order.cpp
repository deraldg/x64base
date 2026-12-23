// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

// ArcticTalk's Output window must show a command above its answer. LIST prints
// through std::cout and CALC through cli::OutputRouter; the redirect has to put
// both into one stream. Runs without Turbo Vision.

#include "cli/output_router.hpp"
#include "tv/foxtalk_redirect.hpp"

#include <cstdio>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>

namespace {

struct Sink : foxtalk::IOutputSink {
    std::mutex m;
    std::string text;
    void enqueueChunk(const std::string& s) override {
        std::lock_guard<std::mutex> lk(m);
        text += s;
    }
    std::string take() {
        std::lock_guard<std::mutex> lk(m);
        std::string t;
        t.swap(text);
        return t;
    }
};

int failures = 0;

void expect(const char* what, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failures;
    std::fprintf(stderr, "FAIL %s\n  got:  [%s]\n  want: [%s]\n",
                 what, got.c_str(), want.c_str());
}

} // namespace

int main() {
    // Stands in for the terminal. Set before the router is first used, because
    // the router keeps the std::cout buffer it finds then.
    std::ostringstream terminal;
    std::streambuf* const real = std::cout.rdbuf(terminal.rdbuf());
    auto& router = cli::OutputRouter::instance();
    std::string window, both, after;

    // The shell runs each command, ARCTICTALK included, with std::cout routed.
    router.push_cout_redirect();
    {
        Sink sink;
        foxtalk::RedirectController redirect(&sink);
        redirect.install(foxtalk::OutputMode::ToWindow);

        std::cout << "> CALC\n";
        router.out() << "GGGGG" << '\n';
        std::cout << "> LIST\n" << "No table open.\n";
        router.out() << "routed\n";
        std::cout << "plain\n";
        std::cout.flush();
        window = sink.take();

        // The passthrough must reach the old console, not loop back.
        redirect.setMode(foxtalk::OutputMode::ToBoth);
        router.out() << "both\n";
        std::cout.flush();
        both = sink.take();
    }
    router.out() << "after\n";
    router.pop_cout_redirect();
    after = terminal.str();
    std::cout.rdbuf(real);

    expect("window order", window,
           "> CALC\nGGGGG\n> LIST\nNo table open.\nrouted\nplain\n");
    expect("both", both, "both\n");
    expect("terminal", after, "both\nafter\n");
    if (failures) return 1;
    std::cout << "arctictalk output order: ok\n";
    return 0;
}
