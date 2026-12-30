// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: nested SCAN, LOOP, WHILE and UNTIL blocks and the runner that steps them
// project: project.x64base.runtime
// lane: AIF-218
// owner: member.derald
// status: experimental

// src/cli/block_run.hpp -- AIF-218 M4, lifting the nesting ceilings.
// Decisions: docs/maintenance/DOTSCRIPT_FUNCTIONS_SPEC_V1.md sec. 9.
//
// Each loop command keeps its own capture buffer and its own policy. What is
// shared here is the stepping of one running loop, so that
//   - a loop that runs owns its body and state, and an inner loop cannot
//     overwrite them;
//   - a complete block inside a body is captured and run as a block;
//   - the function executor can step a loop on its explicit stack (F35).

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace dottalk::blocks {

enum class BlockKind { None, Loop, While, Until, Scan };

const char* opener_name(BlockKind k);
const char* closer_name(BlockKind k);
// The block a line opens or closes. USAGE, HELP and ? requests are None.
BlockKind opener_of(const std::string& line);
BlockKind closer_of(const std::string& line);

inline constexpr std::size_t kNone = static_cast<std::size_t>(-1);
// For each line that opens a block closed later in 'lines', the index of the
// closer; kNone elsewhere. An unmatched opener or closer stays unmatched.
std::vector<std::size_t> match_blocks(const std::vector<std::string>& lines);

bool capturing(BlockKind k);
void capture_line(BlockKind k, xbase::DbArea& area, const std::string& line);
void drop_capture(BlockKind k);

// Used by a reader while it captures the body of one block.
struct NestCounter {
    int open[5] = {0, 0, 0, 0, 0};
    // True when 'line' belongs to a block nested in the body being captured
    // and would otherwise have been taken as its end.
    bool inner(BlockKind outer, const std::string& line);
};

// One running loop. A subclass supplies the policy of its command.
class Run {
public:
    Run(BlockKind kind, xbase::DbArea& area, std::vector<std::string> body);
    virtual ~Run();
    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;

    // The next line to run, or nullptr when the loop is over. The pointer is
    // valid until the next call.
    const std::string* next();
    // After the line from next() has run.
    void after();
    // Ends the loop as STOP_ON_ERROR does.
    void halt();
    // Prints the summary. Once.
    void finish();

    xbase::DbArea& area() const { return area_; }
    BlockKind kind() const { return kind_; }
    // True when the line from next() closes a nested block.
    bool closing_inner() const { return inner_ != BlockKind::None; }
    std::size_t iteration() const { return iteration_; }
    virtual void execute(const std::string& line);

protected:
    virtual bool enter() = 0;                 // begin an iteration; false: no more
    virtual void leave(bool completed) = 0;   // end it
    virtual void report() = 0;
    virtual bool skipped(const std::string&) const { return false; }

    xbase::DbArea& area_;
    std::vector<std::string> body_;
    std::uint64_t gen0_;
    bool stopped_ = false;

private:
    BlockKind kind_;
    std::vector<std::size_t> match_;
    std::size_t pc_ = 0;
    std::size_t iteration_ = 0;
    bool inside_ = false;
    bool over_ = false;
    bool finished_ = false;
    BlockKind inner_ = BlockKind::None;
};

// Runs the loop now, or hands it to the function executor that asked for it.
void start(std::unique_ptr<Run> run);

// While alive, the first start() hands its loop over instead of running it.
class Deferral {
public:
    Deferral();
    ~Deferral();
    Deferral(const Deferral&) = delete;
    Deferral& operator=(const Deferral&) = delete;
    std::unique_ptr<Run> take();
private:
    Deferral* outer_;
    std::unique_ptr<Run> run_;
    friend void start(std::unique_ptr<Run>);
};

// Puts a capture slot back as it was when the loop that owns this ends.
template <class S>
class KeepSlot {
public:
    explicit KeepSlot(S& slot) : slot_(slot), saved_(slot) {}
    ~KeepSlot() { slot_ = saved_; }
    KeepSlot(const KeepSlot&) = delete;
    KeepSlot& operator=(const KeepSlot&) = delete;
private:
    S& slot_;
    S saved_;
};

} // namespace dottalk::blocks
