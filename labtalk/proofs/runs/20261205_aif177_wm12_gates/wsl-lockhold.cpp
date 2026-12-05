// WM-12 scratch: hold or try a sidecar lock from WSL with the engine's lock code.
#include "xbase_locks.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
int main(int argc, char** argv) {
    if (argc < 3) { std::cerr << "usage: lockhold hold|try <lockpath> [seconds]\n"; return 2; }
    const std::string mode = argv[1], path = argv[2];
    const int secs = argc > 3 ? std::atoi(argv[3]) : 10;
    std::string err; xbase::locks::PathLockFailure f{};
    const auto& me = xbase::locks::current_owner();
    const bool ok = xbase::locks::try_lock_path(path, me, &err, &f);
    std::cout << mode << " owner=" << me.id << " -> " << (ok ? "LOCKED" : "REFUSED: " + err) << std::endl;
    if (ok && mode == "hold") { std::this_thread::sleep_for(std::chrono::seconds(secs)); }
    if (ok) xbase::locks::unlock_path(path, me, &err);
    return ok ? 0 : 1;
}