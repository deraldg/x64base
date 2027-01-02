// @dottalk.file v1
// subsystem: xbase
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// File: src/xbase/dbf_file.cpp
// Purpose: DBF open/read/write/runtime-flavor plumbing for the core xBase
//          engine.
// Boundary: This unit owns physical table behavior; command messaging, help
//           text, and shell policy belong above the engine layer.
// Notes: ASCII only.

#include "xbase.hpp"
#include "xbase/workspace_membership.hpp"
#include "xbase_vfp.hpp"
#include "xbase_64.hpp"
#include "xbase_dbase2.hpp"
#include "xbase/ramfs.hpp"
#include "common/disk_case.hpp"
// NOTE: removed "utils.hpp" include to avoid current header parser issue

#include <algorithm>
#include <cstring>
#include <cctype>
#include <cstdint>
#include <cstddef>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "xbase/index_hooks.hpp"
#include "xbase/write_hooks.hpp"

namespace xbase {

// --- local, self-contained ends_with_ci (so we don't need utils.hpp right now)
static inline bool ends_with_ci_local(const std::string& s, const std::string& suf) noexcept {
    if (s.size() < suf.size()) return false;
    const size_t off = s.size() - suf.size();
    for (size_t i = 0; i < suf.size(); ++i) {
        const unsigned char a_uc = static_cast<unsigned char>(s[off + i]);
        const unsigned char b_uc = static_cast<unsigned char>(suf[i]);
        const int a = std::tolower(static_cast<int>(a_uc));
        const int b = std::tolower(static_cast<int>(b_uc));
        if (a != b) return false;
    }
    return true;
}

static inline std::size_t checked_record_buffer_size_(const DbArea& area)
{
    const auto len64 = area.recLength64();
    if (len64 == 0 ||
        len64 > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
        throw std::runtime_error("DbArea: record length exceeds addressable buffer size");
    }
    if (len64 > X64_MAX_RECORD_SIZE) {
        throw std::runtime_error("DbArea: record length exceeds maximum record size");
    }
    return static_cast<std::size_t>(len64);
}

static inline std::streampos checked_record_pos_(const DbArea& area, std::uint64_t recno64)
{
    if (recno64 < 1) {
        throw std::runtime_error("DbArea: invalid record number");
    }

    const auto data_start = area.dataStart64();
    const auto rec_len = area.recLength64();
    const auto row_index = recno64 - 1;

    if (rec_len != 0 &&
        row_index > ((std::numeric_limits<std::uint64_t>::max() - data_start) / rec_len)) {
        throw std::runtime_error("DbArea: record offset overflow");
    }

    const auto offset64 = data_start + row_index * rec_len;
    if (offset64 > static_cast<std::uint64_t>(std::numeric_limits<std::streamoff>::max())) {
        throw std::runtime_error("DbArea: record offset exceeds stream range");
    }

    return static_cast<std::streampos>(static_cast<std::streamoff>(offset64));
}

// ---- helpers exposed in header ----
std::string dbNameWithExt(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (!ends_with_ci_local(s, ".dbf")) s += ".dbf";
    return s;
}

// ---- DbArea: file/open/structure/navigation ----

void DbArea::open(const std::string& filename)
{
    open(filename, OpenMode::ReadWrite);
}

void DbArea::open(const std::string& filename, OpenMode mode)
{
    close();
    _read_only = (mode == OpenMode::ReadOnly);

    namespace fs = std::filesystem;

    fs::path p(filename);
    if (!p.is_absolute()) p = fs::absolute(p);

    // Normalize without full canonicalization.
    fs::path norm = p.lexically_normal();

    // THE REAL NAME IS FOUND HERE, ONCE (disk_case.hpp). On a case-sensitive
    // file system `udef` opens UDEF.dbf under that spelling, and the .lock,
    // memo, .tbj journal and index names below are all derived from it -- so
    // two programs that typed UDEF and udef lock ONE file. A RAM path is left
    // alone: ramfs has its own registry. Identity on Windows.
    if (!xbase::ramfs::is_virtual(norm.string())) norm = dottalk::diskcase::on_disk(norm);
    const std::string abs = norm.string();

    // In-memory tables (AIF-043 V2): a path under a mounted ramfs root is served
    // from RAM. USE/OPEN binds the byte store to the RAM file; no OS file, no lock
    // handle. When no ramfs root is mounted (the default), is_virtual() is always
    // false and this branch is dead -- behavior is byte-identical to before.
    if (xbase::ramfs::is_virtual(abs)) {
        if (_read_only) throw std::runtime_error("DbArea: read-only RAM opens are not supported");
        if (!xbase::ramfs::exists(abs)) {
            throw std::runtime_error("DbArea: file does not exist: " + abs);
        }
        if (xbase::ramfs::size(abs) < static_cast<std::uint64_t>(sizeof(HeaderRec))) {
            throw std::runtime_error("DbArea: invalid DBF header (file too small): " + abs);
        }

        _compute_paths_and_names_(abs);

        _ram = xbase::ramfs::open(abs, /*create=*/false);
        if (!_ram) {
            throw std::runtime_error("DbArea: cannot open RAM file: " + abs);
        }
        _in_memory = true;
    }
    else {
        if (!fs::exists(norm)) {
            const std::string twins = dottalk::diskcase::ambiguity_note(norm);
            if (!twins.empty())
                throw std::runtime_error("DbArea: " + twins + ": " + abs);
            throw std::runtime_error("DbArea: file does not exist: " + abs);
        }
        if (!fs::is_regular_file(norm)) {
            throw std::runtime_error("DbArea: not a regular file: " + abs);
        }

        const auto sz = fs::file_size(norm);
        if (sz < static_cast<std::uintmax_t>(sizeof(HeaderRec))) {
            throw std::runtime_error("DbArea: invalid DBF header (file too small): " + abs);
        }

        // Canonical contract (xbase.hpp): compute + store absolute DBF path + derived names.
        _compute_paths_and_names_(abs);

        // dBASE II (AIF-212) is read only, whatever mode was asked for: no code
        // in this engine writes that layout. Decided before the file is opened,
        // so it is never even held for writing.
        {
            std::ifstream probe(_dbf_abs_path, std::ios::binary);
            if (probe && probe.peek() == DBF_VERSION_DBASE2) _read_only = true;
        }

        // Open using the canonical absolute path (single source of truth).
        // IMPORTANT: Do not auto-create files here. USE/OPEN must never create files.
        _in_memory = false;
        _fp.clear();
        errno = 0;
        const auto flags = std::ios::in | std::ios::binary |
            (_read_only ? std::ios::openmode{} : std::ios::out);
        _fp.open(_dbf_abs_path, flags);
        if (!_fp.is_open()) {
            std::string detail = "DbArea: cannot open file (access denied/locked?): " + _dbf_abs_path;
            if (errno != 0) {
                detail += " errno=" + std::to_string(errno);
            }
#ifdef _WIN32
            const fs::path winp(_dbf_abs_path);
            HANDLE h = ::CreateFileW(
                winp.c_str(),
                _read_only ? GENERIC_READ : (GENERIC_READ | GENERIC_WRITE),
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            if (h == INVALID_HANDLE_VALUE) {
                detail += " gle=" + std::to_string(::GetLastError());
            } else {
                detail += " createfile=ok";
                ::CloseHandle(h);
            }
#endif
            throw std::runtime_error(detail);
        }
    }

    readHeader();
    if (!protect::may_read(_protect)) {
        const std::string why = "DbArea: " + abs + ": " + protect::refusal(_protect);
        close();   // nothing of it stays readable here
        throw std::runtime_error(why);
    }
    readFields();
    if (_dbf_version_byte == DBF_VERSION_DBASE2) _read_only = true;   // the RAM branch too

    // Enforce single runtime source of truth for record count.
    // Classic/VFP tables use the 32-bit compatible header count.
    // x64 tables have already loaded the authoritative 64-bit count in
    // x64_loader::readHeader(); do not collapse it back to the 32-bit mirror.
    if (_hdr.num_of_recs < 0) {
        _rec_count64 = 0;
        _hdr.num_of_recs = 0;
    } else if (_dbf_version_byte != DBF_VERSION_64) {
        _rec_count64 = static_cast<std::uint64_t>(_hdr.num_of_recs);
    }

    _recbuf.assign(checked_record_buffer_size_(*this), ' ');

    // 1-based field values
    _fd.assign(_fields.size() + 1, std::string{});
    _fd_snapshot.assign(_fields.size() + 1, std::string{});
    _fd_null.assign(_fields.size() + 1, char{0});   // lockstep with _fd

    // Fresh open must not inherit any externally attached index state.
    index_hooks::detach(*this);

    // Start at record 1 if non-empty; otherwise remain at BOF.
    if (_rec_count64 > 0) {
        _crn64 = 1;
        _on_new_row = false;
        _crn = 1;
        if (!readCurrent()) {
            throw std::runtime_error("DbArea: failed to read first record after open: " + _dbf_abs_path);
        }
    } else {
        _crn = 0;
        _crn64 = 0;
        _on_new_row = false;
        _del = NOT_DELETED;
    }

    // AIF-120 I1.1. LAST statement of open(), deliberately: every failure path
    // above throws, and close() (called on entry) has already zeroed this, so
    // an area is owned only if it actually opened.
    //
    // AIF-078 stage 2: the constant 1 becomes a READ of the runtime workspace
    // registry, and the area joins that workspace's child list here. This and
    // close() are the ONLY two points in the tree where an area joins or
    // leaves a workspace, which is why registration lives at this choke point
    // rather than at the eight src/cli call sites that reach open(). The
    // registry seeds itself holding DEFAULT = 1 and nothing sets the current
    // handle yet, so every area still resolves to 1 exactly as before.
    _ws_handle = workspace::current_handle();
    // AIF-078 2026-08-23: the AREA's own session handle, minted at the same
    // choke point and for the same reason the workspace join lives here rather
    // than at the eight src/cli call sites that reach open(). Monotonic, never
    // reused, 0 while closed -- so a stale id held by a view resolves to GONE
    // and never to somebody else.
    _area_handle = next_area_handle();
    // R6 (ruling D10 sec 2a, 2026-08-23). A DbArea WITH NO ENGINE SLOT IS NOT A
    // WORK AREA. It is a scratch handle -- a local object opened inside a
    // function to read or write one file and dead at the closing brace -- and
    // there are roughly 47 of them in this tree. setEngineSlot() has exactly one
    // caller (XBaseEngine's constructor, over its own array), so anything not in
    // that array carries -1 for life.
    //
    // Every one of those used to call join(h, -1), which matched the member
    // array's own free-entry marker and claimed nothing. The no-op was harmless
    // and ACCIDENTAL; this makes the precondition explicit, and it is what lets
    // join() refuse a negative slot outright rather than absorb it.
    if (_engine_slot >= 0) {
        const std::int32_t local = workspace::join(_ws_handle, _engine_slot);
        // Local slots are 0-BASED (owner ruling 2026-08-22), so the guard is
        // >= 0 and not > 0 -- slot 0 is the first real member, and only the
        // NEGATIVE return means join() refused. This line read `> 0` for the
        // first day of its life, when slots were 1-based; under 0-basing that
        // spelling would silently drop every workspace's first area.
        if (local >= 0) _ws_local_slot = local;
    }
}

void DbArea::readHeader()
{
    if (!isOpen()) {
        throw std::runtime_error("DbArea: file not open in readHeader");
    }

    io().clear();
    io().seekg(0, std::ios::beg);

    const std::uint8_t ver = vfp_loader::peekVersion(io());

    if (ver == DBF_VERSION_64) {
        x64_loader::readHeader(*this, io());
        return;
    }
    if (ver == DBF_VERSION_DBASE2) {
        dbase2_loader::readHeader(*this, io());
        return;
    }

    // Use the VFP/legacy loader for classic, Fox26, and VFP DBFs.
    vfp_loader::readHeader(*this, io());
}

void DbArea::readFields()
{
    if (!isOpen()) {
        throw std::runtime_error("DbArea: file not open in readFields");
    }

    io().clear();
    io().seekg(0, std::ios::beg);

    const std::uint8_t ver = vfp_loader::peekVersion(io());
    std::vector<VfpFieldExtras> extras;

    if (ver == DBF_VERSION_64) {
        x64_loader::readFields(*this, io(), extras);
        return;
    }
    if (ver == DBF_VERSION_DBASE2) {
        dbase2_loader::readFields(*this, io(), extras);
        return;
    }

    // Current vfp_loader::readFields() contract:
    // caller positions the stream just after the 32-byte header.
    // This applies to classic (0x03/0x83/0xF5) and VFP (0x30/0x31/0x32),
    // since both use 32-byte headers in the current implementation.
    io().seekg(sizeof(HeaderRec), std::ios::beg);
    vfp_loader::readFields(*this, io(), extras);

    // EXTRAS ARE NO LONGER LOADER-LOCAL, as of AIF-091 M1. They are promoted
    // onto the area inside vfp_loader::readFields() -- NOT here.
    //
    // Here would have been the wrong place, and the reason is three lines up:
    // the x64 branch RETURNS EARLY, so a promotion written at this comment
    // would have run for classic and VFP and silently skipped x64 -- exactly
    // the flavor that carries the flags byte by inheriting the descriptor. The
    // seam that works for both is the one function both paths funnel through.
    //
    // Read them back with area.fieldExtras(), which is parallel to fields() by
    // index, and area.nullFlagsColumn() for the hidden bitmap's position.
}

// Authoritative 64-bit record positioning (RECNO64). Offset math is already
// 64-bit (checked_record_pos_); this removes the int32 gate on the entry point.
bool DbArea::gotoRec64(std::uint64_t recno) {
    if (recno < 1) return false;
    if (recno > _rec_count64) return recno == _new_row64 && gotoNewRow(recno);

    _crn64 = recno;
    _on_new_row = false;
    _bof_flag = false;
    // Keep the legacy 32-bit mirror honest: exact when it fits, clamped (never
    // silently wrong past the boundary -- x64 callers read _crn64/recno64()).
    _crn = (recno > static_cast<std::uint64_t>(std::numeric_limits<int32_t>::max()))
        ? std::numeric_limits<int32_t>::max()
        : static_cast<int32_t>(recno);

    const std::streampos pos = checked_record_pos_(*this, recno);

    io().seekg(pos, std::ios::beg);
    return readCurrent();
}

// PERF-1c (AIF-168): gotoRec64 with a RAW load -- position, read the record
// bytes, update the deleted flag, decode NOTHING. See the header contract:
// values are read via decodeFieldFromBuffer()/fieldNumFromBuffer() until the
// next full readCurrent(). Body mirrors gotoRec64 exactly except the final
// call.
bool DbArea::gotoRec64Raw(std::uint64_t recno) {
    if (recno < 1) return false;
    if (recno > _rec_count64) return recno == _new_row64 && gotoNewRow(recno);

    _crn64 = recno;
    _on_new_row = false;
    _bof_flag = false;
    _crn = (recno > static_cast<std::uint64_t>(std::numeric_limits<int32_t>::max()))
        ? std::numeric_limits<int32_t>::max()
        : static_cast<int32_t>(recno);

    const std::streampos pos = checked_record_pos_(*this, recno);

    io().seekg(pos, std::ios::beg);
    return readCurrentRaw();
}

// READ-PATH (2026-12-10): see the header. One seek and one read for a run of
// records, instead of one seek and one read per record. The bytes are the
// same bytes readCurrentRaw() would have read record by record.
std::size_t DbArea::readRecordBlock(std::uint64_t first, std::size_t max_records,
                                    std::vector<char>& out) {
    out.clear();
    if (first < 1 || first > _rec_count64 || max_records == 0) return 0;
    const std::uint64_t left = _rec_count64 - first + 1;
    const std::size_t want = static_cast<std::size_t>(
        std::min<std::uint64_t>(left, static_cast<std::uint64_t>(max_records)));
    const std::size_t rec_len = checked_record_buffer_size_(*this);
    out.resize(want * rec_len);

    io().clear();
    io().seekg(checked_record_pos_(*this, first), std::ios::beg);
    io().read(out.data(), static_cast<std::streamsize>(out.size()));
    const std::streamsize got = io().gcount();
    if (!io()) io().clear();   // a short read must not poison later reads
    const std::size_t whole = got > 0 ? static_cast<std::size_t>(got) / rec_len : 0;
    out.resize(whole * rec_len);
    return whole;
}

bool DbArea::loadRecordRaw(std::uint64_t recno, const char* bytes, std::size_t n) {
    if (recno < 1 || recno > _rec_count64 || bytes == nullptr) return false;
    if (n != _recbuf.size() || n == 0) return false;
    _crn64 = recno;
    _on_new_row = false;
    _bof_flag = false;
    _crn = (recno > static_cast<std::uint64_t>(std::numeric_limits<int32_t>::max()))
        ? std::numeric_limits<int32_t>::max()
        : static_cast<int32_t>(recno);
    std::memcpy(_recbuf.data(), bytes, n);
    _del = _recbuf[0];
    return true;
}

// 32-bit compatibility adapter. Correct for classic/VFP (format-bounded to a
// 32-bit count); for x64 tables prefer gotoRec64.
bool DbArea::gotoRec(int32_t recno) {
    if (recno < 1) return false;
    return gotoRec64(static_cast<std::uint64_t>(recno));
}

bool DbArea::gotoEof() {
    if (!isOpen()) return false;
    // Past a staged new row too, so its key and this position stay different.
    toBlankPosition_(std::max(_rec_count64, _new_row64) + 1);
    return true;
}

bool DbArea::gotoNewRow(std::uint64_t key) {
    if (!isOpen() || key == 0) return false;
    const bool same_row = key == _new_row64;
    toBlankPosition_(key);
    if (!same_row) {
        _new_row_fd = _fd;
        _new_row_null = _fd_null;
    }
    _new_row64 = key;
    _on_new_row = true;
    return readCurrent();
}

bool DbArea::setNewRowField(int idx1, const std::string& stored, bool make_null) {
    if (!_on_new_row) return false;
    if (fieldIsNullable(idx1)) (void)setFieldNull(idx1, make_null);
    if (!make_null && !set(idx1, stored)) return false;
    _new_row_fd = _fd;
    _new_row_null = _fd_null;
    storeFieldsToBuffer();
    return true;
}

void DbArea::forgetNewRow() {
    const bool was_on = _on_new_row;
    _new_row64 = 0;
    if (was_on) (void)gotoEof();
}

// A position with no record behind it: every field blank, not deleted,
// nothing null.
void DbArea::toBlankPosition_(std::uint64_t recno) {
    _crn64 = recno;
    _on_new_row = false;
    _crn = (_crn64 > static_cast<std::uint64_t>(std::numeric_limits<int32_t>::max()))
        ? std::numeric_limits<int32_t>::max()
        : static_cast<int32_t>(_crn64);
    _bof_flag = false;
    _recbuf.assign(checked_record_buffer_size_(*this), ' ');
    if (!_recbuf.empty()) _recbuf[0] = NOT_DELETED;
    _del = NOT_DELETED;
    (void)loadFieldsFromBuffer();
    std::fill(_fd_null.begin(), _fd_null.end(), char{0});
}

bool DbArea::top() {
    if (_rec_count64 == 0) return false;
    return gotoRec(1);
}

bool DbArea::bottom() {
    if (_rec_count64 == 0) return false;
    return gotoRec64(_rec_count64);
}

bool DbArea::skip(int delta) {
    if (_crn64 == 0) return false;
    if (_on_new_row) {
        // The staged row stands after the last record in the file.
        if (delta >= 0) return delta == 0;
        const std::int64_t back = static_cast<std::int64_t>(_rec_count64) + 1 + delta;
        return back >= 1 && gotoRec64(static_cast<std::uint64_t>(back));
    }

    const std::int64_t want64 = static_cast<std::int64_t>(_crn64) + static_cast<std::int64_t>(delta);
    if (want64 < 1) return false;
    if (static_cast<std::uint64_t>(want64) > _rec_count64) return false;

    return gotoRec64(static_cast<std::uint64_t>(want64));
}

// The blank record APPEND BLANK writes (OI-088: shared with the bulk append
// below, so both paths start every new row from the same bytes).
std::vector<char> DbArea::makeBlankRecord_() const {
    std::vector<char> blank(checked_record_buffer_size_(*this), ' ');
    blank[0] = NOT_DELETED;

    // The `_NullFlags` column is not in _fields (partitionTrailingSystemField()
    // removed it), so a blank record would ship 0x20 in the bitmap -- a SPACE,
    // whose bit 5 is a claim no field ever made, and whose low bits happen to read
    // as "nothing null". Zero it instead: every bit clear is the coherent reading
    // for a blank row -- nothing is null, and a Varchar of all spaces IS full, so
    // it carries no length byte.
    //
    // NOT MEASURED, AND SAID SO RATHER THAN GUESSED QUIETLY: what Visual FoxPro's
    // own APPEND BLANK writes into `_NullFlags` for a nullable column has not been
    // measured. It is answerable with the same technique the rest of this lane
    // used -- append a row in VFP, read the byte -- and until it is, zero is the
    // defensible choice because it asserts nothing, where 0x20 asserts a bit that
    // belongs to no field.
    if (_null_flags.present && _null_flags.length > 0 &&
        _null_flags.offset < blank.size() &&
        _null_flags.length <= blank.size() - _null_flags.offset) {
        std::fill(blank.begin() + static_cast<std::ptrdiff_t>(_null_flags.offset),
                  blank.begin() + static_cast<std::ptrdiff_t>(_null_flags.offset +
                                                              _null_flags.length),
                  '\0');
    }

    // AIF-070 W0. An empty VFP memo/Blob/General/Picture slot is block 0, four zero
    // bytes, as VFP 9's APPEND BLANK writes it; the space fill would be block
    // 0x20202020 and VFP refuses the row with error 41. Same rule as
    // storeFieldsToBuffer() in record_view.cpp.
    if (versionByte() != DBF_VERSION_64) {
        std::size_t off = 1;
        for (const auto& f : _fields) {
            const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
            if (f.length == 4 && (t == 'M' || t == 'W' || t == 'G' || t == 'P') &&
                off + 4 <= blank.size()) {
                std::fill_n(blank.begin() + static_cast<std::ptrdiff_t>(off), 4, '\0');
            }
            off += f.length;
        }
    }

    return blank;
}

// Where the next record goes: the end of the file, or over a trailing 0x1A.
std::streamoff DbArea::findAppendPos_() {
    // For an empty DBF created with a trailing 0x1A EOF marker, append should
    // overwrite that marker with the new record and then write a new EOF marker.
    io().seekg(0, std::ios::end);
    const std::streamoff fileSize = io().tellg();

    std::streamoff recPos = fileSize;

    if (fileSize > 0) {
        char last = 0;
        io().seekg(fileSize - 1, std::ios::beg);
        io().read(&last, 1);
        io().clear();

        if (static_cast<unsigned char>(last) == 0x1A) {
            recPos = fileSize - 1;
        }
    }

    return recPos;
}

std::uint64_t DbArea::fileRowCount64() {
    io().clear();
    const std::streamoff end = findAppendPos_();
    io().clear();
    if (_record_length64 == 0 || end < 0 || static_cast<std::uint64_t>(end) <= _data_start64) return 0;
    return (static_cast<std::uint64_t>(end) - _data_start64) / _record_length64;
}

bool DbArea::settleAppendedRows(std::uint64_t base) {
    if (!mayWriteNow() || _record_length64 == 0) return false;
    io().clear();
    const std::streamoff end = findAppendPos_();
    if (!io() || end < 0) { io().clear(); return false; }
    std::uint64_t rows = fileRowCount64();
    if (rows < base) return true;   // rows older than the commit are missing: not ours to judge
    const std::uint64_t whole = _data_start64 + rows * _record_length64;
    if (static_cast<std::uint64_t>(end) > whole) {
        // The append died inside the row, so nobody ever filled it: a blank row.
        std::vector<char> row = makeBlankRecord_();
        row.push_back(static_cast<char>(0x1A));
        bumpWriteGeneration_();
        io().clear();
        io().seekp(static_cast<std::streamoff>(whole), std::ios::beg);
        io().write(row.data(), static_cast<std::streamsize>(row.size()));
        ++rows;
    }
    if (rows != _rec_count64) {
        _rec_count64 = rows;
        patchRecordCount_();
    }
    return finishWrite_();
}

bool DbArea::stageBlankRow() {
    _recbuf = makeBlankRecord_();
    _del = _recbuf[0];
    return loadFieldsFromBuffer();
}

// A WRITE THAT FAILED MUST NOT HAPPEN LATER (2026-12-31). The stream buffer of
// libstdc++ and libc++ keeps the bytes a full disk refused, and the next seek or
// the close writes them after all: REPLACE said "write failed", and the value
// reached the file once there was room, with no lock held, over whatever another
// program had put there meanwhile. The stream also stayed failed, so GO and LIST
// went on showing the refused value. So: throw the bytes away and clear it.
bool DbArea::finishWrite_() {
    io().flush();
    if (io()) return true;
    dropUnwritten_();
    return false;
}

void DbArea::dropUnwritten_() {
#ifndef _MSC_VER
    // The Windows C runtime empties its buffer before it writes, so nothing
    // stays behind there; elsewhere the put area has to be emptied by hand.
    struct Buffer : std::filebuf {
        static void empty(std::filebuf& b) { (b.*(&Buffer::setp))(nullptr, nullptr); }
    };
    if (!_in_memory && _fp.is_open()) Buffer::empty(*_fp.rdbuf());
#endif
    io().clear();
}

// Take back an append that failed: the file ends where it did, so the next
// append does not start behind a piece of a row. `counted`: the header may have
// the new count already, so put the old one back. That is the number of rows in
// front of `pos`, not `rows`: another program may have added some that this
// area has not counted yet.
void DbArea::undoAppend_(std::streamoff pos, std::uint64_t rows, bool counted) noexcept {
    try {
        dropUnwritten_();
        _rec_count64 = rows;
        if (!_in_memory && pos > 0) {
            const auto end = static_cast<std::uintmax_t>(pos);
            std::error_code ec;
            const auto size = std::filesystem::file_size(_dbf_abs_path, ec);
            // Keep the byte the end-of-file mark goes in: a full disk still
            // takes a write inside the file. Without the mark, end at the rows.
            const bool longer = !ec && size > end + 1;
            if (longer) std::filesystem::resize_file(_dbf_abs_path, end + 1, ec);
            io().seekp(pos, std::ios::beg);
            io().put(static_cast<char>(0x1A));
            if (!finishWrite_() && longer) std::filesystem::resize_file(_dbf_abs_path, end, ec);
        }
        if (!counted) return;
        const auto at = static_cast<std::uint64_t>(pos);
        if (_record_length64 > 0 && at >= _data_start64)
            _rec_count64 = std::max(rows, (at - _data_start64) / _record_length64);
        patchRecordCount_();
        (void)finishWrite_();
    } catch (...) {}
}

// Patch the record count into the header (offset 4) and, for x64, the
// extension block, from _rec_count64. Does not flush.
void DbArea::patchRecordCount_() {
    // Mirror into legacy 32-bit field where possible.
    if (_rec_count64 > static_cast<std::uint64_t>(std::numeric_limits<int32_t>::max())) {
        _hdr.num_of_recs = std::numeric_limits<int32_t>::max();
    } else {
        _hdr.num_of_recs = static_cast<int32_t>(_rec_count64);
    }

    // Do not rewrite the entire 32-byte header through HeaderRec for VFP/x64.
    // That would clobber dialect-specific tail bytes.
    // Patch the common 32-bit record count at offset 4.
    io().clear();
    // Little-endian on every host (AIF-186 M-b); offset 4 is HeaderRec.num_of_recs
    // in src/formats/spec/dbf_header.json.
    io().seekp(static_cast<std::streamoff>(offsetof(HeaderRec, num_of_recs)), std::ios::beg);
    {
        unsigned char rc[4];
        le::store_i32(rc, _hdr.num_of_recs);
        io().write(reinterpret_cast<const char*>(rc), sizeof(rc));
    }

    // x64 dialect also keeps the authoritative record count in the extension block
    // immediately after the 32-byte VFP-style header.
    //
    // autoq_next is NOT stored here. Since 2026-12-25 PT (AUTOINC step A1)
    // it is live for a table's one-field PRIMARY key, and its store-back is
    // storeAutoQNext64() below, called only by the key planner under the
    // append lock (row_key_plan.cpp identity_next). Writing it on every
    // header flush would write back a stale copy over a newer value.
    if (_dbf_version_byte == DBF_VERSION_64) {
        const std::uint64_t rc64 = _rec_count64;
        io().seekp(static_cast<std::streamoff>(sizeof(VfpHeader)) +
                      static_cast<std::streamoff>(offsetof(LargeHeaderExtension, record_count)),
                  std::ios::beg);
        unsigned char rb[8];
        le::store_u64(rb, rc64);   // AIF-186 M-b: little-endian on every host
        io().write(reinterpret_cast<const char*>(rb), sizeof(rb));
    }

}

bool DbArea::adoptGrownRecordCount() {
    if (!isOpen()) return false;
    const bool x64 = _dbf_version_byte == DBF_VERSION_64;
    const std::streamoff at = x64
        ? static_cast<std::streamoff>(sizeof(VfpHeader)) +
              static_cast<std::streamoff>(offsetof(LargeHeaderExtension, record_count))
        : static_cast<std::streamoff>(offsetof(HeaderRec, num_of_recs));
    unsigned char b[8] = {};
    io().clear();
    io().seekg(at, std::ios::beg);
    io().read(reinterpret_cast<char*>(b), x64 ? 8 : 4);
    if (!io()) { io().clear(); return false; }
    std::uint64_t count = 0;
    if (x64) {
        count = le::load_u64(b);
    } else {
        const std::int32_t n = le::load_i32(b);
        count = n > 0 ? static_cast<std::uint64_t>(n) : 0;
    }
    if (count <= _rec_count64) return false;
    _rec_count64 = count;
    _hdr.num_of_recs = static_cast<std::int32_t>(std::min<std::uint64_t>(
        count, static_cast<std::uint64_t>(std::numeric_limits<int32_t>::max())));
    return true;
}

// ---- Write generation (columnar C1a, CS-d; owner approved 2026-12-18 PT) ----
//
// LargeHeaderExtension::write_generation is how a column copy (.xcol) built at
// generation G learns the table changed: the SQLite file-change-counter idea.
// It moves ONCE PER OPEN that writes row bytes, at the first write, not per
// row: the cost is one 8-byte header write per writing session.
//
// ORDER: the bump is written and flushed BEFORE the row bytes it covers. A
// crash between the two then leaves a copy marked stale for nothing (harmless)
// rather than a changed table whose copy still looks fresh (wrong answers).
//
// If the header cannot be read or written the bump is skipped and retried at
// the next write; the copy's other stamps (modified time, size, record count)
// still apply. Classic and VFP tables have no slot: nothing happens.
void DbArea::bumpWriteGeneration_() {
    if (_gen_bumped || isReadOnly() || _dbf_version_byte != DBF_VERSION_64) return;
    const std::streamoff at =
        static_cast<std::streamoff>(sizeof(VfpHeader)) +
        static_cast<std::streamoff>(offsetof(LargeHeaderExtension, write_generation));
    unsigned char b[8] = {};
    io().clear();
    io().seekg(at, std::ios::beg);
    io().read(reinterpret_cast<char*>(b), sizeof(b));
    if (!io()) { io().clear(); return; }
    le::store_u64(b, le::load_u64(b) + 1);   // AIF-186 M-b: little-endian on every host
    io().seekp(at, std::ios::beg);
    io().write(reinterpret_cast<const char*>(b), sizeof(b));
    if (!finishWrite_()) return;
    _gen_bumped = true;
    write_hooks::session_start(*this, le::load_u64(b));   // C3a (CS-h)
}

// See the declaration. Only the 32 bytes that hold the flags and the two numbers are read, through
// the area's own stream, as the write generation is. A header that cannot be read allows nothing.
bool DbArea::mayWriteNow() noexcept {
    if (_read_only) return false;
    if (_dbf_version_byte == DBF_VERSION_64 && isOpen() && !_rule_asked) {
        try {
            constexpr std::size_t from = sizeof(VfpHeader) + offsetof(LargeHeaderExtension, table_flags);
            unsigned char h[sizeof(VfpHeader) + sizeof(LargeHeaderExtension)] = {};
            h[0] = DBF_VERSION_64;
            io().clear();
            io().seekg(static_cast<std::streamoff>(from), std::ios::beg);
            io().read(reinterpret_cast<char*>(h + from), static_cast<std::streamsize>(sizeof(h) - from));
            const bool whole = static_cast<bool>(io());
            io().clear();
            _rule_read = whole;
            if (!whole) return false;
            _protect = protect::in_header(h, sizeof(h));
        } catch (...) {
            _rule_read = false;
            return false;
        }
    }
    return !isReadOnly();
}

std::uint64_t DbArea::writeGeneration() {
    if (_dbf_version_byte != DBF_VERSION_64) return 0;
    const std::streamoff at =
        static_cast<std::streamoff>(sizeof(VfpHeader)) +
        static_cast<std::streamoff>(offsetof(LargeHeaderExtension, write_generation));
    unsigned char b[8] = {};
    io().clear();
    io().seekg(at, std::ios::beg);
    io().read(reinterpret_cast<char*>(b), sizeof(b));
    if (!io()) { io().clear(); return 0; }
    io().clear();
    return le::load_u64(b);
}

// ---- One-field PRIMARY key counter (AUTOINC plan, x64 step, 2026-12-25 PT) --
//
// autoq_next and table_flags are read and written in place at their own
// offsetof, never through a whole-header rewrite, so dialect tail bytes and
// the other extension fields are left alone. See DBF64_FLAG_AUTOQ_LIVE.
bool DbArea::readAutoQNext64(std::uint64_t& next, bool& live) {
    next = 0;
    live = false;
    if (_dbf_version_byte != DBF_VERSION_64) return false;
    const std::streamoff base = static_cast<std::streamoff>(sizeof(VfpHeader));
    unsigned char q[8] = {};
    unsigned char f[4] = {};
    io().clear();
    io().seekg(base + static_cast<std::streamoff>(offsetof(LargeHeaderExtension, autoq_next)), std::ios::beg);
    io().read(reinterpret_cast<char*>(q), sizeof(q));
    if (!io()) { io().clear(); return false; }
    io().seekg(base + static_cast<std::streamoff>(offsetof(LargeHeaderExtension, table_flags)), std::ios::beg);
    io().read(reinterpret_cast<char*>(f), sizeof(f));
    if (!io()) { io().clear(); return false; }
    io().clear();
    const std::uint32_t tf = le::load_u32(f);
    live = (tf & DBF64_FLAG_AUTOQ_LIVE) != 0 && le::load_u64(q) >= 1;
    next = live ? le::load_u64(q) : 0;
    return true;
}

bool DbArea::storeAutoQNext64(std::uint64_t next) {
    if (!mayWriteNow() || _dbf_version_byte != DBF_VERSION_64 || next == 0) return false;
    const std::streamoff base = static_cast<std::streamoff>(sizeof(VfpHeader));
    const std::streamoff flags_at = base + static_cast<std::streamoff>(offsetof(LargeHeaderExtension, table_flags));
    unsigned char f[4] = {};
    io().clear();
    io().seekg(flags_at, std::ios::beg);
    io().read(reinterpret_cast<char*>(f), sizeof(f));
    if (!io()) { io().clear(); return false; }
    // The counter first, then the flag that makes it mean something: a crash
    // between the two leaves a counter nobody reads, never a live flag over a
    // stale value.
    unsigned char q[8];
    le::store_u64(q, next);
    io().clear();
    io().seekp(base + static_cast<std::streamoff>(offsetof(LargeHeaderExtension, autoq_next)), std::ios::beg);
    io().write(reinterpret_cast<const char*>(q), sizeof(q));
    if (!finishWrite_()) return false;
    const std::uint32_t tf = le::load_u32(f);
    if ((tf & DBF64_FLAG_AUTOQ_LIVE) == 0) {
        le::store_u32(f, tf | DBF64_FLAG_AUTOQ_LIVE);
        io().seekp(flags_at, std::ios::beg);
        io().write(reinterpret_cast<const char*>(f), sizeof(f));
        if (!finishWrite_()) return false;
    }
    _autoq_next64 = next;
    _table_flags |= DBF64_FLAG_AUTOQ_LIVE;
    _x64_table_flags |= DBF64_FLAG_AUTOQ_LIVE;
    return true;
}

bool DbArea::appendBlank() {
    if (!mayWriteNow()) return false;
    // Empty freshly-opened tables can leave the stream in fail/eof state because
    // open() positions to BOF when num_of_recs == 0.
    io().clear();

    const std::vector<char> blank = makeBlankRecord_();

    bumpWriteGeneration_();   // C1a: before the row bytes (see the helper)
    const std::streamoff recPos = findAppendPos_();

    io().seekp(recPos, std::ios::beg);
    io().write(blank.data(), static_cast<std::streamsize>(blank.size()));

    const char eof = static_cast<char>(0x1A);
    io().write(&eof, 1);

    const std::uint64_t rows_before = _rec_count64;
    if (!finishWrite_()) {
        undoAppend_(recPos, rows_before, false);
        return false;
    }

    // Runtime truth first.
    //
    // The new record's number comes from WHERE it was written, not only from
    // this area's in-memory count (record-level writers, R2 2026-12-19 PT).
    // Another process may have appended since this area last read the header
    // (two writers on one table, each committing under the commit fence); the
    // append position is the file end, so counting from memory alone named
    // the OTHER writer's row as ours and the field writes overwrote it.
    // Never smaller than the old rule, so a table whose file is shorter than
    // its header count behaves as before.
    {
        std::uint64_t next = _rec_count64 + 1;
        const std::uint64_t ds = _data_start64;
        const std::uint64_t rl = _record_length64;
        if (rl > 0 && recPos >= 0 && static_cast<std::uint64_t>(recPos) >= ds &&
            (static_cast<std::uint64_t>(recPos) - ds) % rl == 0) {
            const std::uint64_t at = (static_cast<std::uint64_t>(recPos) - ds) / rl + 1;
            if (at > next) next = at;
        }
        _rec_count64 = next;
    }

    // The header and (x64) extension counts, patched in place (patchRecordCount_).
    patchRecordCount_();

    if (!finishWrite_()) {
        undoAppend_(recPos, rows_before, true);
        return false;
    }

    io().clear();

    // Defensive reset: do not let the previous current record leak into the
    // newly appended blank row if the decode path is imperfect.
    _recbuf.assign(checked_record_buffer_size_(*this), ' ');
    _fd.assign(_fields.size() + 1, std::string{});
    _fd_snapshot.assign(_fields.size() + 1, std::string{});
    _fd_null.assign(_fields.size() + 1, char{0});   // lockstep with _fd
    _del = NOT_DELETED;

    const bool ok = gotoRec64(_rec_count64);

    // NOTE:
    // DbArea should not perform command-policy index mutation on its own.
    // APPEND/DELETE/RECALL lifecycle belongs to command/index-management policy.
    // Keep DbArea focused on table/session truth.

    return ok;
}

// ---- Bulk append (OI-088, 2026-12-12) --------------------------------------
//
// WHY IT EXISTS. IMPORTSQL appended one row at a time: appendBlank() (seek to
// the end, re-read the last byte, write a blank and the EOF mark, patch both
// record counts, flush), two reads back, then writeCurrent() (seek, write the
// row again, flush). Measured on Grimwood 2026-12-12 (TPC-E-derived stand-in):
// about 0.8 ms per row on Windows, 201 of 212 s of the build, 67x Linux.
//
// WHAT IT DOES. Each row is staged from the SAME blank bytes appendBlank()
// writes (makeBlankRecord_), the caller sets fields exactly as it would after
// appendBlank()+readCurrent(), and storeFieldsToBuffer() encodes it -- the one
// encoder every write uses. The encoded rows go into a memory chunk that is
// written sequentially; after each chunk the EOF mark is written and both
// record counts are patched once, so a crash leaves a consistent table holding
// every row up to the last whole chunk. The bytes on disk are the bytes the
// per-row path writes; the IMPORTSQL_BULK spec compares the two.
//
// WHAT IT DOES NOT DO: memo payloads (a memo field's slot is written by the
// memo store, so a caller must not use this for a table with memo fields), key
// minting, index maintenance, triggers. The caller decides eligibility and
// holds the table fence.
static constexpr std::size_t kBulkChunkBytes = 4u * 1024u * 1024u;

bool DbArea::bulkAppendBegin(std::size_t chunk_bytes) {
    if (!mayWriteNow() || _bulk_active) return false;
    _bulk_chunk = chunk_bytes ? chunk_bytes : kBulkChunkBytes;
    io().clear();
    _bulk_blank = makeBlankRecord_();
    _bulk_pos = findAppendPos_();
    if (!io()) { io().clear(); return false; }
    _bulk_buf.clear();
    _bulk_buf.reserve(_bulk_chunk + _bulk_blank.size());
    _bulk_pending = 0;
    _bulk_active = true;
    return true;
}

bool DbArea::bulkAppendStageRow() {
    if (!_bulk_active) return false;
    // The state appendBlank()+readCurrent() leaves for a new row.
    _recbuf = _bulk_blank;
    _del = _recbuf[0];
    return loadFieldsFromBuffer();
}

bool DbArea::bulkAppendFlushChunk_() {
    if (_bulk_pending == 0) return true;
    // A classic or VFP header holds the record count in 32 bits, and
    // patchRecordCount_() clamps it there; only x64 carries the 64-bit count.
    // Refuse the chunk whole, before a byte of it is written, rather than land
    // rows the header cannot count (2026-12-14 PT, bulk-write lane ruling B-a).
    if (_dbf_version_byte != DBF_VERSION_64 &&
        _rec_count64 + _bulk_pending >
            static_cast<std::uint64_t>(std::numeric_limits<int32_t>::max())) {
        return false;
    }
    bumpWriteGeneration_();   // C1a: before the row bytes (see the helper)
    io().clear();
    io().seekp(_bulk_pos, std::ios::beg);
    io().write(_bulk_buf.data(), static_cast<std::streamsize>(_bulk_buf.size()));
    const char eof = static_cast<char>(0x1A);
    io().write(&eof, 1);
    const std::streamoff at = _bulk_pos;
    const std::uint64_t rows_before = _rec_count64;
    if (!finishWrite_()) {
        undoAppend_(at, rows_before, false);
        return false;
    }

    _bulk_pos += static_cast<std::streamoff>(_bulk_buf.size());
    _rec_count64 += _bulk_pending;
    patchRecordCount_();
    if (!finishWrite_()) {
        undoAppend_(at, rows_before, true);
        _bulk_pos = at;
        return false;
    }

    _bulk_buf.clear();
    _bulk_pending = 0;
    return true;
}

bool DbArea::bulkAppendCommitRow(bool deleted) {
    if (!_bulk_active) return false;
    // storeFieldsToBuffer() writes _del into byte 0, so the flag is set here:
    // the same byte deleteCurrent() writes after the per-row append.
    _del = deleted ? IS_DELETED : NOT_DELETED;
    storeFieldsToBuffer();
    _bulk_buf.insert(_bulk_buf.end(), _recbuf.begin(), _recbuf.end());
    ++_bulk_pending;
    if (_bulk_buf.size() >= _bulk_chunk) return bulkAppendFlushChunk_();
    return true;
}

bool DbArea::bulkAppendEnd() {
    if (!_bulk_active) return false;
    const bool flushed = bulkAppendFlushChunk_();
    _bulk_active = false;
    _bulk_buf.clear();
    _bulk_buf.shrink_to_fit();
    _bulk_pending = 0;
    io().clear();
    if (!flushed) return false;
    // Leave the cursor where the per-row path leaves it: on the last row, loaded.
    if (_rec_count64 == 0) return true;
    if (!gotoRec64(_rec_count64)) return false;
    return readCurrent();
}

bool DbArea::deleteCurrent() {
    if (isReadOnly()) return false;
    if (_crn64 == 0 || _on_new_row || _crn64 > _rec_count64) return false;   // none, or EOF position
    _del = IS_DELETED;

    // NOTE:
    // DbArea no longer updates indexes implicitly here.
    // Higher-level command paths own index mutation policy.
    return writeCurrent();
}

// AIF-178 F-1. See the declaration. Mirrors deleteCurrent exactly.
bool DbArea::recallCurrent() {
    if (isReadOnly()) return false;
    if (_crn64 == 0 || _on_new_row || _crn64 > _rec_count64) return false;   // none, or EOF position
    _del = NOT_DELETED;
    return writeCurrent();
}

XBaseEngine::XBaseEngine() {
    // AIF-120 I1.1. The slot index is a property of the ARRAY POSITION, not of
    // whatever table is later opened in it, so it is stamped once here and
    // never cleared -- close() deliberately leaves it alone. This is the whole
    // reason slot_of_area() can stop scanning: the answer was always knowable
    // at construction and simply had nowhere to live.
    for (std::size_t i = 0; i < _areas.size(); ++i) {
        _areas[i] = std::make_unique<DbArea>();
        _areas[i]->setEngineSlot(static_cast<int32_t>(i));
    }
}

} // namespace xbase
