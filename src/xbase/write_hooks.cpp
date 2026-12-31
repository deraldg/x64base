// @dottalk.file v1
// subsystem: xbase
// layer: helper
// owns: write-session hook seam (columnar C3 delta, CS-h)
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported

#include "xbase/write_hooks.hpp"

#include <utility>

namespace xbase::write_hooks {
namespace {

Hooks& active_hooks() noexcept
{
    static Hooks hooks;
    return hooks;
}

} // namespace

Hooks install(Hooks hooks) noexcept
{
    return std::exchange(active_hooks(), hooks);
}

void session_start(DbArea& area, std::uint64_t generation)
{
    const auto hook = active_hooks().session_start;
    if (hook) hook(area, generation);
}

void row_write(DbArea& area, std::uint64_t recno)
{
    const auto hook = active_hooks().row_write;
    if (hook) hook(area, recno);
}

void session_close(DbArea& area) noexcept
{
    const auto hook = active_hooks().session_close;
    if (hook) hook(area);
}

} // namespace xbase::write_hooks
