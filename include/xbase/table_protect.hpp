// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: xbase::protect: the protection mark in an x64 table's header, and who is asked about it
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: candidate

#pragma once
// include/xbase/table_protect.hpp
// A table may say in its own header that changing it, or also reading it, needs a permission.
//
// xbase knows nothing about people. The header holds two numbers; the identity layer installs the
// function that says whether whoever is signed in here holds the permission behind a number
// (src/identity/table_protection.cpp). A program that installs none holds no permission, so it may
// read a protected table, unless reading is protected too, and change nothing.
//
// A table without the mark costs one test of a bool and behaves as before.
// The mark is DBF64_FLAG_PROTECTED, so a program from before it refuses the table altogether.
// Another program that writes files is not stopped by any of this.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace xbase::protect {

// The header's two numbers (LargeHeaderExtension::protect_change / protect_read).
struct Rule {
    bool          on = false;
    std::uint64_t change = 0;      // the permission that changing takes
    std::uint64_t read = 0;        // the permission that reading takes, or change's; 0 = anybody reads
};
// In `read`: a table of the member list itself. Anybody reads it, and only the identity layer writes it.
inline constexpr std::uint64_t kMemberList = ~std::uint64_t{0};

using HoldsFn = bool (*)(std::uint64_t permission) noexcept;
void install(HoldsFn fn) noexcept;

bool may_change(const Rule& r) noexcept;
bool may_read(const Rule& r) noexcept;
const char* refusal(const Rule& r) noexcept;    // why not, for a person

// The identity layer's own writes.
class Trusted {
public:
    Trusted() noexcept;
    ~Trusted();
    Trusted(const Trusted&) = delete;
    Trusted& operator=(const Trusted&) = delete;
};

Rule in_header(const unsigned char* header, std::size_t n) noexcept;
bool put_in_header(unsigned char* header, std::size_t n, const Rule& r) noexcept;   // false: not an x64 header
// The mark of a file, or of the table that a companion (memo, journal, index) belongs to.
Rule of_file(const std::filesystem::path& file) noexcept;
bool stamp(const std::filesystem::path& dbf, const Rule& r, std::string& err);

// Before a command removes or replaces a file by name: may it?
bool may_replace(const std::filesystem::path& file, std::string& err);
// The same for a command that writes bytes of its own and cannot keep the mark: nobody may.
bool may_overwrite(const std::filesystem::path& file, std::string& err);
bool may_remove_folder(const std::filesystem::path& dir, std::string& err);

} // namespace xbase::protect
