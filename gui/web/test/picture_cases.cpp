// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: what include/cli/picture.hpp answers for many pictures, written as picture_cases.txt
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// The JavaScript port (gui/web/lib/picture.js) is compared with these answers. After a
// change to picture.hpp, from the repository root:
//   g++ -std=c++20 -Iinclude gui/web/test/picture_cases.cpp -o /tmp/picture_cases
//   /tmp/picture_cases > gui/web/test/picture_cases.txt
#include <iostream>
#include <string>

#include "cli/picture.hpp"

int main() {
    const std::string numbers[] = {"0", "0.00", "5", "-5", "7.5", "0.5", "-0.4", "0.05", "2.675", "-2.675", "1.005", "99.995",
                                   "999.99", "1234.5", "-1234.5", "1234567.891", "-1234567", "12345678901234.56", "    12.50", ".5", "5.", "+3", "abc", "-"};
    const std::string number_pictures[] = {"9", "99999999", "999,999,999.99", "999,999.99", "9.99", "999.9", ".99", "#,###", "***,***.99", "99-99", "(999)",
                                           "@Z 999.99", "@Z", "@$ 999,999.99", "@$ 9.99", "@B 99999.9", "@J 99999.9", "@I 99999.9", "@$Z 9,999.99", "@J", "@b", "@!", ""};
    const std::string texts[] = {"5035551234", "ab", "Ada Lovelace", "  pad  ", "20260406", "2026-04-06", "20260406 13:45:00", "2026040", "202604061", "x"};
    const std::string text_pictures[] = {"@R (999) 999-9999", "(999) 999-9999", "@!", "!!!", "XXXX", "@R 9999-99-99", "@R! AAA-NNN", "@J XXXXXXXXXXXXXXX", "@I XXXXXXXXXXXXXXX", "@B XXXXXXXXX", "9999.99", "@D", "@JD", "@D 99", ""};
    const auto line = [](const std::string& v, char type, const std::string& pic) {
        std::string shown;
        try { shown = cli::picture::apply_for_type(v, type, pic); } catch (const std::invalid_argument&) { shown = v; }   // as the port: the value as it is
        std::cout << v << '\t' << type << '\t' << pic << '\t' << shown << "|\n";
    };
    for (const auto& v : numbers) for (const auto& p : number_pictures) line(v, 'N', p);
    for (const auto& v : texts) for (const auto& p : text_pictures) line(v, 'C', p);
}
