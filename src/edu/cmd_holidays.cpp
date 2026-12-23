// @dottalk.file v1
// subsystem: edu
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// cmd_holidays.cpp
// Retro ASCII holiday screens for the DotTalk++ terminal, one table of screens
// behind three commands: HOLIDAYS, CHRISTMAS and HANUKKAH.
//
// To add a holiday: add one row to kHolidays below. The list, HOLIDAYS ALL and
// the name lookup all read that table; nothing else needs a change.
//
// Art is fixed, not random: reproducible and safe for startup banners. It is
// plain ASCII, at most 60 columns wide. Coloring is by segment, so the visible
// width and the raw output width stay sane.

// @dottalk.usage v1
// owner: EDU|HOLIDAYS
// command: HOLIDAYS
// category: education-demo
// status: supported
// noargs: report-holiday-list
// effect: report
// mutates: none
// usage-access: HOLIDAYS USAGE
// summary:
//   List the retro colored ASCII holiday screens, or show one or all of them.
//
// usage:
//   HOLIDAYS USAGE
//   HOLIDAYS
//   HOLIDAYS LIST
//   HOLIDAYS ALL
//   HOLIDAYS <name>
//
// examples:
//   HOLIDAYS
//   HOLIDAYS THANKSGIVING
//   HOLIDAYS NEW YEAR
//   HOLIDAYS ALL
//
// notes:
//   HOLIDAYS with no arguments lists every screen with its date.
//   Names ignore case, spaces, apostrophes and periods, and the word DAY is optional.
//   An unknown name draws nothing and points to HOLIDAYS LIST.
//   CHRISTMAS and HANUKKAH are also commands of their own.
//
// risk:
//   mutates_table_data: no
//

// @dottalk.usage v1
// owner: EDU|CHRISTMAS
// command: CHRISTMAS
// category: education-demo
// status: supported
// noargs: report-tree
// effect: report
// mutates: none
// usage-access: CHRISTMAS USAGE
// summary:
//   Print the retro colored ASCII Christmas tree demo.
//
// usage:
//   CHRISTMAS USAGE
//   CHRISTMAS
//
// examples:
//   CHRISTMAS
//
// notes:
//   CHRISTMAS USAGE/HELP/? prints usage before emitting the tree.
//   Non-usage arguments are ignored to preserve prior demo behavior.
//
// risk:
//   mutates_table_data: no
//

// @dottalk.usage v1
// owner: EDU|HANUKKAH
// command: HANUKKAH
// category: education-demo
// status: supported
// noargs: report-hanukkah
// effect: report
// mutates: none
// usage-access: HANUKKAH USAGE
// summary:
//   Print the retro colored ASCII Hanukkah menorah with its nine lit candles.
//
// usage:
//   HANUKKAH USAGE
//   HANUKKAH
//
// examples:
//   HANUKKAH
//
// notes:
//   HANUKKAH USAGE/HELP/? prints usage before emitting the art.
//   Non-usage arguments are ignored to preserve demo behavior.
//
// risk:
//   mutates_table_data: no
//

#include <cctype>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

#include "xbase.hpp"        // defines xbase::DbArea

namespace {

struct Holiday {
    const char* name;     // canonical name, as HOLIDAYS LIST prints it
    const char* aliases;  // other accepted keys, already normalized, space separated
    const char* title;
    const char* date;
    // Pairs of <glyph><color>. Colors: r g y b m c w, upper case = bright.
    // A glyph that is not listed prints in the terminal's own color.
    const char* palette;
    const char* art;      // starts with a newline, which is skipped
};

// Calendar order. "date" is the usual United States observance.
const Holiday kHolidays[] = {
    {"NEWYEAR", "NEWYEARS NEWYEARSEVE", "New Year's Day", "January 1",
     "*Y.y'yoC\\c/c|w-w_w(w)w~C",
     R"ART(
        .  *  .                       '  *  '
      *  \ | /  *       . * .       *  \ | /  *
     . -- (*) -- .     * \|/ *     . -- (*) -- .
      *  / | \  *      -- * --      *  / | \  *
        '  *  '        * /|\ *        .  *  .
                        ' * '
               \~~~~~/         \~~~~~/
                \ o /           \ o /
                 \o/             \o/
                  |               |
                 _|_             _|_
)ART"},

    {"MLK", "MARTINLUTHERKING MARTINLUTHERKINGJR KING", "Martin Luther King Jr. Day",
     "third Monday in January",
     "_W|W/W\\WoYPCECACCCJCUCSCTCICFCRCDCOCMC",
     R"ART(
                          /\
                         |  |
                         |  |
                         |  |
                         |  |
      _________         _|__|_         _________
     |  PEACE  |      ___________     | JUSTICE |
     |_________|     |  FREEDOM  |    |_________|
          |          |___________|         |
       o  |  o             |            o  |  o
      /|\ | /|\         o  |  o        /|\ | /|\
      / \ | / \        /|\ | /|\       / \ | / \
                       / \ | / \
)ART"},

    {"VALENTINE", "VALENTINES STVALENTINE STVALENTINES", "Valentine's Day", "February 14",
     "*R-y>y<y=y",
     R"ART(
             ******       ******
           **********   **********
         ************* *************
        *****************************
        *****************************
     >>--***************************------->
          *************************
            *********************
              *****************
                *************
                  *********
                    *****
                      *
)ART"},

    {"PRESIDENTS", "PRESIDENT WASHINGTON WASHINGTONSBIRTHDAY", "Presidents' Day",
     "third Monday in February",
     "_W/W\\W|W=W#w.W*B",
     R"ART(
          *  *  *  *  *  *  *  *  *  *  *
                       ___
                    __/   \__
                 __/         \__
              __/_______________\__
             |=====================|
              || | || | || | || | ||
              || | || | || | || | ||
              || | || | || | || | ||
             _||_|_||_|_||_|_||_|_||_
            |========================|
           |==========================|
)ART"},

    {"STPATRICK", "STPATRICKS SAINTPATRICK SAINTPATRICKS STPATTY STPATTYS", "St. Patrick's Day",
     "March 17",
     "@G\\g/g|g",
     R"ART(
                 @@@@   @@@@
                @@@@@@ @@@@@@
                @@@@@@@@@@@@@
                 @@@@@@@@@@@
            @@@@   @@@@@@@   @@@@
           @@@@@@@  @@@@@  @@@@@@@
           @@@@@@@@@@@|@@@@@@@@@@@
            @@@@@@@@@@|@@@@@@@@@@
            @@@@@@@   |   @@@@@@@
             @@@@@    /    @@@@@
                     /
                    /
)ART"},

    {"EASTER", "", "Easter", "a Sunday in March or April",
     "(W)W\\W/W.W-W'W\"W_yoM=m:C~Y#g",
     R"ART(
            (\_/)
            ( . .)            .-"-.
           o(")(")          .'=====`.
           .-"-.           /~~~~~~~~~\
         .'~ ~ ~`.        | : : : : : |
        /=========\       |===========|
       | o  o  o  o|      | o  o  o  o|
       |~~~~~~~~~~~|       \~~~~~~~~~/
        \ : : : : /         `.=====.'
      ###`.=====.'############`---'######
)ART"},

    {"MOTHERS", "MOTHER", "Mother's Day", "second Sunday in May",
     "@R*Y|g\\g/g~G#c_c=C",
     R"ART(
               @@@     @@@     @@@
              @@*@@   @@*@@   @@*@@
               @@@     @@@     @@@
                \   ~~  |  ~~   /
              ~~ \   ~~ | ~~   / ~~
               ~~ \    ~|~    / ~~
                   \    |    /
                  __\___|___/__
                  \###########/
                   \=========/
                    \#######/
                     \_____/
)ART"},

    {"MEMORIAL", "DECORATION", "Memorial Day", "last Monday in May",
     "*W#B=R-w|w_w\"g@R+Woy",
     R"ART(
              o
              |
              |
              |#*#*#*#===============
              |*#*#*#*---------------
              |#*#*#*#===============
              |----------------------
              |======================
              |
              |      ___       ___       ___
              |     | + |     | + |     | + |
              |     |   |     |   |     |   |
      """""""""""@"""""""""@"""""""""@"""""""""
)ART"},

    {"JUNETEENTH", "FREEDOM", "Juneteenth", "June 19",
     "#b=r*W\\W/W|W-W",
     R"ART(
           #####################################
           #####################################
           ################# | #################
           ############## \  |  / ##############
           =============   \ | /   =============
           ============ ---  *  --- ============
           =============   / | \   =============
           ============== /  |  \ ==============
           ================= | =================
           =====================================
           =====================================
)ART"},

    {"FATHERS", "FATHER", "Father's Day", "third Sunday in June",
     "#b/B\\B|B=y_w-w",
     R"ART(
              ________         ________
              \       \_______/       /
               \       \     /       /
                \   ____\###/____   /
                 \_/    /###\    \_/
                        \###/
                        /===\
                       /#####\
                      /=======\
                     /#########\
                      \=======/
                       \#####/
                         \#/
)ART"},

    {"INDEPENDENCE", "JULY4 JULY4TH 4THOFJULY FOURTHOFJULY FOURTH 4TH", "Independence Day", "July 4",
     "*W#B=R-w|w_woY'R.Y\\C/C",
     R"ART(
         . ' .          \ | /          . ' .
       '   o   '       -- o --       '   o   '
         . ' .          / | \          . ' .

              o
              |#*#*#*#*===================
              |*#*#*#*#-------------------
              |#*#*#*#*===================
              |*#*#*#*#-------------------
              |===========================
              |---------------------------
              |===========================
              |
              |
)ART"},

    {"LABOR", "LABOUR", "Labor Day", "first Monday in September",
     "#w[w]w|y_w=y/w\\w*Y",
     R"ART(
            ________________
           |################|__
           |################|  \
           |################|__/
                 | == |            __       __
                 | == |           /##\     /##\
                 | == |           \###\___/###/
                 | == |            \_########/
                 | == |              |######|
                 | == |              |######|
                 | == |              |######|
                 |____|              |______|
)ART"},

    {"COLUMBUS", "INDIGENOUS INDIGENOUSPEOPLE INDIGENOUSPEOPLES",
     "Columbus / Indigenous Peoples' Day", "second Monday in October",
     "NRSwEwWw*Y/y\\y|y-y.c'c~B",
     R"ART(
                          N
                          |
                   . '   /|\   ' .
                 '      / | \      '
               .     \ /  |  \ /     .
              '       X   |   X       '
          W ---------<----*---->--------- E
              .       X   |   X       .
               '     / \  |  / \     '
                 .      \ | /      .
                   ' .   \|/   . '
                          |
                          S
)ART"},

    {"HALLOWEEN", "", "Halloween", "October 31",
     "@y^Y|gvY\\m/m_m",
     R"ART(
      /\^.^/\                          /\^.^/\
                        ||
             /\^.^/\    ||
                 @@@@@@@@@@@@@@@@
              @@@@@@@@@@@@@@@@@@@@@@
            @@@@@  ^  @@@@@@  ^  @@@@@
           @@@@@  ^^^  @@@@  ^^^  @@@@@
           @@@@@@@@@@@@ ^^ @@@@@@@@@@@@
           @@@@ v @@ v @@@@ v @@ v @@@@
            @@@@ vvvvvvvvvvvvvvvv @@@@
              @@@@@@ vv @@ vv @@@@@@
                 @@@@@@@@@@@@@@@@
)ART"},

    {"VETERANS", "VETERAN ARMISTICE", "Veterans Day", "November 11",
     "=R|W#B*Y_y",
     R"ART(
                     |==|####|==|
                     |==|####|==|
                     |==|####|==|
                      \=|####|=/
                       \|####|/
                          __
                          **
                         ****
                 ********************
                   ****************
                      **********
                     ****    ****
                    **          **
)ART"},

    {"THANKSGIVING", "TURKEY", "Thanksgiving", "fourth Thursday in November",
     "#r@yoW>YvR(w)w=y_y|y\"g",
     R"ART(
                    #  @  #  @  #
                 @ ### @ ### @ ### @
               # @@ ### @@@@@ ### @@ #
              ### @@@ ## @@@ ## @@@ ###
             @ ### @@@   ___   @@@ ### @
            @@@ ### @@  (o o)  @@ ### @@@
             # @@ ###   ( > )   ### @@ #
              ## @@@   (  v  )   @@@ ##
               ## @@  (       )  @@ ##
                 ##  (         )  ##
                      (_______)
                        |   |
           """"""""""""=|="=|="""""""""""""
)ART"},

    {"HANUKKAH", "CHANUKAH HANUKAH CHANUKKAH MENORAH", "Hanukkah",
     "eight nights in November or December",
     "*YIB#C|y\\y/y_y=yNWGW",
     R"ART(
                    *
                    I
    *   *   *   *   I   *   *   *   *
    I   I   I   I   I   I   I   I   I
    I   I   I   I   I   I   I   I   I        ||
    I   I   I   I   I   I   I   I   I      __||__
    =   =   =   =   =   =   =   =   =     |##|##|
    |   |   |   \___|___/   |   |   |     |N#|#G|
    |   |   \_______|_______/   |   |     |##|##|
    |   \___________|___________/   |      \#|#/
    \_______________|_______________/       \|/
                    |
                 ___|___
                /_______\
)ART"},

    {"CHRISTMAS", "XMAS", "Christmas", "December 25",
     "^g*yor+y#c|w",
     R"ART(
         *
         ^
        ^o^
       ^^#^^
      ^^^*^^^
     ^^+^^^^^^
    ^^^^^o^^^^^
   ^^^#^^^^^+^^^
  ^^o^^^^*^^^^^^^
 ^^^^^+^^^^^^o^^^^
^^^^#^^^^o^^^^+^^^^
         |||
         |||
)ART"},

    {"KWANZAA", "KINARA", "Kwanzaa", "December 26 to January 1",
     "*YRRKwGG_y|y/y\\y=y",
     R"ART(
      *    *    *    *    *    *    *
      R    R    R    K    G    G    G
      R    R    R    K    G    G    G
      R    R    R    K    G    G    G
     |=|  |=|  |=|  |=|  |=|  |=|  |=|
     |_|__|_|__|_|__|_|__|_|__|_|__|_|
      \_____________________________/
         \_______________________/
            |                 |
           /_\               /_\
)ART"},
};

const char* ansiFor(char color)
{
    switch (color) {
    case 'r': return "\033[31m";
    case 'g': return "\033[32m";
    case 'y': return "\033[33m";
    case 'b': return "\033[34m";
    case 'm': return "\033[35m";
    case 'c': return "\033[36m";
    case 'w': return "\033[37m";
    case 'R': return "\033[91m";
    case 'G': return "\033[92m";
    case 'Y': return "\033[93m";
    case 'B': return "\033[94m";
    case 'M': return "\033[95m";
    case 'C': return "\033[96m";
    case 'W': return "\033[97m";
    default:  return "\033[0m";
    }
}

char colorOf(char glyph, const char* palette)
{
    for (const char* p = palette; p[0] && p[1]; p += 2) {
        if (p[0] == glyph) return p[1];
    }
    return '\0';
}

void printArt(const Holiday& h)
{
    char active = '\0';
    for (const char* p = h.art + 1; *p; ++p) {
        if (*p == '\n') {
            std::cout << ansiFor('\0') << '\n';
            active = '\0';
            continue;
        }
        // A blank has no visible color, so it never ends a segment.
        if (*p != ' ') {
            const char want = colorOf(*p, h.palette);
            if (want != active) {
                std::cout << ansiFor(want);
                active = want;
            }
        }
        std::cout << *p;
    }
}

// "St. Patrick's Day" -> STPATRICKS, "new year" -> NEWYEAR
std::string normalizeName(const std::string& raw)
{
    std::string s;
    for (char ch : raw) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u)) s += static_cast<char>(std::toupper(u));
    }
    if (s.size() > 3 && s.compare(s.size() - 3, 3, "DAY") == 0) s.resize(s.size() - 3);
    return s;
}

const Holiday* findHoliday(const std::string& key)
{
    if (key.empty()) return nullptr;
    for (const Holiday& h : kHolidays) {
        if (key == h.name) return &h;
        std::istringstream aliases(h.aliases);
        for (std::string a; aliases >> a;) {
            if (key == a) return &h;
        }
    }
    return nullptr;
}

void printScreen(const Holiday& h)
{
    std::cout << '\n';
    printArt(h);
    std::cout << "\n  " << h.title << " -- " << h.date << "\n";
}

void printList()
{
    std::cout << "Holiday screens (HOLIDAYS <name>, or HOLIDAYS ALL):\n";
    for (const Holiday& h : kHolidays) {
        std::cout << "  " << std::left << std::setw(14) << h.name
                  << h.title << " -- " << h.date << "\n";
    }
}

bool isUsageWord(const std::string& raw)
{
    return raw == "?" || normalizeName(raw) == "USAGE" || normalizeName(raw) == "HELP";
}

// CHRISTMAS and HANUKKAH: usage on request, otherwise just the art.
void runSingle(const char* name, const char* what, std::istringstream& in)
{
    std::string tok;
    if (in >> tok && isUsageWord(tok)) {
        std::cout
            << "Usage:\n"
            << "  " << name << " USAGE\n"
            << "  " << name << "\n"
            << "Examples:\n"
            << "  " << name << "\n"
            << "Notes:\n"
            << "  - " << name << " USAGE does not print the " << what << ".\n"
            << "  - HOLIDAYS lists the other holiday screens.\n";
        return;
    }
    if (const Holiday* h = findHoliday(name)) printArt(*h);
}

void printHolidaysUsage()
{
    std::cout
        << "Usage:\n"
        << "  HOLIDAYS USAGE\n"
        << "  HOLIDAYS\n"
        << "  HOLIDAYS LIST\n"
        << "  HOLIDAYS ALL\n"
        << "  HOLIDAYS <name>\n"
        << "Examples:\n"
        << "  HOLIDAYS THANKSGIVING\n"
        << "  HOLIDAYS NEW YEAR\n"
        << "Notes:\n"
        << "  - HOLIDAYS with no arguments lists every screen with its date.\n"
        << "  - CHRISTMAS and HANUKKAH are also commands of their own.\n";
}

} // namespace

void cmd_HOLIDAYS(xbase::DbArea&, std::istringstream& in)
{
    std::string arg;
    std::getline(in >> std::ws, arg);
    while (!arg.empty() && std::isspace(static_cast<unsigned char>(arg.back()))) arg.pop_back();

    const std::string key = normalizeName(arg);
    if (arg.empty() || key == "LIST") {
        printList();
    } else if (isUsageWord(arg)) {
        printHolidaysUsage();
    } else if (key == "ALL") {
        for (const Holiday& h : kHolidays) printScreen(h);
    } else if (const Holiday* h = findHoliday(key)) {
        printScreen(*h);
    } else {
        std::cout << "HOLIDAYS: no screen named '" << arg << "'. HOLIDAYS LIST shows the names.\n";
    }
}

void edu_CHRISTMAS(xbase::DbArea&, std::istringstream& in)
{
    runSingle("CHRISTMAS", "tree", in);
}

void edu_HANUKKAH(xbase::DbArea&, std::istringstream& in)
{
    runSingle("HANUKKAH", "menorah", in);
}
