// @dottalk.file v1
// subsystem: sqld
// layer: source
// owns: the memory limit of one x64base_sqld worker (sqld.json member_limits.memory_mb)
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
#include "sqld_memory.hpp"

#include "sqlsel/interrupt.hpp"

#include <atomic>
#include <cstring>
#include <new>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <cerrno>
#  include <sys/resource.h>
#  ifdef __GLIBC__
#    include <malloc.h>
#  endif
#  ifdef __APPLE__
#    include <cstdlib>
#    include <malloc/malloc.h>
#  endif
#endif

namespace sqld::memory {
namespace {

std::atomic<bool> g_ran_out{false};

// Called by operator new when it cannot get memory. It must not allocate. The stop flag
// makes every engine loop end at its next check point; the worker then reports 53200.
void out_of_memory_handler() {
    g_ran_out.store(true, std::memory_order_release);
    sqlsel::interrupt::cancel();
    throw std::bad_alloc();
}

#ifdef __APPLE__
// macOS accepts RLIMIT_DATA and does not hold a process to it, so this program counts
// what operator new hands out (below). 0: no limit.
std::atomic<long long> g_in_use{0}, g_limit{0};
#endif

}  // namespace

bool limit_process(int mb, std::string& error) {
#if defined(_WIN32)
    if (static_cast<unsigned long long>(mb) > static_cast<SIZE_T>(-1) / (1024 * 1024)) {
        error = "a limit of " + std::to_string(mb) + " MB does not fit this build";
        return false;
    }
    // The handle stays open for the life of the process. Windows 8 and later nest job
    // objects, so a worker that is already inside one can still get this limit.
    HANDLE job = ::CreateJobObjectW(nullptr, nullptr);
    if (!job) { error = "CreateJobObject failed (" + std::to_string(::GetLastError()) + ")"; return false; }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    info.ProcessMemoryLimit = static_cast<SIZE_T>(mb) * 1024 * 1024;
    if (!::SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof info) ||
        !::AssignProcessToJobObject(job, ::GetCurrentProcess())) {
        error = "the job object's memory limit was refused (" + std::to_string(::GetLastError()) + ")";
        ::CloseHandle(job);
        return false;
    }
#elif defined(__linux__)
    // RLIMIT_DATA counts private writable memory (Linux 4.7 and later): the heap and
    // anonymous mappings. LMDB's shared file mapping is not counted.
    rlimit r{};
    r.rlim_cur = r.rlim_max = static_cast<rlim_t>(mb) * 1024 * 1024;
    if (::setrlimit(RLIMIT_DATA, &r) != 0) {
        error = std::string("setrlimit(RLIMIT_DATA) failed: ") + std::strerror(errno);
        return false;
    }
#elif defined(__APPLE__)
    (void)error;
    g_limit.store(static_cast<long long>(mb) * 1024 * 1024, std::memory_order_relaxed);
#else
    (void)mb;
    error = "memory_mb is not supported on this system";
    return false;
#endif
#if defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
    std::set_new_handler(out_of_memory_handler);
    return true;
#endif
}

bool ran_out() { return g_ran_out.load(std::memory_order_acquire); }
void reset() { g_ran_out.store(false, std::memory_order_release); }

void release() {
#ifdef __GLIBC__
    ::malloc_trim(0);
#endif
}

}  // namespace sqld::memory

#ifdef __APPLE__
// Replaces operator new and delete for the whole program; the array, nothrow and sized
// forms come here too. Memory from malloc (LMDB, SQLite) and over-aligned memory is not counted.
void* operator new(std::size_t size) {
    using namespace sqld::memory;
    for (;;) {
        const long long limit = g_limit.load(std::memory_order_relaxed);
        if (limit == 0 || g_in_use.load(std::memory_order_relaxed) + static_cast<long long>(size) <= limit) {
            if (void* p = std::malloc(size ? size : 1)) {
                g_in_use.fetch_add(static_cast<long long>(::malloc_size(p)), std::memory_order_relaxed);
                return p;
            }
        }
        const std::new_handler handler = std::get_new_handler();
        if (!handler) throw std::bad_alloc();
        handler();
    }
}
void operator delete(void* p) noexcept {
    if (!p) return;
    sqld::memory::g_in_use.fetch_sub(static_cast<long long>(::malloc_size(p)), std::memory_order_relaxed);
    std::free(p);
}
#endif
