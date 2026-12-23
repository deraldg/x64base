// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the usage-line reader (one contract usage line as words and blanks)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

#pragma once

#include <string>
#include <vector>

namespace cli::usageline {

// A usage line written in the contracts' own marks (the docopt ones):
//   WORD        typed as written; no lower-case letters
//   <name>      a blank to fill in; <A|B|C>, all literals, is a pick from a list
//   A|B         a pick between single words, never between longer phrases;
//               inside [ ] it must come last
//   [ ... ]     may be left out
//   ...         the blank or the [ ] before it may repeat
// Anything else makes the line unreadable, with the reason. It is never
// guessed at: a caller shows the text instead (DQ-0069, choice P-h).

struct Argument {
    std::string name;                   // the text between < and >, or "A|B"
    std::vector<std::string> choices;   // empty: any value
    bool required{true};                // false inside [ ]
    bool repeats{false};
};

struct Part {
    enum class Kind { Word, Argument, Optional };
    Kind kind{Kind::Word};
    std::string word;                   // Word
    std::size_t argument{0};            // Argument: index into Form::arguments
    std::vector<Part> parts;            // Optional
    bool repeats{false};                // Optional
};

struct Form {
    std::string line;
    bool readable{false};
    std::string why;                    // set when not readable
    std::vector<Part> parts;
    std::vector<Argument> arguments;    // in the order they appear
};

// `names` are the spellings the line may start with (the command and its
// aliases). Spaces, '_' and '-' do not count, so SETORDER and SET ORDER are one
// name. A line that starts with none of them is not a form of the command.
Form read_usage_line(const std::string& line, const std::vector<std::string>& names);

} // namespace cli::usageline
