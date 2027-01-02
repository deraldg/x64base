// @dottalk.file v1
// subsystem: xbase
// layer: helper
// owns: xbase::protect
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: candidate

// src/xbase/table_protect.cpp -- see table_protect.hpp.

#include "xbase/table_protect.hpp"

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/ramfs.hpp"
#include "common/disk_case.hpp"

#include <atomic>
#include <cctype>
#include <cstddef>
#include <fstream>
#include <memory>
#include <set>

namespace xbase::protect {
namespace {

namespace fs = std::filesystem;

std::atomic<HoldsFn> g_holds{nullptr};
thread_local int     g_trusted = 0;

constexpr std::size_t kFlagsAt  = sizeof(VfpHeader) + offsetof(LargeHeaderExtension, table_flags);
constexpr std::size_t kChangeAt = sizeof(VfpHeader) + offsetof(LargeHeaderExtension, protect_change);
constexpr std::size_t kReadAt   = sizeof(VfpHeader) + offsetof(LargeHeaderExtension, protect_read);
constexpr std::size_t kHeader   = sizeof(VfpHeader) + sizeof(LargeHeaderExtension);

bool holds(std::uint64_t permission) noexcept {
    const HoldsFn fn = g_holds.load();
    return permission != 0 && fn && fn(permission);
}

std::unique_ptr<std::iostream> open_file(const fs::path& p, bool write) {
    if (ramfs::is_virtual(p.string())) {
        if (!ramfs::exists(p.string())) return nullptr;
        return ramfs::open(p.string(), false);
    }
    const auto mode = std::ios::in | std::ios::binary | (write ? std::ios::out : std::ios::openmode{});
    auto f = std::make_unique<std::fstream>(p, mode);
    if (!f->is_open()) return nullptr;
    return f;
}

Rule read_rule(const fs::path& dbf) {
    unsigned char h[kHeader] = {};
    const auto f = open_file(dbf, false);
    if (!f) return {};
    f->seekg(0, std::ios::beg);
    f->read(reinterpret_cast<char*>(h), sizeof(h));
    return in_header(h, static_cast<std::size_t>(f->gcount()));
}

} // namespace

void install(HoldsFn fn) noexcept { g_holds.store(fn); }

bool may_change(const Rule& r) noexcept {
    return !r.on || g_trusted > 0 || (r.read != kMemberList && holds(r.change));
}

bool may_read(const Rule& r) noexcept {
    return !r.on || r.read == 0 || r.read == kMemberList || g_trusted > 0 || holds(r.read) || holds(r.change);
}

const char* refusal(const Rule& r) noexcept {
    return r.read == kMemberList
        ? "table is part of the member list; only USER commands change it"
        : "table is protected; it takes a permission that whoever is signed in here does not have (USER TABLE SHOW)";
}

Trusted::Trusted() noexcept { ++g_trusted; }
Trusted::~Trusted() { --g_trusted; }

Rule in_header(const unsigned char* h, std::size_t n) noexcept {
    Rule r;
    if (!h || n < kHeader || h[0] != DBF_VERSION_64) return r;
    r.on = (le::load_u32(h + kFlagsAt) & DBF64_FLAG_PROTECTED) != 0;
    if (r.on) { r.change = le::load_u64(h + kChangeAt); r.read = le::load_u64(h + kReadAt); }
    return r;
}

bool put_in_header(unsigned char* h, std::size_t n, const Rule& r) noexcept {
    if (!h || n < kHeader || h[0] != DBF_VERSION_64) return false;
    const std::uint32_t flags = le::load_u32(h + kFlagsAt);
    le::store_u32(h + kFlagsAt, r.on ? (flags | DBF64_FLAG_PROTECTED) : (flags & ~DBF64_FLAG_PROTECTED));
    le::store_u64(h + kChangeAt, r.on ? r.change : 0);
    le::store_u64(h + kReadAt, r.on ? r.read : 0);
    return true;
}

Rule of_file(const fs::path& file) noexcept {
    try {
        std::string ext = file.extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        fs::path p = file.is_absolute() ? file : fs::absolute(file);
        // A companion is <table>.<ext>, or <table>.dbf.<ext> (the journal: X.dbf.tbj, X.dbf.tbj2).
        const fs::path stem = p.stem();
        std::string inner = stem.extension().string();
        for (char& c : inner) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        static const std::set<std::string> kBeside = {".dtx", ".dbt", ".fpt", ".cdx", ".cnx", ".inx", ".ntx"};
        if (inner == ".dbf") p.replace_filename(stem);
        else if (kBeside.count(ext)) p.replace_filename(stem.string() + ".dbf");
        p = p.lexically_normal();
        if (!ramfs::is_virtual(p.string())) p = dottalk::diskcase::on_disk(p);
        return read_rule(p);
    } catch (...) {
        return {};
    }
}

bool stamp(const fs::path& dbf, const Rule& r, std::string& err) {
    unsigned char h[kHeader] = {};
    const auto f = open_file(dbf, true);
    if (f) { f->seekg(0, std::ios::beg); f->read(reinterpret_cast<char*>(h), sizeof(h)); }
    if (!f || f->gcount() != static_cast<std::streamsize>(sizeof(h)) || !put_in_header(h, sizeof(h), r)) {
        err = "only an x64 table can be protected: " + dbf.string();
        return false;
    }
    // Only the three fields: another program may be adding rows, which changes the counts.
    const auto put = [&](std::size_t at, std::size_t n) {
        f->seekp(static_cast<std::streamoff>(at), std::ios::beg);
        f->write(reinterpret_cast<const char*>(h + at), static_cast<std::streamsize>(n));
        f->flush();
    };
    // The numbers before the flag when it goes on, after it when it comes off.
    if (!r.on) put(kFlagsAt, 4);
    put(kChangeAt, 8);
    put(kReadAt, 8);
    if (r.on) put(kFlagsAt, 4);
    if (!*f) { err = "could not write the protection into " + dbf.string(); return false; }
    return true;
}

bool may_replace(const fs::path& file, std::string& err) {
    const Rule r = of_file(file);
    if (may_change(r)) return true;
    err = file.filename().string() + ": " + refusal(r);
    return false;
}

bool may_overwrite(const fs::path& file, std::string& err) {
    const Rule r = of_file(file);
    if (!r.on || g_trusted > 0) return true;
    err = file.filename().string() + ": table is protected and cannot be written over; take its protection off first (USER TABLE OPEN)";
    return false;
}

bool may_remove_folder(const fs::path& dir, std::string& err) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::string ext = it->path().extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext == ".dbf" && !may_replace(it->path(), err)) return false;
    }
    return true;
}

} // namespace xbase::protect
