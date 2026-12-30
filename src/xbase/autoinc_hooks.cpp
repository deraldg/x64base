// @dottalk.file v1
// subsystem: xbase
// layer: helper
// owns: the seam between a classic table and the catalog that keeps its AUTOINC counter
// project: project.x64base.runtime
// lane: AIF-156
// owner: member.derald
// status: supported

#include "xbase/autoinc_hooks.hpp"

namespace xbase::autoinc_hooks {
namespace {

Reader& reader() noexcept { static Reader r; return r; }
Writer& writer() noexcept { static Writer w; return w; }

} // namespace

void install(Reader r) noexcept { reader() = r; }
void install(Writer w) noexcept { writer() = w; }

bool find(const DbArea& a, Counter& out) { return reader().find && reader().find(a, out); }
bool store(DbArea& a, long long next) { return reader().store && reader().store(a, next); }
bool available(const DbArea& a) { return writer().declare && reader().available && reader().available(a); }

bool declare(DbArea& a, const Counter& c, std::string* err)
{
    if (writer().declare) return writer().declare(a, c, err);
    if (err) *err = "this program cannot write the key catalog";
    return false;
}

bool retire(const std::string& dbf_path, std::string* err)
{
    return !writer().retire || writer().retire(dbf_path, err);
}

} // namespace xbase::autoinc_hooks
