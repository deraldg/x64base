// @dottalk.file v1
// subsystem: bbs
// layer: header
// owns: the BBS READ text view (CLI)
// project: project.x64base.runtime
// lane: AIF-052
// owner: member.derald
// status: supported

#pragma once
// include/bbs/bbs_read_view.hpp
// The lines BBS READ prints, as a pure function of what read_board returned, so the
// view can be tested against a throwaway store without the CLI or the identity store.
//
//   BOARD <board>  threads=<n>  posts=<m>
//     [thread <id>] <subject>[  (closed)]
//       #<id> (thr <t>) <author>: <body>
//       #<id> (thr <t>) <body>  [unattributed history]     (author 0)
//       #<id> (thr <t>) <body>  [system]                   (KIND=4 engine guard post)
//
// With THREAD <id>, only that thread's title line is printed and the header reads
//   BOARD <board>  showing <shown> of <total> threads  posts=<m>
// (shown is 1, or 0 for an id not on the board; total is every thread on the board).
// Author names come from author_name(author_id); an empty answer prints member#<id>.

#include "bbs/bbs_store.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace dottalk::bbs {

using AuthorNameFn = std::function<std::string(std::uint64_t)>;

// The author label for one post: "" for author 0 and for the engine's KIND=4 post
// (those carry a tag instead), else the resolved member key, else member#<id>.
std::string read_author_label(const Post& p, const AuthorNameFn& author_name);

std::vector<std::string> format_read_lines(const std::string& board_key,
                                           const std::vector<Thread>& threads,
                                           const std::vector<Post>& posts,
                                           std::optional<std::uint64_t> thread_filter,
                                           const AuthorNameFn& author_name);

} // namespace dottalk::bbs
