// @dottalk.file v1
// subsystem: bbs
// layer: test
// owns: the BBS READ view test (THREAD title filter, author names)
// project: project.x64base.runtime
// lane: AIF-052
// owner: member.derald
// status: supported
//
// BBS READ text view against a THROWAWAY store in the temp directory -- never
// data/metadata/bbs, so it is safe while dottalk_bbsd is serving the real boards.
//
// What it proves:
//   1. READ <board> THREAD <id> prints that thread's title line and no other
//      thread's, and the header says "showing 1 of <n> threads" (it used to list
//      every title).
//   2. Without THREAD the full title index still prints (NEGATIVE CONTROL: a
//      filter that dropped titles unconditionally would fail here).
//   3. Every post line names its author: "#<id> (thr <t>) <member.key>: <body>",
//      resolved through find_member_by_id over an identity store.
//   4. An author id the store does not know prints member#<id>.
//   5. Author zero keeps [unattributed history] and prints no name.
// Exit 0 = PASS, 1 = FAIL.

#include "bbs/bbs_read_view.hpp"
#include "bbs/bbs_store.hpp"
#include "identity/identity_bootstrap.hpp"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace dottalk::bbs;

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { ++g_fail; std::cout << "BBS-READ-VIEW FAIL: " << what << "\n"; }
}
bool any_contains(const std::vector<std::string>& lines, const std::string& s) {
    for (const auto& l : lines) if (l.find(s) != std::string::npos) return true;
    return false;
}
void dump(const std::vector<std::string>& lines) {
    for (const auto& l : lines) std::cout << "  | " << l << "\n";
}

}  // namespace

int main() {
    const fs::path root = fs::temp_directory_path() /
        ("bbs_read_view_test_" + std::to_string(std::rand()) + "_" + std::to_string(std::rand()));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    const std::string dir = root.string();
    const std::string board = "board.worklog";
    std::string err;

    // Identity store with two members; id 99 is deliberately absent.
    dottalk::identity::InMemoryIdentityStore ids;
    dottalk::identity::TeamMember a; a.id = dottalk::identity::TeamMemberId{7};  a.key = "member.ai.codex.local";
    dottalk::identity::TeamMember b; b.id = dottalk::identity::TeamMemberId{8};  b.key = "member.ai.claude.cowork";
    ids.members.push_back(a);
    ids.members.push_back(b);
    const AuthorNameFn author_name = [&ids](std::uint64_t id) -> std::string {
        const auto* m = dottalk::identity::find_member_by_id(ids, id);
        return m ? m->key : std::string{};
    };

    check(ensure_bbs_tables(dir, err), "ensure_bbs_tables: " + err);
    std::uint64_t p1 = 0, p2 = 0, p3 = 0, p4 = 0, p5 = 0;
    check(post_new(dir, board, "first subject", "opening one", 7, 2, p1, err), "post_new 1: " + err);
    check(post_new(dir, board, "second subject", "opening two", 8, 2, p2, err), "post_new 2: " + err);
    check(post_new(dir, board, "third subject", "opening three", 7, 2, p3, err), "post_new 3: " + err);
    check(reply_to(dir, p2, "ACK from codex", 7, 2, p4, err), "reply 1: " + err);
    check(reply_to(dir, p2, "stranger reply", 99, 2, p5, err), "reply 2 (unknown id): " + err);

    // Find thread two's id from the store rather than assuming numbering.
    std::vector<Thread> th; std::vector<Post> po;
    check(read_board(dir, board, std::nullopt, 0, th, po, err), "read_board all: " + err);
    std::uint64_t t2 = 0;
    for (const auto& t : th) if (t.subject == "second subject") t2 = t.id;
    check(t2 != 0, "thread 'second subject' not found");

    // 2. Unfiltered: every title prints (negative control).
    const auto all = format_read_lines(board, th, po, std::nullopt, author_name);
    check(all.size() > 0 && all[0] == "BOARD " + board + "  threads=3  posts=5", "unfiltered header is not 'threads=3  posts=5'");
    check(any_contains(all, "] first subject") && any_contains(all, "] second subject") &&
          any_contains(all, "] third subject"), "NEGATIVE CONTROL: unfiltered READ lost a thread title");

    // 1. THREAD filter: only thread two's title.
    std::vector<Thread> th2; std::vector<Post> po2;
    check(read_board(dir, board, t2, 0, th2, po2, err), "read_board thread: " + err);
    const auto one = format_read_lines(board, th2, po2, t2, author_name);
    check(!one.empty() && one[0] == "BOARD " + board + "  showing 1 of 3 threads  posts=3",
          "THREAD header is not 'showing 1 of 3 threads  posts=3': " + (one.empty() ? std::string{} : one[0]));
    check(any_contains(one, "[thread " + std::to_string(t2) + "] second subject"), "THREAD view lost its own title");
    check(!any_contains(one, "first subject") && !any_contains(one, "third subject"),
          "THREAD view printed another thread's title");

    // 3. Author names on post lines.
    check(any_contains(one, ") member.ai.claude.cowork: opening two"), "opening post does not name its author");
    check(any_contains(one, ") member.ai.codex.local: ACK from codex"), "reply does not name its author");
    // 4. Unknown id.
    check(any_contains(one, ") member#99: stranger reply"), "unknown author id is not member#99");

    // 5. Author zero: tag kept, no name.
    Post zero{}; zero.id = 500; zero.thread_id = t2; zero.author_id = 0; zero.body = "old row";
    check(read_author_label(zero, author_name).empty(), "author 0 produced a name");
    const auto z = format_read_lines(board, {}, {zero}, std::nullopt, author_name);
    check(z.size() == 2 && z[1] == "    #500 (thr " + std::to_string(t2) + ") old row  [unattributed history]",
          "author-0 line changed shape");
    Post sys = zero; sys.kind = 4; sys.body = "guard";
    const auto s = format_read_lines(board, {}, {sys}, std::nullopt, author_name);
    check(s.size() == 2 && s[1].find(") guard  [system]") != std::string::npos, "KIND=4 line lost [system] or gained a name");

    if (g_fail) { std::cout << "THREAD view:\n"; dump(one); }
    fs::remove_all(root, ec);
    if (g_fail == 0) { std::cout << "BBS-READ-VIEW: PASS (5 groups, 0 failures)\n"; return 0; }
    std::cout << "BBS-READ-VIEW: FAIL (" << g_fail << " failure(s))\n";
    return 1;
}
