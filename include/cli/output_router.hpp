// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include <iosfwd>
#include <memory>
#include <string>

namespace cli {

enum class OutputDest {
    Console,
    File,
    Printer,
    Null
};

class OutputRouter {
public:
    static OutputRouter& instance();

    std::ostream& out();

    // Independent of SET ALTERNATE: regression graders retain their captures.
    // The caller owns sink until end_capture(), and must restore its streams first.
    // nullptr sink permits quiet-only capture. Nested capture refuses unchanged.
    // Quiet suppresses console presentation, not alternate files or evidence.
    // end_capture flushes the sink, reports write/flush failure, and releases it.
    // These methods do not redirect cout/cerr; the scoped caller does that.
    bool begin_capture(std::streambuf* sink, bool quiet);
    bool end_capture();
    bool capture_active() const;
    void capture_quiet(bool quiet);

    // MUTE (AIF-204 A4): while the count is above zero everything written to
    // out() is dropped -- console, capture, taps, print and alternate files.
    // The AGENT() function uses it so an agent called inside an expression
    // returns its value without printing. Nests; pair every push with a pop.
    void push_mute();
    void pop_mute();

    // A TAP is an extra sink that receives everything the capture receives,
    // independent of it: taps nest, never refuse, and are not silenced by a
    // quiet capture. DOTSCRIPT OUT uses one, so its transcript is complete
    // whether or not REGRESSION ... LOG holds the capture (2026-12-06).
    // Remove a tap before its streambuf is destroyed.
    void add_tap(std::streambuf* sink);
    void remove_tap(std::streambuf* sink);

    void talk_line(const std::string& line);
    void console_note(const std::string& line);

    void set_echo(bool on);
    bool echo_on() const;

    void set_console(bool on);
    void set_print(bool on);
    void set_alternate(bool on);
    void set_talk(bool on);

    bool console_on() const;
    bool print_on() const;
    bool alternate_on() const;
    bool talk_on() const;

    void set_paging(bool on);
    bool paging_on() const;

    void set_wrap(bool on);
    bool wrap_on() const;

    void begin_shell_command(bool interactive_input);
    void end_shell_command();

    // Where console output lands. The router keeps the std::cout buffer it saw
    // at construction, so swapping std::cout's buffer does not reach it. A
    // full-screen UI that captures std::cout must swap this too, or routed and
    // plain output arrive out of order. Returns the previous buffer; put it
    // back before buf is destroyed.
    std::streambuf* swap_console_buf(std::streambuf* buf);

    void push_cout_redirect();
    void pop_cout_redirect();

    bool command_aborted() const;

    bool set_print_to(const std::string& path);
    void close_print_to();

    bool set_alternate_to(const std::string& path);
    void close_alternate_to();

    std::string print_to_path() const;
    std::string alternate_to_path() const;

    void set_dest_console();
    bool set_dest_file(const std::string& path);
    bool set_dest_printer(const std::string& printer_name = "");
    void set_dest_null();

    OutputDest dest() const;
    std::string describe_dest() const;

    std::string prn_file_path() const;
    std::string prn_printer_name() const;
    bool prn_uses_default_printer() const;

private:
    OutputRouter();
    ~OutputRouter();

    OutputRouter(const OutputRouter&) = delete;
    OutputRouter& operator=(const OutputRouter&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cli
