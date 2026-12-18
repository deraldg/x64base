// @dottalk.file v1
// subsystem: datadict
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace dottalk::datadict {
struct CatalogStats { std::filesystem::path dir; int dbf_present = 0; int dtx_present = 0; std::uintmax_t total_dbf_bytes = 0; };
bool exists_quiet(const std::filesystem::path& path);
std::uintmax_t size_quiet(const std::filesystem::path& path);
std::filesystem::path normalize_quiet(const std::filesystem::path& path);
std::vector<std::filesystem::path> base_roots();
std::vector<std::filesystem::path> catalog_candidates();
std::filesystem::path find_catalog_dir();
std::filesystem::path find_cdx_file(const std::string& table_name);
std::filesystem::path find_lmdb_dir(const std::string& table_name);
CatalogStats collect_stats();

// DDICT FROM <folder> (M2c, DQ-0104): while one of these is alive,
// find_catalog_dir() answers with that folder, and find_cdx_file() and
// find_lmdb_dir() look ONLY inside it (beside the DBFs, or in its own
// indexes/ and lmdb/ subfolders), so a harvested snapshot is never reported
// with the live dictionary's CDX or LMDB artifacts. Nothing is opened or
// written by setting it.
std::filesystem::path catalog_dir_override();
class ScopedCatalogDir {
public:
    explicit ScopedCatalogDir(std::filesystem::path dir);
    ~ScopedCatalogDir();
    ScopedCatalogDir(const ScopedCatalogDir&) = delete;
    ScopedCatalogDir& operator=(const ScopedCatalogDir&) = delete;
private:
    std::filesystem::path previous_;
};
} // namespace dottalk::datadict
