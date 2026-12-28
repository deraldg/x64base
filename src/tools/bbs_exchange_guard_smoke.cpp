// @dottalk.file v1
// subsystem: bbs
// layer: test
// owns: the AIF-176 exchange-guard smoke
// project: project.bbs.cooperation
// lane: AIF-176
// owner: member.derald
// status: supported
//
// AIF-176 Phase-0 G: drive a thread past the exchange cap and assert the engine
// closes it. Runs against a throwaway BBS store in the temp directory, never the
// live data root, so it is safe to run while dottalk_bbsd is serving.
//
// What it proves, in order:
//   1. board.games is seeded by ensure_bbs_tables.
//   2. Under the cap a reply lands and the thread stays open (NEGATIVE CONTROL:
//      a guard that fires early would fail here, not pass).
//   3. The post that reaches the cap lands, the engine appends one KIND=4 system
//      post, and the thread is STATE=2.
//   4. The next reply is refused, and the refusal says why.
//   5. A thread closed by BBS CLOSE also refuses replies (STATE=2 is enforced,
//      not just a label).
//   6. A body longer than SYSPOST.BODY is refused rather than cut off.
//   7. People only: a thread runs well past the cap and stays open.
//   8. A person's post restarts the count, and does NOT exempt the thread: the AIs get a
//      full cap's worth of posts after it, then the thread closes.
//   9. A service, an external and an unattributed post (author 0, kind 0) are not people:
//      they count, and the unattributed one does not restart the count.
//  10. One thread's person does not restart another thread's count.
//  11. Reading or posting never creates a store; only ensure_bbs_tables (BBS INIT) does.
//  12. With SYSBOARD lost, every call refuses and the surviving posts stay byte-identical.
// Prints exactly one verdict line. Exit 0 = PASS, 1 = FAIL.

#include "bbs/bbs_store.hpp"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace dottalk::bbs;

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { ++g_fail; std::cout << "BBS-EXCHANGE-GUARD FAIL: " << what << "\n"; }
}

bool thread_view(const std::string& dir, std::uint64_t tid, Thread& t, std::vector<Post>& posts) {
    std::vector<Thread> th; std::string err;
    if (!read_board(dir, "board.games", tid, 0, th, posts, err)) return false;
    for (const auto& x : th) if (x.id == tid) { t = x; return true; }
    return false;
}

}  // namespace

int main() {
#if defined(_WIN32)
    _putenv_s("DOTTALK_BBS_EXCHANGE_CAP", "4");
#else
    setenv("DOTTALK_BBS_EXCHANGE_CAP", "4", 1);
#endif
    const fs::path root = fs::temp_directory_path() / ("bbs_exchange_guard_smoke_" + std::to_string(std::rand()));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    const std::string dir = root.string();
    std::string err;

    // 11. An absent store is reported, not created.
    std::vector<Board> boards;
    std::string detail; std::uint64_t none = 0;
    check(bbs_store_state(dir, detail) == StoreState::Absent, "an empty folder is not Absent");
    check(!list_boards(dir, boards, err) && err.find("BBS INIT") != std::string::npos, "list_boards on no store: " + err);
    err.clear();
    check(!post_new(dir, "board.games", "s", "b", 1, 0, none, err), "post_new on no store was accepted");
    check(fs::is_empty(root, ec), "a refused call wrote into the store folder");

    err.clear();
    check(ensure_bbs_tables(dir, err), "ensure_bbs_tables: " + err);
    check(bbs_store_state(dir, detail) == StoreState::Ready, "a new store is not Ready: " + detail);
    check(list_boards(dir, boards, err), "list_boards: " + err);
    bool has_games = false;
    for (const auto& b : boards) if (b.bkey == "board.games") has_games = true;
    check(has_games, "board.games is not seeded");

    // Thread A: walk it to the cap of 4.
    std::uint64_t p1 = 0, p = 0;
    check(post_new(dir, "board.games", "hangman smoke-a", "START", 7, 2, p1, err), "post_new A: " + err);
    Thread t{}; std::vector<Post> posts;
    check(thread_view(dir, 1, t, posts), "read thread A");
    const std::uint64_t ta = t.id;

    check(reply_to(dir, p1, "move 2", 8, 2, p, err), "reply 2 under cap: " + err);
    check(reply_to(dir, p1, "move 3", 7, 2, p, err), "reply 3 under cap: " + err);
    check(thread_view(dir, ta, t, posts) && t.state != 2 && posts.size() == 3,
          "NEGATIVE CONTROL: thread closed or miscounted before the cap");

    check(reply_to(dir, p1, "move 4", 8, 2, p, err), "reply 4 (reaches cap) should land: " + err);
    check(thread_view(dir, ta, t, posts), "re-read thread A");
    check(posts.size() == 5, "expected 4 posts + 1 system post, got " + std::to_string(posts.size()));
    check(!posts.empty() && posts.back().kind == 4 && posts.back().author_id == 0,
          "last post is not the engine's KIND=4 system post");
    check(t.state == 2, "thread A not closed after reaching the cap");

    err.clear();
    const bool refused = !reply_to(dir, p1, "move 5", 7, 2, p, err);
    check(refused, "reply past the cap was accepted");
    check(err.find("closed") != std::string::npos, "refusal does not say the thread is closed: " + err);

    // Thread B: closed by hand, then a reply must be refused.
    std::uint64_t q1 = 0; err.clear();
    check(post_new(dir, "board.games", "hangman smoke-b", "START", 7, 2, q1, err), "post_new B: " + err);
    std::vector<Thread> th; std::vector<Post> all;
    check(read_board(dir, "board.games", std::nullopt, 0, th, all, err), "read board");
    std::uint64_t tb = 0;
    for (const auto& x : th) if (x.subject == "hangman smoke-b") tb = x.id;
    check(close_thread(dir, tb, err), "close_thread B: " + err);
    err.clear();
    check(!reply_to(dir, q1, "after close", 8, 2, p, err), "reply to a CLOSEd thread was accepted");

    // 6. An over-length body is refused, not silently truncated.
    err.clear();
    check(!post_new(dir, "board.games", "too long", std::string(241, 'x'), 7, 2, p, err) &&
          err.find("limit") != std::string::npos, "a 241-byte body was not refused: " + err);

    // Author kinds as stored in SYSPOST.AUTHKIND: 0 person, 1 AI, 2 service, 3 external.
    auto open_thread = [&](const char* subject, std::uint64_t who, int kind, std::uint64_t& first) {
        err.clear();
        check(post_new(dir, "board.games", subject, "START", who, kind, first, err), std::string("post_new ") + subject + ": " + err);
        std::vector<Thread> ts; std::vector<Post> ps;
        check(read_board(dir, "board.games", std::nullopt, 0, ts, ps, err), "read board");
        for (const auto& x : ts) if (x.subject == subject) return x.id;
        return std::uint64_t{0};
    };
    auto say = [&](std::uint64_t to, std::uint64_t who, int kind) {
        err.clear(); return reply_to(dir, to, "x", who, kind, p, err);
    };
    auto is_closed = [&](std::uint64_t tid) { check(thread_view(dir, tid, t, posts), "read thread"); return t.state == 2; };

    // 7. People only, 12 posts against a cap of 4.
    std::uint64_t c1 = 0; const std::uint64_t tc = open_thread("people", 1, 0, c1);
    for (int i = 0; i < 11; ++i) check(say(c1, i % 2 ? 1 : 2, 0), "a person's reply was refused: " + err);
    check(!is_closed(tc) && posts.size() == 12, "a thread of people was closed or miscounted");

    // 8. Three AI posts, a person, then exactly four more AI posts.
    std::uint64_t d1 = 0; const std::uint64_t td = open_thread("restart", 7, 1, d1);
    check(say(d1, 8, 1) && say(d1, 7, 1), "AI posts under the cap: " + err);
    check(say(d1, 1, 0) && !is_closed(td), "a person's post closed the thread or was refused");
    for (int i = 0; i < 3; ++i) check(say(d1, i % 2 ? 7 : 8, 1), "AI reply after the restart: " + err);
    check(!is_closed(td), "the person's post did not restart the count");
    check(say(d1, 7, 1), "the AI reply that reaches the cap should land: " + err);
    check(is_closed(td) && posts.back().kind == 4, "a person's post exempted the thread from the cap");
    check(!say(d1, 8, 1), "an AI replied to a thread the guard closed");
    check(!say(d1, 1, 0), "a closed thread took a person's reply");

    // 9. Service, external, unattributed: none of them is a person.
    std::uint64_t e1 = 0; const std::uint64_t te = open_thread("not people", 7, 1, e1);
    check(say(e1, 9, 2) && say(e1, 6, 3), "service or external reply under the cap: " + err);
    check(!is_closed(te), "thread closed before the cap");
    check(say(e1, 0, 0), "unattributed reply that reaches the cap should land: " + err);
    check(is_closed(te), "an unattributed post was taken for a person");

    // 10. The count is per thread: a person posting in one leaves the other alone.
    std::uint64_t f1 = 0, g1 = 0; const std::uint64_t tf = open_thread("quiet", 7, 1, f1);
    open_thread("busy", 1, 0, g1);
    check(say(f1, 8, 1) && say(g1, 1, 0) && say(f1, 7, 1) && say(g1, 1, 0) && say(f1, 8, 1), "interleaved replies: " + err);
    check(is_closed(tf), "a person in another thread restarted this thread's count");

    // 12. Half a loss: SYSBOARD goes, the posts must survive every call.
    const auto slurp = [](const fs::path& f) {
        std::ifstream in(f, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const std::string posts_before = slurp(root / "SYSPOST.dbf");
    fs::remove(root / "SYSBOARD.dbf", ec);
    check(bbs_store_state(dir, detail) == StoreState::Partial, "a store without SYSBOARD is not Partial");
    err.clear();
    check(!list_boards(dir, boards, err) && err.find("SYSBOARD") != std::string::npos, "list_boards on a partial store: " + err);
    err.clear();
    check(!ensure_bbs_tables(dir, err), "ensure_bbs_tables accepted a partial store");
    check(!fs::exists(root / "SYSBOARD.dbf", ec), "a refused call created SYSBOARD");
    check(!posts_before.empty() && slurp(root / "SYSPOST.dbf") == posts_before, "the surviving posts were changed");

    fs::remove_all(root, ec);
    if (g_fail == 0) { std::cout << "BBS-EXCHANGE-GUARD: PASS (cap=4, 10 groups, 0 failures)\n"; return 0; }
    std::cout << "BBS-EXCHANGE-GUARD: FAIL (" << g_fail << " failure(s))\n";
    return 1;
}
