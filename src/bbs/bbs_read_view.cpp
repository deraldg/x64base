// @dottalk.file v1
// subsystem: bbs
// layer: view
// owns: the BBS READ text view (CLI)
// project: project.x64base.runtime
// lane: AIF-052
// owner: member.derald
// status: supported

#include "bbs/bbs_read_view.hpp"

namespace dottalk::bbs {

std::string read_author_label(const Post& p, const AuthorNameFn& author_name) {
    if (p.kind == 4 || p.author_id == 0) return {};
    std::string name = author_name ? author_name(p.author_id) : std::string{};
    if (name.empty()) name = "member#" + std::to_string(p.author_id);
    return name;
}

std::vector<std::string> format_read_lines(const std::string& board_key,
                                           const std::vector<Thread>& threads,
                                           const std::vector<Post>& posts,
                                           std::optional<std::uint64_t> thread_filter,
                                           const AuthorNameFn& author_name) {
    // read_board filters POSTS by thread but returns every thread on the board; the
    // title index is narrowed here so THREAD <id> shows one title, not the board's.
    std::vector<const Thread*> shown;
    for (const auto& t : threads)
        if (!thread_filter || t.id == *thread_filter) shown.push_back(&t);

    std::vector<std::string> out;
    // THREAD <id> says how much of the board it is showing (owner ruling 2026-12-08: a bare
    // threads=1 read as "the board has one thread"); without THREAD the header is unchanged.
    const std::string count = thread_filter
        ? "showing " + std::to_string(shown.size()) + " of " + std::to_string(threads.size()) + " threads"
        : "threads=" + std::to_string(threads.size());
    out.push_back("BOARD " + board_key + "  " + count + "  posts=" + std::to_string(posts.size()));
    for (const Thread* t : shown)
        out.push_back("  [thread " + std::to_string(t->id) + "] " + t->subject + (t->state == 2 ? "  (closed)" : ""));
    for (const auto& p : posts) {
        // AIF-075: quarantine-as-history. Author zero is a pre-fix unattributed record (a real
        // authored post can no longer be written with author 0), so label it and never present it
        // as authenticated. Non-destructive: the row is untouched.
        // AIF-176: KIND=4 is the engine's own exchange-guard post, author 0 by design.
        const std::string tag = (p.kind == 4) ? "  [system]"
                              : (p.author_id == 0) ? "  [unattributed history]" : "";
        const std::string who = read_author_label(p, author_name);
        out.push_back("    #" + std::to_string(p.id) + " (thr " + std::to_string(p.thread_id) + ") " +
                      (who.empty() ? "" : who + ": ") + p.body + tag);
    }
    return out;
}

} // namespace dottalk::bbs
