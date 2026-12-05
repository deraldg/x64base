// @dottalk.file v1
// subsystem: xbase
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported


// WM-12 (AIF-177; AIF-178 F-4). Both sweeps now ask the lock code's own stale
// rule instead of keeping a copy of it. The copy here was host-blind -- it
// tested the pid in the owner token on THIS machine whatever machine wrote the
// lock -- and it deleted any lock it could not parse, which is the fail-open
// AIF-116 closed everywhere else. A lock from another host (a network share)
// or one that cannot be read is now left alone; INIT says how many it kept.

#include "lock_cleanup.hpp"
#include "xbase_locks.hpp"

#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace dottalk::locks {

void cleanup_stale_locks(const fs::path& root)
{
    if (root.empty() || !fs::exists(root) || !fs::is_directory(root))
        return;

    int removed = 0;
    int kept = 0;

    for (auto& e : fs::recursive_directory_iterator(root))
    {
        if (!e.is_regular_file())
            continue;

        const auto name = e.path().filename().string();

        if (name.find(".lock.") == std::string::npos)
            continue;

        if (xbase::locks::sidecar_owner_provably_dead(e.path().string()))
        {
            std::error_code ec;
            if (fs::remove(e.path(), ec)) { removed++; continue; }
        }
        kept++;
    }

    if (removed)
        std::cout << "INIT: removed " << removed << " stale lock(s)\n";
    if (kept)
        std::cout << "INIT: kept " << kept
                  << " lock(s) held by a live process, by another host, or unreadable\n";
}

void cleanup_owned_locks(const fs::path& root)
{
    if (root.empty() || !fs::exists(root) || !fs::is_directory(root))
        return;

    int removed = 0;

    for (auto& e : fs::recursive_directory_iterator(root))
    {
        if (!e.is_regular_file())
            continue;

        const auto name = e.path().filename().string();

        if (name.find(".lock.") == std::string::npos)
            continue;

        if (xbase::locks::sidecar_from_this_process(e.path().string()))
        {
            std::error_code ec;
            if (fs::remove(e.path(), ec)) removed++;
        }
    }

    if (removed)
        std::cout << "SHUTDOWN: released " << removed << " lock(s)\n";
}

}