// @dottalk.file v1
// subsystem: cli
// layer: core
// owns: nested SCAN, LOOP, WHILE and UNTIL blocks and the runner that steps them
// project: project.x64base.runtime
// lane: AIF-218
// owner: member.derald
// status: experimental

// src/cli/block_run.cpp -- see block_run.hpp.

#include "block_run.hpp"

#include <cctype>
#include <sstream>
#include <utility>

#include "cli/command_registry.hpp"
#include "cli/dotscript_functions.hpp"
#include "cmd_loop.hpp"
#include "cmd_scan.hpp"
#include "loop_state.hpp"
#include "scan_state.hpp"
#include "shell_control_utils.hpp"
#include "xbase.hpp"
#include "xbase_error_context.hpp"

extern "C" bool until_is_active();
void cmd_UNTIL_BUFFER(xbase::DbArea&, std::istringstream&);

namespace dottalk::blocks {

namespace {

const char* const kOpeners[] = {"", "LOOP", "WHILE", "UNTIL", "SCAN"};
const char* const kClosers[] = {"", "ENDLOOP", "ENDWHILE", "ENDUNTIL", "ENDSCAN"};
const char* const kBuffers[] = {"", "LOOP_BUFFER", "WHILE_BUFFER", "UNTIL_BUFFER", "SCAN_BUFFER"};

std::size_t idx(Kind k) { return static_cast<std::size_t>(k); }

bool space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Splits off the first word. 'rest' is trimmed and upper case.
std::string split(const std::string& line, std::string& rest) {
    std::size_t b = 0;
    while (b < line.size() && space(line[b])) ++b;
    std::size_t e = b;
    while (e < line.size() && !space(line[e])) ++e;
    std::size_t r = e, z = line.size();
    while (r < z && space(line[r])) ++r;
    while (z > r && space(line[z - 1])) --z;
    rest = upper(line.substr(r, z - r));
    return upper(line.substr(b, e - b));
}

Kind find(const char* const* names, const std::string& line) {
    std::size_t b = 0;
    while (b < line.size() && space(line[b])) ++b;
    if (b == line.size()) return Kind::None;
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(line[b])));
    if (c != 'L' && c != 'W' && c != 'U' && c != 'S' && c != 'E') return Kind::None;
    std::string rest;
    const std::string w = split(line, rest);
    for (std::size_t i = 1; i < 5; ++i) {
        if (w != names[i]) continue;
        if (rest == "USAGE" || rest == "HELP" || rest == "?") return Kind::None;
        return static_cast<Kind>(i);
    }
    return Kind::None;
}

Deferral* g_deferral = nullptr;

} // namespace

const char* opener_name(Kind k) { return kOpeners[idx(k)]; }
const char* closer_name(Kind k) { return kClosers[idx(k)]; }
Kind opener_of(const std::string& line) { return find(kOpeners, line); }
Kind closer_of(const std::string& line) { return find(kClosers, line); }

std::vector<std::size_t> match_blocks(const std::vector<std::string>& lines) {
    std::vector<std::size_t> m(lines.size(), kNone);
    std::vector<std::pair<Kind, std::size_t>> open;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (const Kind k = opener_of(lines[i]); k != Kind::None) { open.push_back({k, i}); continue; }
        const Kind k = closer_of(lines[i]);
        if (k == Kind::None) continue;
        // The nearest open block of this kind. Blocks left open inside it stay unmatched.
        for (std::size_t j = open.size(); j-- > 0;) {
            if (open[j].first != k) continue;
            m[open[j].second] = i;
            open.resize(j);
            break;
        }
    }
    return m;
}

bool capturing(Kind k) {
    switch (k) {
        case Kind::Loop:  return loopblock::state().active;
        case Kind::While: return while_is_active();
        case Kind::Until: return until_is_active();
        case Kind::Scan:  return scanblock::state().active;
        default:          return false;
    }
}

void capture_line(Kind k, xbase::DbArea& area, const std::string& line) {
    if (k == Kind::None) return;
    std::istringstream cap(line);
    dli::registry().run(area, kBuffers[idx(k)], cap);
}

void drop_capture(Kind k) {
    switch (k) {
        case Kind::Loop:  loopblock::state().active = false; break;
        case Kind::While: while_drop_capture(); break;
        case Kind::Until: until_drop_capture(); break;
        case Kind::Scan:  scanblock::state().active = false; scanblock::state().lines.clear(); break;
        default: break;
    }
}

bool NestCounter::inner(Kind outer, const std::string& line) {
    if (const Kind k = opener_of(line); k != Kind::None) { ++open[idx(k)]; return false; }
    const Kind k = closer_of(line);
    if (k == Kind::None || open[idx(k)] == 0) return false;
    --open[idx(k)];
    // Only these closers would otherwise leave the capture.
    return k == outer || (outer == Kind::Loop && (k == Kind::While || k == Kind::Until));
}

Run::Run(Kind kind, xbase::DbArea& area, std::vector<std::string> body)
    : area_(area), body_(std::move(body)), gen0_(xbase::error::error_generation()),
      kind_(kind), match_(match_blocks(body_)) {}

Run::~Run() = default;

void Run::execute(const std::string& line) {
    if (auto* exec = loop_get_executor()) (*exec)(area_, line);
}

const std::string* Run::next() {
    while (!over_) {
        if (!inside_) {
            if (!enter()) { over_ = true; break; }
            inside_ = true;
            ++iteration_;
            pc_ = 0;
        }
        if (pc_ >= body_.size()) {
            inside_ = false;
            leave(true);
            continue;
        }
        const std::size_t i = pc_++;
        const std::size_t end = match_[i];
        if (end != kNone) {
            pc_ = end + 1;
            if (dottalk::shell_if_is_suppressed()) continue;
            const Kind k = opener_of(body_[i]);
            execute(body_[i]);
            if (xbase::error::errorstop_tripped(gen0_)) {
                if (capturing(k)) drop_capture(k);
                halt();
                break;
            }
            // The opener refused (SCAN with no table): its body is not run loose.
            if (!capturing(k)) continue;
            for (std::size_t j = i + 1; j < end; ++j) capture_line(k, area_, body_[j]);
            inner_ = k;
            return &body_[end];
        }
        if (skipped(body_[i])) continue;
        return &body_[i];
    }
    return nullptr;
}

void Run::after() {
    if (inner_ != Kind::None) {
        if (capturing(inner_)) drop_capture(inner_);
        inner_ = Kind::None;
    }
    // At the LINE, not merely at the iteration (steward ruling 2026-09-01).
    if (xbase::error::errorstop_tripped(gen0_)) halt();
}

void Run::halt() {
    if (over_) return;
    if (inner_ != Kind::None && capturing(inner_)) drop_capture(inner_);
    inner_ = Kind::None;
    stopped_ = true;
    over_ = true;
    if (inside_) { inside_ = false; leave(false); }
}

void Run::finish() {
    if (finished_) return;
    finished_ = true;
    report();
}

void start(std::unique_ptr<Run> run) {
    if (g_deferral) {
        g_deferral->run_ = std::move(run);
        g_deferral = nullptr;
        return;
    }
    std::unique_ptr<dottalk::dotscript::FunctionReader> functions;
    std::size_t seen = 0;
    while (const std::string* line = run->next()) {
        if (seen != run->iteration()) {
            seen = run->iteration();
            functions.reset();
            functions = std::make_unique<dottalk::dotscript::FunctionReader>(dottalk::dotscript::ReaderKind::Block);
        }
        run->execute(*line);
        run->after();
    }
    functions.reset();
    run->finish();
}

Deferral::Deferral() : outer_(g_deferral) { g_deferral = this; }
Deferral::~Deferral() { g_deferral = outer_; }
std::unique_ptr<Run> Deferral::take() { return std::move(run_); }

} // namespace dottalk::blocks
