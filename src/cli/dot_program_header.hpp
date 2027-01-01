// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: recognizing the first line that marks a .prg as a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: candidate

// The first line of a Dot program is `DOT <version>`, and may carry a && comment.
// Nothing comes before it, not even a blank line. Only a .prg can be a Dot program.
// Rules DL1 to DL3: docs/maintenance/lanes/dot_language/DOT_LANGUAGE_REFERENCE_V1.md
//
// No build includes Dot yet, so DO, RUN, TEST and --script refuse every marked
// file with DOT_NOT_AVAILABLE before its first line runs. Before this check they
// printed "Unknown command: DOT" and ran the other lines as DotScript.
#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

namespace dottalk::dotprogram {

inline bool is_header_line(std::string line)
{
    if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);   // UTF-8 byte order mark
    line.resize(std::min(line.size(), line.find("&&")));

    const auto upper = [&](std::size_t i) { return std::toupper(static_cast<unsigned char>(line[i])); };
    const auto space = [&](std::size_t i) { return std::isspace(static_cast<unsigned char>(line[i])) != 0; };
    if (line.size() < 5 || upper(0) != 'D' || upper(1) != 'O' || upper(2) != 'T' || !space(3)) return false;

    // Exactly one word, the version, follows DOT.
    std::size_t i = 3;
    while (i < line.size() && space(i)) ++i;
    if (i == line.size()) return false;
    while (i < line.size() && !space(i)) ++i;
    while (i < line.size() && space(i)) ++i;
    return i == line.size();
}

inline bool is_dot_program(const std::filesystem::path& file)
{
    std::string ext = file.extension().string();
    for (char& c : ext) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (ext != ".PRG") return false;

    std::ifstream in(file, std::ios::binary);
    std::string line;
    return in && std::getline(in, line) && is_header_line(std::move(line));
}

} // namespace dottalk::dotprogram
