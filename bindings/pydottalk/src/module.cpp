// @dottalk.file v1
// subsystem: bindings
// layer: glue
// owns: pydottalk python extension module (pydottalk.cp312-win_amd64.pyd): record-level DbArea API incl. get_memo_text_strict, get_blob/set_blob
// project: project.x64base.runtime
// lane: AIF-119
// owner: member.derald
// status: supported
//
// @dottalk.contract PYTHON_BINDING_TRUST_CONTRACT_V1
// trust: caller-is-boundary (first-party, in-tree)
// mutates: dbf-records
// locking: inherited-from-dbarea
//
// TRUST POSTURE -- declared 2026-08-17, owner ruling.
//   This module is TRUSTED. Anyone who can `import pydottalk` can read and write
//   the tables the process can reach, and that is intended: first-party binding,
//   first-party engine, maintainer's own tree. An identity check here would guard
//   nothing, because the caller already holds the interpreter and the filesystem.
//
//   It is written down because UNDECLARED trust is indistinguishable from an
//   oversight. Every other write surface here carries a boundary -- the console
//   has a write token, the CLI has cmd_security and the AIF-075 gate, the BBS
//   refuses unauthenticated sessions -- so a reader finding none here would
//   reasonably assume it was forgotten.
//
// LOCKING IS INHERITED. DO NOT ADD ANY.
//   Writes go through xbase::DbArea, and src/xbase/dbarea.cpp:253 calls
//   xbase::locks::try_lock_record before writing (released at 275). This module
//   is a well-behaved third participant alongside dottalkpp and dottalk_bbsd,
//   which share the same on-disk store with no IPC. Adding a lock here would
//   double-lock the engine's own acquisition.
//
// WHERE TRUSTED STOPS -- each needs a new ruling, not an extension of this one:
//   shipping the .pyd outside this tree; exposing it over a network; and
//   command-shell execution (OI-005 -- trusted for data writes does not imply
//   trusted for arbitrary commands, because the blast radius differs in kind).
//   Contract: docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace py = pybind11;
namespace fs = std::filesystem;

#if defined(HAVE_XBASE)
  #include "xbase.hpp"
  #include "xbase_64.hpp"
  #include "xbase/x64_memo_slot.hpp"   // DQ-0084: type_uses_object_store
  #include "xbase_field_getters.hpp"
  #include "memo/memo_auto.hpp"
  #include "memo/memostore.hpp"
  #include "memo/memo_text_strict.hpp"
  #include "xbase/x64_blob_limits.hpp"   // DQ-0084 B4: SET BLOBMAX
#endif

static std::string pydottalk_version()
{
    return "pydottalk 0.5.0";
}

static std::string ping(const std::string& name)
{
    return "hello, " + name;
}

static std::vector<std::string> list_dbf(const std::string& dir)
{
    std::vector<std::string> out;
    fs::path base = fs::u8path(dir);
    if (!fs::exists(base) || !fs::is_directory(base)) return out;

    for (auto& e : fs::directory_iterator(base)) {
        if (!e.is_regular_file()) continue;
        auto ext = e.path().extension().string();
        for (auto& c : ext) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));
        if (ext == ".dbf") out.push_back(e.path().string());
    }
    return out;
}

#if defined(HAVE_XBASE)
static std::string resolve_abs_path(const std::string& path)
{
    fs::path p = fs::u8path(path);
    return fs::absolute(p).lexically_normal().string();
}

static py::list fields_as_dict_list(const xbase::DbArea& A)
{
    py::list out;
    const auto& defs = A.fields();
    for (const auto& f : defs) {
        py::dict d;
        d["name"]     = f.name;
        d["type"]     = std::string(1, f.type);
        d["length"]   = static_cast<int>(f.length);
        d["decimals"] = static_cast<int>(f.decimals);
        out.append(d);
    }
    return out;
}

static bool area_has_memo_fields(const xbase::DbArea& area)
{
    // DQ-0084 B0: a BLOB (W) table needs the object store too.
    const bool is_x64 = (area.versionByte() == xbase::DBF_VERSION_64);
    for (const auto& f : area.fields()) {
        if (xbase::type_uses_object_store(f.type, is_x64)) {
            return true;
        }
    }
    return false;
}

static void pydottalk_open_with_memo(xbase::DbArea& area, const std::string& abs_path)
{
    area.open(abs_path);

    std::string err;
    if (!cli_memo::memo_auto_on_use(area, abs_path, area_has_memo_fields(area), err)) {
        area.close();
        throw std::runtime_error("memo_auto_on_use failed: " + err);
    }
}

static void pydottalk_close_with_memo(xbase::DbArea& area)
{
    cli_memo::memo_auto_on_close(area);
    area.close();
}

// DQ-0084 B4: the binding used to keep its own copy of is_x64_memo_field here.
// Since B0 the shared one in xbase/x64_memo_slot.hpp (same meaning: an x64 M(8)
// object-id slot) is found by argument lookup too, and the two were ambiguous,
// so the binding stopped compiling. It now uses the shared one only.
using xbase::is_x64_memo_field;

static std::uint64_t parse_u64_or_zero(const std::string& s)
{
    if (s.empty()) return 0;
    try {
        std::size_t used = 0;
        const unsigned long long v = std::stoull(s, &used, 10);
        if (used != s.size()) return 0;
        return static_cast<std::uint64_t>(v);
    } catch (...) {
        return 0;
    }
}

static dottalk::memo::MemoStore* memo_store_for_area(xbase::DbArea& area) noexcept
{
    auto* backend = cli_memo::memo_backend_for(area);
    if (!backend) return nullptr;
    return dynamic_cast<dottalk::memo::MemoStore*>(backend);
}

static std::string get_logical_field_text(xbase::DbArea& area, int field1)
{
    if (field1 <= 0) return {};

    if (!is_x64_memo_field(area, field1)) {
        return xfg::rtrim_copy(area.get(field1));
    }

    const std::uint64_t oid = parse_u64_or_zero(area.get(field1));
    if (!oid) return {};

    auto* store = memo_store_for_area(area);
    if (!store) return {};

    std::string txt;
    if (!store->get_text_id(oid, txt, nullptr)) return {};
    return txt;
}

// DQ-0084 B4 (ruling B-n): a BLOB (W) field's value is Python bytes, b"" for
// the empty BLOB, None for NULL -- never str. One reader (read_blob_strict_by_id,
// the one the CLI uses); an unreadable object raises, naming record and field.
static py::object blob_value(xbase::DbArea& area, int field1)
{
    if (area.fieldIsNullFromBuffer(field1)) return py::none();
    std::string bytes;
    std::string why;
    if (dottalk::memo::read_blob_strict_by_id(memo_store_for_area(area),
                                              parse_u64_or_zero(area.get(field1)), bytes, why)
        != dottalk::memo::StrictBlobAnswer::Bytes) {
        const auto& f = area.fields()[static_cast<std::size_t>(field1 - 1)];
        throw std::runtime_error("BLOB refused at recno " + std::to_string(area.recno()) +
                                 ", field " + f.name + ": " + why);
    }
    return py::bytes(bytes);
}

static int blob_field_or_throw(xbase::DbArea& area, const std::string& name)
{
    const int idx0 = xfg::resolve_field_index_std(area, name);
    if (idx0 < 0) throw py::key_error("field not found: " + name);
    if (!xbase::is_x64_blob_field(area, idx0 + 1))
        throw std::runtime_error("field is not a BLOB (x64 type W): " + name);
    return idx0 + 1;
}

// Stores `data` (bytes or bytearray; None = NULL) in the current record's BLOB
// field through the writer APPEND MEMO and REPLACE use (store_blob_bytes:
// copy-on-write, SET BLOBMAX), then writes the record. Text is refused.
static void set_blob_value(xbase::DbArea& area, const std::string& name, const py::object& data)
{
    const int field1 = blob_field_or_throw(area, name);
    if (area.recno() < 1 || area.recno() > area.recCount())
        throw std::runtime_error("set_blob: no current record");
    std::string err;
    if (data.is_none()) {
        if (!area.replaceFieldNull(field1, true, &err))
            throw std::runtime_error("set_blob: field " + name + " cannot be NULL" +
                                     (err.empty() ? std::string() : ": " + err));
        return;
    }
    std::string bytes;
    if (py::isinstance<py::bytes>(data)) bytes = data.cast<std::string>();
    else if (py::isinstance<py::bytearray>(data))
        bytes.assign(PyByteArray_AsString(data.ptr()),
                     static_cast<std::size_t>(PyByteArray_Size(data.ptr())));
    else throw py::type_error("set_blob: field " + name + " takes bytes or bytearray (text is not bytes)");
    std::uint64_t old_id = parse_u64_or_zero(area.get(field1));
    if (area.fieldIsNullFromBuffer(field1)) old_id = 0;
    const std::uint64_t limit = xbase::x64_blob_max_bytes();
    std::string stored;
    std::string why;
    switch (dottalk::memo::store_blob_bytes(memo_store_for_area(area), old_id, bytes, limit, stored, why)) {
        case dottalk::memo::BlobStoreAnswer::Stored: break;
        case dottalk::memo::BlobStoreAnswer::OverLimit:
            throw std::runtime_error("set_blob: the value is " + std::to_string(bytes.size()) +
                                     " bytes, over the BLOB limit of " + std::to_string(limit) + " bytes");
        default:
            throw std::runtime_error("set_blob: " + why);
    }
    if (!area.replaceFieldStored(field1, stored, &err))
        throw std::runtime_error("set_blob: record write failed" + (err.empty() ? std::string() : ": " + err));
}

// The raw setters write a field's stored slot. For a BLOB that slot is an
// object id, so text there would point at nothing (or at another object):
// refused, the way REPLACE refuses text into a BLOB.
static void refuse_text_into_blob(xbase::DbArea& area, int field1, const char* who)
{
    if (!xbase::is_x64_blob_field(area, field1)) return;
    const auto& f = area.fields()[static_cast<std::size_t>(field1 - 1)];
    throw py::type_error(std::string(who) + ": " + f.name +
                         " is a BLOB (x64 type W); text is not bytes, use set_blob");
}

static py::dict read_record_dict(xbase::DbArea& area)
{
    if (!area.readCurrent()) {
        throw std::runtime_error("readCurrent failed");
    }

    py::dict out;
    const auto& defs = area.fields();
    for (std::size_t i = 0; i < defs.size(); ++i) {
        const int field1 = static_cast<int>(i) + 1;
        if (xbase::is_x64_blob_field(area, field1))
            out[py::str(defs[i].name)] = blob_value(area, field1);
        else
            out[py::str(defs[i].name)] = get_logical_field_text(area, field1);
    }
    return out;
}

static py::list scan_records_list(xbase::DbArea& area, bool skip_deleted)
{
    py::list rows;
    if (!area.top()) {
        return rows;
    }

    for (;;) {
        if (!skip_deleted || !area.isDeleted()) {
            rows.append(read_record_dict(area));
        }

        if (area.eof()) {
            break;
        }
        if (!area.skip(1)) {
            break;
        }
    }

    return rows;
}
#endif

PYBIND11_MODULE(pydottalk, m)
{
    m.doc() = "DotTalk++ Python bindings (canonical: xbase::DbArea).";

    m.def("version", &pydottalk_version);
    m.def("ping", &ping, py::arg("name") = "world");
    m.def("list_dbf", &list_dbf, py::arg("directory"));
#if defined(HAVE_XBASE)
    // DQ-0084 B4: SET BLOBMAX for this process. set_blob_max(None) = SET BLOBMAX DEFAULT.
    m.def("blob_max", []() { return xbase::x64_blob_max_bytes(); });
    m.def("set_blob_max", [](const py::object& n) {
        if (n.is_none()) { xbase::reset_x64_blob_max_bytes(); return; }
        const auto v = n.cast<std::uint64_t>();
        if (!xbase::set_x64_blob_max_bytes(v))
            throw py::value_error("set_blob_max: " + std::to_string(v) + " is outside 1.." +
                                  std::to_string(xbase::X64_BLOB_HARD_MAX_BYTES) + " bytes");
    }, py::arg("n"));
#endif

#if !defined(HAVE_XBASE)
    m.attr("HAVE_XBASE") = py::bool_(false);
    return;
#else
    m.attr("HAVE_XBASE") = py::bool_(true);

    py::module_ mx = m.def_submodule("xbase", "xbase engine bindings (DbArea is canonical).");

    py::enum_<xbase::DbArea::MemoKind>(mx, "MemoKind")
        .value("NONE", xbase::DbArea::MemoKind::NONE)
        .value("FPT",  xbase::DbArea::MemoKind::FPT)
        .value("DBT",  xbase::DbArea::MemoKind::DBT)
        .export_values();

    py::class_<xbase::DbArea>(mx, "DbArea")
        .def(py::init<>())

        // lifecycle
        .def("open", [](xbase::DbArea& self, const std::string& path) {
            pydottalk_open_with_memo(self, resolve_abs_path(path));
        }, py::arg("path"))
        .def("close", [](xbase::DbArea& self) {
            pydottalk_close_with_memo(self);
        })
        .def("isOpen", &xbase::DbArea::isOpen)
        .def("is_open", &xbase::DbArea::isOpen)

        // deleted flag
        .def("isDeleted", &xbase::DbArea::isDeleted)
        .def("is_deleted", &xbase::DbArea::isDeleted)

        // navigation
        .def("gotoRec", &xbase::DbArea::gotoRec, py::arg("recno"))
        .def("goto_rec", &xbase::DbArea::gotoRec, py::arg("recno"))
        .def("top", &xbase::DbArea::top)
        .def("bottom", &xbase::DbArea::bottom)
        .def("skip", &xbase::DbArea::skip, py::arg("delta"))

        // record I/O
        .def("readCurrent", &xbase::DbArea::readCurrent)
        .def("read_current", &xbase::DbArea::readCurrent)
        .def("writeCurrent", &xbase::DbArea::writeCurrent)
        .def("write_current", &xbase::DbArea::writeCurrent)
        .def("appendBlank", &xbase::DbArea::appendBlank)
        .def("append_blank", &xbase::DbArea::appendBlank)
        .def("deleteCurrent", &xbase::DbArea::deleteCurrent)
        .def("delete_current", &xbase::DbArea::deleteCurrent)

        // schema/fields
        .def("fields", [](const xbase::DbArea& self) { return fields_as_dict_list(self); })
        .def("fieldCount", &xbase::DbArea::fieldCount)
        .def("field_count", &xbase::DbArea::fieldCount)
        .def("get", &xbase::DbArea::get, py::arg("idx1"))
        .def("set", [](xbase::DbArea& self, int idx1, const std::string& value) {
            refuse_text_into_blob(self, idx1, "set");
            return self.set(idx1, value);
        }, py::arg("idx1"), py::arg("value"))
        .def("get_field", [](xbase::DbArea& self, const std::string& name) -> py::object {
            const int idx0 = xfg::resolve_field_index_std(self, name);
            if (idx0 < 0) {
                throw py::key_error("field not found: " + name);
            }
            if (xbase::is_x64_blob_field(self, idx0 + 1)) return blob_value(self, idx0 + 1);
            return py::str(get_logical_field_text(self, idx0 + 1));
        }, py::arg("name"))
        .def("set_field", [](xbase::DbArea& self, const std::string& name, const std::string& value) {
            const int idx0 = xfg::resolve_field_index_std(self, name);
            if (idx0 < 0) {
                throw py::key_error("field not found: " + name);
            }
            refuse_text_into_blob(self, idx0 + 1, "set_field");
            if (!self.set(idx0 + 1, value)) {
                throw std::runtime_error("set_field failed for: " + name);
            }
        }, py::arg("name"), py::arg("value"))
        .def("get_memo_text", [](xbase::DbArea& self, const std::string& name) -> py::object {
            const int idx0 = xfg::resolve_field_index_std(self, name);
            if (idx0 < 0) {
                throw py::key_error("field not found: " + name);
            }
            const int field1 = idx0 + 1;
            const auto& f = self.fields()[static_cast<std::size_t>(idx0)];
            if (f.type != 'M' && f.type != 'm') {
                throw std::runtime_error("field is not memo type: " + name);
            }
            const std::string text = get_logical_field_text(self, field1);
            if (text.empty() && self.get(field1).empty()) {
                return py::none();
            }
            return py::str(text);
        }, py::arg("name"))
        // STRICT MEMO READ (AIF-206 ruling F-j, 2026-12-15). get_memo_text
        // answers "" when the memo backend is missing or the object cannot be
        // read, so a converter cannot tell a blank memo from a lost one. This
        // one returns the text ("" for a blank or never-written memo) and
        // RAISES RuntimeError, naming the reason, for anything it cannot read
        // as text: no backend, an unreadable or binary object. x64 memo fields
        // only; a FoxPro/dBASE memo field raises rather than guessing.
        .def("get_memo_text_strict", [](xbase::DbArea& self, const std::string& name) -> std::string {
            const int idx0 = xfg::resolve_field_index_std(self, name);
            if (idx0 < 0) {
                throw py::key_error("field not found: " + name);
            }
            const int field1 = idx0 + 1;
            const auto& f = self.fields()[static_cast<std::size_t>(idx0)];
            if (f.type != 'M' && f.type != 'm') {
                throw std::runtime_error("field is not memo type: " + name);
            }
            if (!is_x64_memo_field(self, field1)) {
                throw std::runtime_error("strict memo read covers x64 memo fields only: " + name);
            }
            std::string text;
            std::string reason;
            if (dottalk::memo::read_text_strict_by_id(memo_store_for_area(self),
                                                      parse_u64_or_zero(self.get(field1)),
                                                      text, reason)
                != dottalk::memo::StrictTextAnswer::Text) {
                throw std::runtime_error("memo refused at recno " + std::to_string(self.recno()) +
                                         ", field " + name + ": " + reason);
            }
            return text;
        }, py::arg("name"))
        // BLOB (DQ-0084 B4, ruling B-n): bytes in, bytes out; None is NULL.
        .def("get_blob", [](xbase::DbArea& self, const std::string& name) -> py::object {
            const int field1 = blob_field_or_throw(self, name);
            return blob_value(self, field1);
        }, py::arg("name"))
        .def("set_blob", &set_blob_value, py::arg("name"), py::arg("data"))
        .def("read_record", &read_record_dict)
        .def("scan_records", &scan_records_list,
             py::arg("skip_deleted") = true)

        // info
        .def("recno", &xbase::DbArea::recno)
        .def("recCount", &xbase::DbArea::recCount)
        .def("rec_count", &xbase::DbArea::recCount)
        .def("bof", &xbase::DbArea::bof)
        .def("eof", &xbase::DbArea::eof)
        .def("recLength", &xbase::DbArea::recLength)
        .def("rec_length", &xbase::DbArea::recLength)
        .def("recordLength", &xbase::DbArea::recordLength)
        .def("cpr", &xbase::DbArea::cpr)

        // canonical identity
        .def("filename", &xbase::DbArea::filename)
        .def("dbfDir", &xbase::DbArea::dbfDir)
        .def("dbf_dir", &xbase::DbArea::dbfDir)
        .def("dbfBasename", &xbase::DbArea::dbfBasename)
        .def("dbf_basename", &xbase::DbArea::dbfBasename)
        .def("logicalName", &xbase::DbArea::logicalName)
        .def("logical_name", &xbase::DbArea::logicalName)
        .def("name", &xbase::DbArea::name)

        // memo facts
        .def("memoPath", &xbase::DbArea::memoPath)
        .def("memo_path", &xbase::DbArea::memoPath)
        .def("memoKind", &xbase::DbArea::memoKind)
        .def("memo_kind", &xbase::DbArea::memoKind)

        // x64 introspection
        .def("version_byte", &xbase::DbArea::versionByte)
        .def("table_flags", &xbase::DbArea::tableFlags)
        .def("area_kind", &xbase::DbArea::kind);

    // convenience alias
    m.attr("Dbf") = mx.attr("DbArea");
#endif
}
