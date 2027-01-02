// @dottalk.file v1
// subsystem: session
// layer: adapter
// owns: connection-owned native cursors, DML context and transaction (shared session library)
// project: project.x64base.odbc
// lane: AIF-203
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#include "session/session.hpp"
#include "xbase.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "xbase/fpt_reader.hpp"
#include "xbase_64.hpp"
#include "memo/memostore.hpp"
#include "memo/memo_auto.hpp"   // WM-10: a write table's memo store, as CLI USE binds it
#include "sqlsel/dml_context.hpp"
#include "common/path_state.hpp"
#include "common/path_resolver.hpp"   // WM-14: a .cdx's LMDB env
#include "cli/table_state.hpp"
#include "cli/display_catalog_read.hpp"   // AIF-201 U5a: stored caption/help
#include "cli/key_catalog.hpp"            // DQ-0149: unique_keys
#include "cli/new_row.hpp"                // AIF-184 RD3: column_def
#include "xindex/attach.hpp"
#include "xindex/index_manager.hpp"
#include "cnx/cnx.hpp"
#include "cdx/cdx_meta.hpp"   // WM-14: an LMDB index's needs-rebuild mark
#include <iostream>
#include <sstream>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <bit>
#include <cmath>
#include <fstream>
#include <limits>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#ifdef _WIN32
#include <windows.h>
#endif

namespace x64odbc {
namespace fs = std::filesystem;
namespace {
// Identity only; no engine, cursor, transaction or policy state is global.
std::atomic<Cursor> next_cursor{1};
Cursor allocate_cursor() {
    Cursor value = next_cursor.load();
    for (;;) {
        if (value == std::numeric_limits<Cursor>::max())
            throw Error(Code::unsupported, "Cursor identity space exhausted");
        if (next_cursor.compare_exchange_weak(value, value + 1)) return value;
    }
}
std::string trim_spaces(std::string s) {
    const auto start = s.find_first_not_of(' ');
    if (start == std::string::npos) return {};
    return s.substr(start, s.find_last_not_of(' ') - start + 1);
}
// The VFP binary flag (0x04 at descriptor byte 18), which x64 inherits.
// DQ-0084 B2: a native x64 BLOB (W(8)) is binary by its type, not by a flag.
bool binary_field(const xbase::DbArea& area, int field) {
    if (xbase::is_x64_blob_field(area, field)) return true;
    const auto& extras=area.fieldExtras();
    return field>0 && size_t(field)<=extras.size() && extras[field-1].binary;
}
// The type letter ODBC reports. A binary-flagged memo is reported as 'W' (the
// VFP blob letter) so the driver maps it to SQL_LONGVARBINARY; G stays G.
char reported_type(const xbase::DbArea& area, int field) {
    const char type=area.fields().at(field-1).type;
    return type=='M' && binary_field(area,field) ? 'W' : type;
}
std::string upper(std::string s) {
    for (auto& c : s) if (c >= 'a' && c <= 'z') c -= 'a'-'A';
    return s;
}
// The engine's index and recovery code reports on std::cout, for the CLI. In
// a driver that is the host application's stdout, so it is kept here instead.
// The driver's global lock serializes connections, so one statement at a time
// holds the stream.
struct QuietStdout {
    std::ostringstream said;
    std::streambuf* prior;
    QuietStdout() : prior(std::cout.rdbuf(said.rdbuf())) {}
    ~QuietStdout() { std::cout.rdbuf(prior); }
    QuietStdout(const QuietStdout&) = delete;
    QuietStdout& operator=(const QuietStdout&) = delete;
};
// WM-8b (s7.0 item 1, s7.3 rule 5): the index of kind `ext` (".cnx", ".cdx")
// bound to an x64 table, found where the CLI puts it. The CLI's INDEXES slot is <data root>/indexes, and SET PATH
// may mirror the table's folder below DBF there; a CNX may also sit beside the
// table or in an indexes folder beside it. First found wins, as USE's
// auto-attach does. A CNX anywhere else is not bound and is not maintained.
std::optional<fs::path> bound_index(const fs::path& dbf, const fs::path& data_root, const char* ext) {
    const fs::path dir = dbf.parent_path();
    const std::string file = dbf.stem().string() + ext;
    std::vector<fs::path> where{dir / file, dir / "indexes" / file, data_root / "indexes" / file};
    std::error_code ec;
    const fs::path rel = fs::relative(dir, data_root / "dbf", ec);
    if (!ec && !rel.empty() && *rel.begin() != ".." && rel != ".")
        where.push_back(data_root / "indexes" / rel / file);
    for (const auto& p : where) {
        std::error_code e;
        if (fs::is_regular_file(p, e)) return p;
    }
    return std::nullopt;
}
}
struct Session::Impl {
    struct Scan { xbase::DbArea area; std::uint64_t next{1}; };
    std::string last_text_table;                 // DQ-0243
    std::vector<std::string> last_base_tables;   // WM-11, per result column
    std::vector<std::string> last_labels;        // AIF-201 U5b, per result column
    sqlsel::SelectContext query_context;
    std::unordered_map<std::string, Cursor> query_tables;
    fs::path root;
    bool connected{true};
    // WM-7 (AIF-177). A read-write session's tables are opened for writing,
    // once, and kept: a table enlisted in a transaction must be the same
    // DbArea for every statement of it, and the DML context numbers areas by
    // address. Between transactions each is reopened IN PLACE (same address)
    // so it sees what other connections committed. Declared BEFORE `dml`, so
    // the context, which may still name them, is destroyed first.
    bool read_write{false};
    bool remote{false};
    std::unordered_map<std::string, std::unique_ptr<xbase::DbArea>> write_tables;
    sqlsel::DmlContextPtr dml;
    // Set by the DML resolver when it refused a table; read after the statement.
    enum class Refusal { none, format, io, journal, index, lmdb } refusal{Refusal::none};
    // WM-7c (s10): set when a table was refused because of its journal; the
    // statement reports it as HY000 in place of whatever the core said.
    std::string journal_refusal;
    // WM-8b: set when a bound index could not be opened; reported HY000.
    std::string index_refusal;
    std::string refused_table;
    // The SYS folder whose group log (GROUPS.dbf, GROUPMEM.dbf) records this
    // connection's commit decisions. It must be the one the CLI uses for the
    // same tables, or CLI recovery of a crashed driver commit finds no
    // decision and discards it as presumed abort (table_state.cpp).
    fs::path sys_root;
    fs::path lmdb_root;   // empty = <data root>/lmdb (set_lmdb_root)
    // WM-7b: manual-commit mode (SQL_ATTR_AUTOCOMMIT off).
    bool manual{false};
    // Write tables reopened for the current statement or transaction. A table
    // is reopened in place the first time a statement or transaction names it,
    // so it sees other connections' commits; after that, inside a transaction,
    // it is enlisted and must keep its state. Cleared between transactions.
    std::unordered_set<std::string> fresh;
    std::unordered_map<Cursor, std::unique_ptr<Scan>> scans;
    std::unordered_map<std::string, std::unique_ptr<dottalk::memo::MemoStore>> memos;
    // D7 (ODBC-018): a binary-flagged memo returns its payload bytes whatever
    // the DTX payload kind; a text memo still requires a TextUtf8 object.
    std::string memo_payload(xbase::DbArea& area, int field, const std::string& native) {
        auto kind=xbase::x64_memo_slot_kind(area,field);
        // DQ-0084 B2: a native BLOB W(8) holds the same 8-byte object id as
        // M(8); its payload is always the bytes. A never-written slot of either
        // (APPEND BLANK space-fills it) is empty, as the CLI reads it.
        const bool blob=kind==xbase::X64MemoSlotKind::BlobId8;
        if(blob) kind=xbase::X64MemoSlotKind::ObjectId8;
        if(kind!=xbase::X64MemoSlotKind::ObjectId8 && kind!=xbase::X64MemoSlotKind::RefToken16)
            throw Error(Code::unsupported,"Unsupported memo slot format");
        const bool binary=blob || binary_field(area,field);
        std::uint64_t id=0;
        if(kind==xbase::X64MemoSlotKind::ObjectId8) {
            bool valid=false; id=xbase::parse_u64_or_zero(native,valid);
            if(!valid) throw Error(Code::conversion,"Invalid memo object id");
            if(!id) return {};
            if(id==0x2020202020202020ULL) return {};
        } else if(trim_spaces(native).empty()) return {};
        auto sidecar=fs::path(area.filename()); sidecar.replace_extension(".dtx");
        std::error_code ec;
        sidecar=fs::canonical(sidecar,ec);
        if(ec || sidecar.parent_path()!=root || !fs::is_regular_file(sidecar,ec))
            throw Error(Code::io,"Memo sidecar must exist inside the data root");
        auto& store=memos[sidecar.string()];
        if(!store) {
            auto opened=std::make_unique<dottalk::memo::MemoStore>();
            if(!opened->open_read_only(sidecar.string()).ok)
                throw Error(Code::io,"Read-only memo sidecar open failed");
            store=std::move(opened);
        }
        const auto ref=kind==xbase::X64MemoSlotKind::ObjectId8 ? store->ref_from_object_id(id) :
            dottalk::memo::MemoRef{trim_spaces(native)};
        if(binary) {
            if(kind==xbase::X64MemoSlotKind::RefToken16 && !store->try_object_id_from_ref(ref,id))
                throw Error(Code::io,"Memo reference is missing or invalid");
            std::string bytes;
            if(!store->get_payload_id(id,bytes)) throw Error(Code::io,"Memo reference is missing or invalid");
            return bytes;
        }
        const auto value=store->get_text(ref);
        if(!value.ok) throw Error(Code::io,"Memo reference is missing, invalid or not text");
        return value.text;
    }
    // FoxPro/VFP .fpt memo (2026-12-04, GENERAL_FIELD_FPT_READS_SCOPING_V1).
    // Read-only. M -> UTF-8 text by the table's language driver, or bytes when
    // binary-flagged (reported 'W'); W -> the blob's bytes (DQ-0242); G -> the FPT block payload byte-exact (the
    // OLE container, as the classic drivers returned it). P and .dbt refuse.
    std::string fpt_payload(xbase::DbArea& area, int field, const std::string& native, char type) {
        if(type=='P') throw Error(Code::unsupported,"Picture fields are not read over ODBC");
        if(area.memoKind()!=xbase::DbArea::MemoKind::FPT)
            throw Error(Code::unsupported,"Only FoxPro/VFP .fpt memo files are read");
        std::error_code ec;
        const auto sidecar=fs::canonical(fs::path(area.memoPath()),ec);
        if(ec || sidecar.parent_path()!=root || !fs::is_regular_file(sidecar,ec))
            throw Error(Code::io,"Memo sidecar must exist inside the data root");
        const auto& f=area.fields().at(field-1);
        const auto r=xbase::fpt::read_memo(sidecar.string(),type,f.length,native);
        if(r.status==xbase::fpt::ReadStatus::Null) return {};
        if(r.status==xbase::fpt::ReadStatus::Error) throw Error(Code::io,"FPT memo: "+r.error);
        if(type=='G' || type=='W' || binary_field(area,field)) return r.bytes;
        std::string text, err;
        if(!xbase::fpt::text_to_utf8(r.bytes,xbase::fpt::table_language_driver(area.filename()),text,err))
            throw Error(Code::conversion,"FPT memo: "+err);
        return text;
    }
    void require_connected() const {
        if (!connected) throw Error(Code::closed, "Session is disconnected");
    }
};
// WM-10 (AIF-177). A write table with a memo field gets the same writable memo
// store CLI USE binds (cli_memo::memo_auto_on_use), because the SQL core
// appends memo objects through it and the commit syncs it before its decision.
// Bound again at every reopen: PACK in another process may have rewritten the
// sidecar. Unbound before the area closes or is destroyed -- the binding is
// keyed by the area's address, and a stale one would serve the next area
// allocated there.
namespace {
bool bind_memo_store(xbase::DbArea& area) {
    bool has_memo = false;
    for (const auto& f : area.fields())
        if (xbase::type_uses_object_store(f.type, area.versionByte() == xbase::DBF_VERSION_64)) has_memo = true;   // DQ-0084: BLOB (W) too
    std::string err;
    return cli_memo::memo_auto_on_use(area, area.filename(), has_memo, err);
}
}
Session::Session(const fs::path& root, bool read_write) : impl_(std::make_unique<Impl>()) {
    std::error_code ec;
    impl_->root = fs::canonical(root, ec);
    if (ec || !fs::is_directory(impl_->root, ec))
        throw Error(Code::invalid_path, "Data root must be an existing directory");
    impl_->read_write = read_write;
#ifdef _WIN32
    // OW12: a UNC root, or a drive letter mapped to a share. Recorded, no
    // longer refused (WM-12).
    const auto native = impl_->root.native();
    if (native.rfind(L"\\\\", 0) == 0) impl_->remote = true;
    else {
        const auto drive = impl_->root.root_name().native() + L"\\";
        impl_->remote = ::GetDriveTypeW(drive.c_str()) == DRIVE_REMOTE;
    }
#endif
    // The CLI's SYS is <data root>/sys, and its tables sit below the data root
    // (DBF/...). So: the nearest folder at or above DATABASE whose sys holds an
    // engine SYS table is that data root. None: DATABASE/sys, created on the
    // first commit. A read-only connection needs it too (WM-7c): whether a
    // prepared journal was decided is in that SYS's group log.
    impl_->sys_root = impl_->root / "sys";
    for (fs::path at = impl_->root; !at.empty(); at = at.parent_path()) {
        std::error_code e1, e2;
        if (fs::exists(at / "sys" / "GROUPS.dbf", e1) || fs::exists(at / "sys" / "WORKSPACES.dbf", e2)) {
            impl_->sys_root = at / "sys";
            break;
        }
        if (at == at.parent_path()) break;
    }
    if (!read_write) return;
    impl_->dml = sqlsel::create_dml_context(
        [this](const std::string& name) -> xbase::DbArea* { return writable_table(name); });
    // One owner for the connection: its SELECT reader leases and its write
    // locks are the same owner's, so its own intent lock never refuses it.
    impl_->query_context.lock_owner = sqlsel::dml_context_owner(*impl_->dml);
}
Session::~Session() { disconnect(); }
Session::SysScope::SysScope(const fs::path& sys, const fs::path& lmdb)
    : saved_(dottalk::paths::get_slot(dottalk::paths::Slot::SYS)) {
    dottalk::paths::set_slot(dottalk::paths::Slot::SYS, sys);
#if DOTTALK_WITH_INDEX
    // WM-14: <data root>/indexes and <data root>/lmdb, as init_defaults sets
    // them for the CLI; resolve_lmdb_env_for_cdx reads both.
    saved_indexes_ = dottalk::paths::get_slot(dottalk::paths::Slot::INDEXES);
    saved_lmdb_ = dottalk::paths::get_slot(dottalk::paths::Slot::LMDB);
    dottalk::paths::set_slot(dottalk::paths::Slot::INDEXES, sys.parent_path() / "indexes");
    dottalk::paths::set_slot(dottalk::paths::Slot::LMDB, lmdb.empty() ? sys.parent_path() / "lmdb" : lmdb);
#endif
}
Session::SysScope::~SysScope() {
    dottalk::paths::set_slot(dottalk::paths::Slot::SYS, saved_);
#if DOTTALK_WITH_INDEX
    dottalk::paths::set_slot(dottalk::paths::Slot::INDEXES, saved_indexes_);
    dottalk::paths::set_slot(dottalk::paths::Slot::LMDB, saved_lmdb_);
#endif
}
bool Session::read_write() const noexcept { return impl_->read_write; }
void Session::set_lmdb_root(const fs::path& lmdb) { impl_->lmdb_root = lmdb; }
fs::path Session::lmdb_root() const {
    return impl_->lmdb_root.empty() ? impl_->sys_root.parent_path() / "lmdb" : impl_->lmdb_root;
}
bool Session::remote_root() const noexcept { return impl_->remote; }
xbase::DbArea* Session::writable_table(const std::string& name) {
    const std::string key = upper(name);
    auto found = impl_->write_tables.find(key);
    if (found != impl_->write_tables.end()) {
        if (impl_->fresh.insert(key).second) {
            // First use in this statement or transaction: reopen in place (the
            // DML context numbers areas by address), so the record count and
            // rows are what is on disk now.
            const std::string file = found->second->filename();
            if (!settle_journal(file, name)) {
                impl_->refusal = Impl::Refusal::journal;
                impl_->fresh.erase(key);
                return nullptr;
            }
            // DQ-0477: the file may have been replaced since this session
            // cached it. Read the version on disk again before reopening it
            // for writing, as the first open below does, so a table that is
            // no longer x64 is refused and never opened for writing.
            try {
                xbase::DbArea probe;
                probe.open(file, xbase::DbArea::OpenMode::ReadOnly);
                const bool x64 = probe.versionByte() == xbase::DBF_VERSION_64;
                probe.close();
                if (!x64) {
                    impl_->refusal = Impl::Refusal::format;
                    impl_->refused_table = name;
                    impl_->fresh.erase(key);
                    return nullptr;
                }
            } catch (const std::exception&) {
                impl_->refusal = Impl::Refusal::io;
                impl_->refused_table = name;
                impl_->fresh.erase(key);
                return nullptr;
            }
            bool memo_bound = false;
            try {
                cli_memo::memo_auto_on_close(*found->second);
                found->second->close();
                found->second->open(file);
                memo_bound = bind_memo_store(*found->second);
            }
            catch (const std::exception&) {}
            if (!memo_bound) {
                cli_memo::memo_auto_on_close(*found->second);
                impl_->refusal = Impl::Refusal::io;
                impl_->refused_table = name;
                impl_->write_tables.erase(found);
                impl_->fresh.erase(key);
                return nullptr;
            }
            // open() detached whatever index the area had (dbf_file.cpp), so
            // the CNX is read again: another writer may have changed it.
            if (!attach_indexes(*found->second, name)) {
                impl_->fresh.erase(key);
                return nullptr;
            }
        }
        return found->second.get();
    }
    fs::path path;
    try { path = table_path(name); }
    catch (const Error&) { return nullptr; }   // unknown table: the core says 42S02
    if (!settle_journal(path, name)) {
        impl_->refusal = Impl::Refusal::journal;
        return nullptr;
    }
    // OW10: x64 tables only. Read the version through a read-only open first,
    // so a foreign table is never opened for writing at all.
    try {
        xbase::DbArea probe;
        probe.open(path.string(), xbase::DbArea::OpenMode::ReadOnly);
        const bool x64 = probe.versionByte() == xbase::DBF_VERSION_64;
        probe.close();
        if (!x64) {
            impl_->refusal = Impl::Refusal::format;
            impl_->refused_table = name;
            return nullptr;
        }
        auto area = std::make_unique<xbase::DbArea>();
        area->open(path.string());
        if (!bind_memo_store(*area)) {
            cli_memo::memo_auto_on_close(*area);
            impl_->refusal = Impl::Refusal::io;
            impl_->refused_table = name;
            return nullptr;
        }
        if (!attach_indexes(*area, name)) {
            cli_memo::memo_auto_on_close(*area);
            return nullptr;
        }
        auto* raw = area.get();
        impl_->write_tables.emplace(key, std::move(area));
        impl_->fresh.insert(key);
        return raw;
    } catch (const std::exception&) {
        impl_->refusal = Impl::Refusal::io;
        impl_->refused_table = name;
        return nullptr;
    }
}
// Forget the read-only scans, so the next statement reads what is on disk
// now. Between transactions, every write table is due a reopen on its next
// use (writable_table); inside one, the tables it touched keep their state.
void Session::refresh_tables() {
    for (auto it = impl_->query_tables.begin(); it != impl_->query_tables.end(); ) {
        impl_->scans.erase(it->second);
        it = impl_->query_tables.erase(it);
    }
    if (!transaction_active()) impl_->fresh.clear();
}
void Session::set_manual_commit(bool manual) noexcept { impl_->manual = manual; }
// WM-8c (s7.3 rule 3). A commit whose decision row landed but whose apply did
// not finish reports 01000 (the core's warning). Its rows are committed: the
// table's journal keeps the rest, and the next opener replays them -- with no
// index maintenance, because recovery writes rows only. The in-process stale
// flag is not visible to that opener, so the mark has to be in the container:
// each bound CNX is closed (which saves what it holds) and then marked dirty,
// and every opener, the CLI and this driver alike, rebuilds a dirty CNX before
// it serves an order. Not reachable without a fault in the apply; WM-9's
// crash hook is what can drive it.
void Session::mark_indexes_after_partial_commit(const sqlsel::StatementResult& result) {
    bool partial = false;
    for (const auto& d : result.diagnostics)
        // Only the core's 01000 commit warning means a partial apply; a 01S07
        // (a value rounded to its field) is a warning about a value, not the commit.
        if (d.severity == sqlsel::DiagnosticSeverity::Warning &&
            d.code == sqlsel::DiagnosticCode::Information) partial = true;
    if (!partial) return;
    const fs::path data_root = impl_->sys_root.parent_path();
    const QuietStdout quiet;
    for (auto& [key, area] : impl_->write_tables) {
        // WM-14: an LMDB index (.cdx) gets its sidecar's needs-rebuild mark;
        // the commit aborted its LMDB transaction, and recovery writes rows only.
        if (const auto cdx = bound_index(fs::path(area->filename()), data_root, ".cdx")) {
            (void)xindex::cdxmeta::set_needs_rebuild(*area, cdx->string(), true);
            try { xindex::detach_manager(*area); } catch (...) {}
            impl_->fresh.erase(key);
        }
        const auto cnx = bound_index(fs::path(area->filename()), data_root, ".cnx");
        if (!cnx) continue;
        cli_memo::memo_auto_on_close(*area);   // WM-10: rebound at the reopen
        try { area->close(); } catch (...) {}
        impl_->fresh.erase(key);   // reopened, and its CNX rebuilt, on next use
        cnxfile::CNXHandle* h = nullptr;
        if (cnxfile::open(cnx->string(), h) && h) {
            (void)cnxfile::set_dirty(h, true);
            cnxfile::close(h);
        }
    }
}
// WM-8b (s7.3). A write keeps the table's bound CNX current: the commit
// maintains every tag per record (WM-8a) and saves the container before the
// decision row, because the DML context maintains the indexes attached to its
// areas. A CNX that cannot be opened cannot be maintained, and writing rows
// past it would leave another process's SEEK wrong with no message (F7), so
// the write is refused. An interrupted save leaves CNX_HDRF_DIRTY set, and
// every opener, the driver included, rebuilds before trusting it.
bool Session::attach_indexes(xbase::DbArea& area, const std::string& name) {
    fs::path data_root = impl_->sys_root.parent_path();
    // WM-8c (s7.4, measured): a disk .cdx is the tag directory of an index whose
    // sorted data lives in an LMDB env this build cannot open. The CLI does not
    // notice rows written past it -- its order and SEEK stay wrong, with no
    // message -- so the write is refused until LMDB is on in the driver (WM-14).
    if (const auto cdx = bound_index(fs::path(area.filename()), data_root, ".cdx")) {
#if DOTTALK_WITH_INDEX
        // WM-14 (s7.5), the lmdb flavor: attach the .cdx as the CLI's USE does
        // (its LMDB env under <data root>/lmdb), and the commit maintains every
        // tag in one LMDB transaction (index_txn, the SET INDEXTXN ON path).
        // LMDB must not be used on a network file system (its documentation),
        // so on a share the lmdb flavor refuses as nolmdb does.
        if (!impl_->remote) {
            const QuietStdout quiet;
            std::string err;
            bool ok = false;
            // openCdx writes a .meta sidecar before it looks for the env; ask
            // first, so a refused write leaves every file as it was.
            std::error_code ec;
            const fs::path env = dottalk::paths::resolve_lmdb_env_for_cdx(*cdx);
            if (!fs::is_directory(env, ec)) err = "no LMDB env at " + env.string();
            else try { ok = xindex::ensure_manager(area).openCdx(cdx->string(), {}, &err); }
            catch (const std::exception& e) { err = e.what(); }
            if (ok) return true;
            try { xindex::detach_manager(area); } catch (...) {}
            impl_->refusal = Impl::Refusal::index;
            impl_->refused_table = name;
            impl_->index_refusal = "Table " + name + " has an LMDB index that could not be opened for maintenance (" +
                cdx->filename().string() + (err.empty() ? std::string() : ": " + err) + "); rebuild it in the CLI with BUILDLMDB";
            return false;
        }
#endif
        impl_->refusal = Impl::Refusal::lmdb;
        impl_->refused_table = name;
        return false;
    }
    const auto cnx = bound_index(fs::path(area.filename()), data_root, ".cnx");
    if (!cnx) return true;
    const QuietStdout quiet;
    bool ok = false;
    try { ok = xindex::ensure_manager(area).openCnx(cnx->string(), {}); }
    catch (...) {}
    if (ok) return true;
    try { xindex::detach_manager(area); } catch (...) {}
    impl_->refusal = Impl::Refusal::index;
    impl_->refused_table = name;
    impl_->index_refusal = "Table " + name + " has an index that could not be opened for maintenance (" +
        cnx->filename().string() + "); rebuild it in the CLI";
    return false;
}
// WM-7c (s10). A table whose journal records a decided transaction that no
// live writer will finish holds stale rows. A read-write connection replays it
// first, as the CLI's USE does; a read-only one never writes table bytes, so
// it refuses the table rather than return pre-commit rows as current.
bool Session::settle_journal(const fs::path& path, const std::string& name) {
    using dottalk::table::JournalOnOpen;
    const SysScope sys(impl_->sys_root, impl_->lmdb_root);
    if (dottalk::table::inspect_table_buffer_journal(path.string()) != JournalOnOpen::NeedsRecovery) return true;
    if (impl_->read_write) {   // WM-12: on a share too (the journal owner lock is host-aware)
        // Recovery reports on std::cout, for the CLI. In a driver that is the
        // host application's stdout: keep it, and put it in the trace.
        const QuietStdout quiet;
        try {
            std::optional<sqlsel::DmlContextScope> as_connection;
            if (impl_->dml) as_connection.emplace(*impl_->dml);
            xbase::DbArea probe;
            probe.open(path.string(), xbase::DbArea::OpenMode::ReadOnly);
            const bool x64 = probe.versionByte() == xbase::DBF_VERSION_64;   // OW10
            probe.close();
            if (x64) {
                xbase::DbArea area;
                area.open(path.string());
                dottalk::table::RecoverStats stats;
                (void)dottalk::table::recover_table_buffer_journal(area, &stats);
                // WM-14: the same holds for an LMDB index (.cdx), in either
                // flavor: mark it in its sidecar, and every opener (the CLI,
                // the lmdb driver) refuses it until BUILDLMDB rebuilds it.
                if (stats.applied > 0) {
                    if (const auto cdx = bound_index(path, impl_->sys_root.parent_path(), ".cdx"))
                        (void)xindex::cdxmeta::set_needs_rebuild(area, cdx->string(), true);
                }
                area.close();
                // WM-9 (measured, crash.after-decision-recovers): recovery
                // writes rows only, with no index attached, so a CNX bound to
                // this table now disagrees with it and nothing says so. Mark it
                // for rebuild; every opener rebuilds a dirty CNX before it
                // serves an order (the WM-8c mark, reached here by a crash).
                if (stats.applied > 0) {
                    const auto cnx = bound_index(path, impl_->sys_root.parent_path(), ".cnx");
                    cnxfile::CNXHandle* h = nullptr;
                    if (cnx && cnxfile::open(cnx->string(), h) && h) {
                        (void)cnxfile::set_dirty(h, true);
                        cnxfile::close(h);
                    }
                }
            }
        } catch (...) {}
        if (dottalk::table::inspect_table_buffer_journal(path.string()) != JournalOnOpen::NeedsRecovery) return true;
        impl_->journal_refusal = "Table " + name +
            " has a committed transaction that could not be applied here; open it in the CLI to see why";
        return false;
    }
    impl_->journal_refusal = "Table " + name +
        " has a committed transaction not yet applied; open it once read-write or in the CLI to recover";
    return false;
}
bool Session::transaction_active() const noexcept {
    return impl_->dml && sqlsel::dml_context_transaction_active(*impl_->dml);
}
sqlsel::StatementResult Session::end_transaction(bool commit) {
    impl_->require_connected();
    sqlsel::StatementResult result;
    if (!transaction_active()) {
        result.kind = sqlsel::StatementKind::TransactionControl;
        return result;
    }
    {
        const SysScope sys(impl_->sys_root, impl_->lmdb_root);
        const QuietStdout quiet;
        result = sqlsel::execute_dml_statement(*impl_->dml, commit ? "COMMIT" : "ROLLBACK");
    }
    if (commit) mark_indexes_after_partial_commit(result);
    if (!transaction_active()) impl_->fresh.clear();
    return result;
}
sqlsel::StatementResult Session::execute_dml(const std::string& sql) {
    impl_->require_connected();
    sqlsel::StatementResult result;
    result.kind = sqlsel::StatementKind::Refused;
    if (!impl_->read_write || !impl_->dml) {
        result.diagnostics.emplace_back(sqlsel::DiagnosticCode::TransactionState,
            "The connection is read-only; ACCESS=READWRITE in the connection string allows writes");
        return result;
    }
    // WM-12 lifted OW12: a share is written like a local folder. The lock
    // code's stale rule is host-aware (AIF-178 F-4), so another host's live
    // lock is respected, never reclaimed. remote_root() stays as a fact.
    refresh_tables();
    impl_->refusal = Impl::Refusal::none;
    impl_->refused_table.clear();
    impl_->journal_refusal.clear();
    impl_->index_refusal.clear();
    {
        // The SYS slot is process-wide; the driver's global lock serializes
        // connections, so each statement points it at its own data tree.
        const SysScope sys(impl_->sys_root, impl_->lmdb_root);
        const QuietStdout quiet;   // WM-8b: index maintenance reports on stdout
        // WM-7b (s4.2): in manual-commit mode the first DML statement begins
        // the transaction; it is open from here until SQLEndTran.
        if (impl_->manual && !transaction_active()) {
            auto begun = sqlsel::execute_dml_statement(*impl_->dml, "BEGIN");
            if (begun.has_error()) return begun;
        }
        result = sqlsel::execute_dml_statement(*impl_->dml, sql);
    }
    if (!transaction_active()) mark_indexes_after_partial_commit(result);
    if (impl_->refusal == Impl::Refusal::journal) {
        result.kind = sqlsel::StatementKind::Refused;
        result.affected = 0;
        result.diagnostics.clear();
        result.diagnostics.emplace_back(sqlsel::DiagnosticCode::AccessDenied, impl_->journal_refusal);
    } else if (impl_->refusal == Impl::Refusal::lmdb) {
        result.kind = sqlsel::StatementKind::Refused;
        result.affected = 0;
        result.diagnostics.clear();
        result.diagnostics.emplace_back(sqlsel::DiagnosticCode::Unsupported,
            "Table " + impl_->refused_table +
            (DOTTALK_WITH_INDEX
                 ? " is indexed in LMDB, which is not used on a network share; it is read-only from here"
                 : " is indexed in LMDB; this driver is the nolmdb flavor, and the lmdb flavor (x64base_odbc_lmdb.dll) writes it"));
    } else if (impl_->refusal == Impl::Refusal::index) {
        result.kind = sqlsel::StatementKind::Refused;
        result.affected = 0;
        result.diagnostics.clear();
        result.diagnostics.emplace_back(sqlsel::DiagnosticCode::AccessDenied, impl_->index_refusal);
    } else if (impl_->refusal != Impl::Refusal::none) {
        const bool format = impl_->refusal == Impl::Refusal::format;
        result.kind = sqlsel::StatementKind::Refused;
        result.affected = 0;
        result.diagnostics.clear();
        result.diagnostics.emplace_back(
            format ? sqlsel::DiagnosticCode::Unsupported : sqlsel::DiagnosticCode::AccessDenied,
            format ? "Table " + impl_->refused_table +
                         " is not an x64 table; dBASE, FoxPro and VFP tables are read-only over ODBC"
                   : "Table " + impl_->refused_table + " could not be opened for writing");
    }
    return result;
}
Cursor Session::open_table(const std::string& name) {
    return open_table_impl(name,false);
}
namespace {
bool simple_name(const std::string& name) {
    return !name.empty() && name.size() <= 128 && name.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
}
}
fs::path Session::table_path(const std::string& name) const {
    impl_->require_connected();
    if (!simple_name(name)) throw Error(Code::invalid_path, "Expected a simple ASCII table name");
    std::error_code ec;
    const auto path = fs::canonical(impl_->root / (name + ".dbf"), ec);
    if (ec || path.parent_path() != impl_->root || !fs::is_regular_file(path, ec))
        throw Error(Code::invalid_path, "Table must resolve inside the data root");
    return path;
}
std::vector<std::string> Session::list_tables() {
    impl_->require_connected();
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(impl_->root, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code type_ec;
        if (!it->is_regular_file(type_ec)) continue;
        auto ext = it->path().extension().string();
        for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        const auto stem = it->path().stem().string();
        if (ext == ".dbf" && simple_name(stem)) names.push_back(stem);
    }
    if (ec) throw Error(Code::io, "Data root listing failed");
    return names;
}
// AIF-201 U5b: upper-cased field name -> the caption the table's database
// stores for it (only stored ones; a derived default is not a label). Reads
// through an area the statement already has open when one matches the path.
// A catalog that cannot be read gives no captions and never fails the query.
static std::unordered_map<std::string, std::string> stored_captions(
        const std::string& path, const std::vector<xbase::DbArea*>& open_areas) {
    std::unordered_map<std::string, std::string> out;
    try {
        const xbase::DbArea* area=nullptr;
        for (const auto* candidate : open_areas)
            if (candidate && candidate->filename()==path) { area=candidate; break; }
        xbase::DbArea own;
        if (!area) { own.open(path, xbase::DbArea::OpenMode::ReadOnly); area=&own; }
        auto descs=cli::fielddisp::describe_fields(*area);
        std::string source;
        (void)dottalk::display::overlay_all(*area, descs, source);
        for (const auto& d : descs)
            if (d.caption_prov!="default:name" && !d.caption.empty()) out.emplace(upper(d.name), d.caption);
    } catch (...) {
        out.clear();
    }
    return out;
}

// SQLSEL retains alias.field for resolution. Only that exact shape is shortened, where
// a client describes the result: AS labels are simple identifiers in SQLSEL, and
// expression labels (decimal points and dotted references) stay intact. The server sent
// the name as it stood until the JDBC comparison (AIF-196 step 4) found that a join
// answered "o.ORDER_ID" over JDBC and "ORDER_ID" over ODBC.
std::string result_label(const std::string& name) {
    const auto dot = name.find('.');
    const auto identifier = [](const std::string& value) {
        const auto initial = [](char ch) { return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_'; };
        return !value.empty() && initial(value.front()) &&
               std::all_of(value.begin(), value.end(), [&](char ch) { return initial(ch) || (ch >= '0' && ch <= '9'); });
    };
    if (dot != std::string::npos && identifier(name.substr(0, dot)) && identifier(name.substr(dot + 1)))
        return name.substr(dot + 1);
    return name;
}

// ODBC-015 (Cascade ERP in Excel, 2026-12-03). SQLsel types a projected or
// computed numeric column only roughly: a projection of an x64 N(20,6) field
// arrived as N with length 1 and no decimals, and an expression as N with no
// length, while the values are "43.0" and "42.000000". Described as BIGINT,
// .NET and Excel refused the first such value ("input string '3.0' was not in
// a correct format"). The rows are already materialized, so each N column is
// widened to fit every value it actually holds: decimals to the most fraction
// digits seen, length to the widest value. A stored N(5,0) column holding
// integers is left exactly as declared.
// The server used the rough type as it stood until AIF-196's first JDBC comparison
// (2026-12-24 PT): every computed value with a fraction ended the query with 22018.
void fit_numeric_columns(sqlsel::QueryResult& r) {
    for (size_t i=0;i<r.columns.size();++i) {
        auto& c=r.columns.mut()[i];   // B2: an explicit write detaches the shared header
        if (c.ftype!='N') continue;
        int digits=0, fraction=0;
        for (const auto& row:r.rows) {
            if (row.cell_kind(i)!=dottalk::TupleCellKind::Present || i>=row.values.size()) continue;
            const auto& v=row.values[i];
            const auto dot=v.find('.');
            int whole=0, frac=0;
            for (size_t k=0;k<v.size();++k)
                if (v[k]>='0' && v[k]<='9') { if (dot!=std::string::npos && k>dot) ++frac; else ++whole; }
            digits=std::max(digits,whole); fraction=std::max(fraction,frac);
        }
        if (fraction>c.fdec) c.fdec=fraction;
        const int needed=digits+c.fdec+(c.fdec ? 1 : 0)+1;   // sign and point
        if (c.flen<needed) c.flen=needed;
    }
}
xbase::codepage::TablePage Session::text_page(const std::string& table) const {
    return xbase::codepage::table_page(table_path(table).string());
}
std::optional<xbase::codepage::TablePage> Session::statement_page(const std::string& sql) const {
    std::optional<xbase::codepage::TablePage> page;
    std::vector<std::string> words;
    std::string word;
    const auto flush=[&]{ if(!word.empty()) { words.push_back(word); word.clear(); } };
    for(size_t i=0;i<sql.size();++i) {
        const char c=sql[i];
        if(c=='\'') {                      // a literal is one word that names nothing
            flush();
            while(++i<sql.size() && sql[i]!='\'') {}
            words.push_back("'");
        } else if(c=='"') {                // a quoted name keeps its spaces
            flush();
            while(++i<sql.size() && sql[i]!='"') word+=sql[i];
            flush();
        } else if(std::isalnum(static_cast<unsigned char>(c)) || c=='_' || c=='$' || c=='.' || c=='/') word+=c;
        else { flush(); if(c==',' || c=='(' || c==')') words.push_back(std::string(1,c)); }
    }
    flush();
    const auto upper=[](std::string s){ for(auto& c:s) c=char(std::toupper(static_cast<unsigned char>(c))); return s; };
    const auto add=[&](const std::string& name) {
        xbase::codepage::TablePage found;
        try { found=text_page(name); } catch(const std::exception&) { return true; }
        const bool forced=found.source==xbase::codepage::Source::Override;
        if(page && (page->page!=found.page || forced!=(page->source==xbase::codepage::Source::Override))) return false;
        page=found; return true;
    };
    bool in_from=false;
    for(size_t i=0;i<words.size();++i) {
        const auto w=upper(words[i]);
        const bool names=w=="UPDATE" || w=="INTO" || w=="JOIN" || w=="FROM";
        if(w=="FROM") in_from=true;
        else if(w=="WHERE" || w=="GROUP" || w=="ORDER" || w=="HAVING" || w=="SELECT") in_from=false;
        if((names || (in_from && w==",")) && i+1<words.size() && words[i+1]!="(" && !add(words[i+1])) return std::nullopt;
    }
    return page;
}
std::vector<FieldInfo> Session::describe_table(const std::string& name) {
    const auto path = table_path(name);
    xbase::DbArea area;
    try { area.open(path.string(), xbase::DbArea::OpenMode::ReadOnly); }
    catch (const std::exception&) { throw Error(Code::io, "Native table open failed"); }
    std::vector<FieldInfo> out;
    const int primary = area.primaryFieldIndex();
    const std::vector<int> pk_parts = area.primaryKeyFields();   // DQ-0149 K1
    // Stored display properties (AIF-201 U5a): the same reader DESCRIBE and
    // the GUI use. A table outside any database, or one with no catalog,
    // reports none. A catalog that cannot be read never fails the describe.
    std::vector<cli::fielddisp::FieldDescription> descs;
    try {
        descs = cli::fielddisp::describe_fields(area);
        std::string source;
        (void)dottalk::display::overlay_all(area, descs, source);
    } catch (...) {
        descs.clear();
    }
    int index = 0;
    for (const auto& f : area.fields()) {
        ++index;
        FieldInfo fi{f.name, reported_type(area, index), f.length, f.decimals, area.fieldIsNullable(index), index == primary};
        fi.autoinc = area.isAutoIncField(index);
        for (std::size_t q = 0; q < pk_parts.size(); ++q)
            if (pk_parts[q] == index) fi.key_seq = static_cast<std::uint8_t>(q + 1);
        if (static_cast<std::size_t>(index) <= descs.size()) {
            const auto& d = descs[static_cast<std::size_t>(index - 1)];
            if (d.caption_prov != "default:name") fi.caption = d.caption;
            if (d.help_prov != "none") fi.help = d.help;
            fi.column_def = dottalk::newrow::column_def(fi.type, d.default_value);
        }
        out.push_back(std::move(fi));
    }
    return out;
}
std::vector<UniqueKey> Session::unique_keys(const std::string& name) {
    const auto path = table_path(name);
    xbase::DbArea area;
    try { area.open(path.string(), xbase::DbArea::OpenMode::ReadOnly); }
    catch (const std::exception&) { throw Error(Code::io, "Native table open failed"); }
    const auto& fields = area.fields();
    std::vector<UniqueKey> out;
    UniqueKey primary{"PRIMARY", {}};
    for (const int part : area.primaryKeyFields())
        if (part >= 1 && static_cast<std::size_t>(part) <= fields.size())
            primary.fields.push_back(fields[static_cast<std::size_t>(part - 1)].name);
    if (!primary.fields.empty()) out.push_back(std::move(primary));
    // The catalog holds names in upper case; a client matches them against the
    // column list, so each is given as the table spells it.
    for (auto& key : dottalk::keys::keys_for_area(area)) {
        for (auto& part : key.fields)
            for (const auto& f : fields)
                if (f.name.size() == part.size() &&
                    std::equal(f.name.begin(), f.name.end(), part.begin(), [](unsigned char a, unsigned char b) {
                        return std::toupper(a) == std::toupper(b); }))
                    part = f.name;
        out.push_back({std::move(key.name), std::move(key.fields)});
    }
    return out;
}
std::vector<DisplayInfo> Session::describe_display(const std::string& name) {
    const auto path = table_path(name);
    xbase::DbArea area;
    try { area.open(path.string(), xbase::DbArea::OpenMode::ReadOnly); }
    catch (const std::exception&) { throw Error(Code::io, "Native table open failed"); }
    auto descs = cli::fielddisp::describe_fields(area);
    try {
        std::string source;
        (void)dottalk::display::overlay_all(area, descs, source);
    } catch (...) {
        descs = cli::fielddisp::describe_fields(area);   // unreadable catalog: derived hints only
    }
    std::vector<DisplayInfo> out;
    for (const auto& d : descs)
        out.push_back({d.ordinal, d.name, d.type, d.length, d.decimals, d.caption, d.caption_prov, d.caption_msgid, d.format, d.format_prov,
                       d.display_width, d.display_width_prov, d.align, d.align_prov, d.hidden, d.hidden_prov,
                       d.help, d.help_prov, d.domain, d.required, d.default_value});
    return out;
}
Cursor Session::open_table_impl(const std::string& name, bool sql_types) {
    const auto path = table_path(name);
    if (!settle_journal(path, name)) throw Error(Code::io, impl_->journal_refusal);
    auto scan = std::make_unique<Impl::Scan>();
    try { scan->area.open(path.string(), xbase::DbArea::OpenMode::ReadOnly); }
    catch (const std::exception&) { throw Error(Code::io, "Native table open failed"); }
    // The native cursor API remains C/integral-N only. SQL checks decoder
    // support when a field is consumed, not when its table is opened.
    for (const auto& f : scan->area.fields()) {
        if (!sql_types && f.type!='C' && !(f.type=='N' && f.decimals==0))
            throw Error(Code::unsupported, "Field needs a lossless session-owned ODBC decoder");
    }
    const auto id = allocate_cursor();
    impl_->scans.emplace(id, std::move(scan));
    return id;
}
sqlsel::SelectResult Session::execute_select(const std::string& sql) {
    impl_->require_connected();
    impl_->memos.clear(); // A new statement observes current sidecar contents.
    // WM-7: a statement reads the tables as they are now, not as they were
    // when this connection first opened them (another connection's commit
    // moves the record count). Enlisted tables keep their DbArea.
    refresh_tables();
    impl_->journal_refusal.clear();
    Code resolution_error=Code::closed;
    impl_->query_context.decode_field=[this,&resolution_error](xbase::DbArea& area,int field,const std::string& native) {
        try {
        const auto type=area.fields().at(field-1).type;
        if(area.versionByte()!=xbase::DBF_VERSION_64 && (type=='M' || type=='W' || type=='G' || type=='P'))
            return impl_->fpt_payload(area,field,native,type);
        if(type=='M') return impl_->memo_payload(area,field,native);
        if(type=='W' && xbase::is_x64_blob_field(area,field)) return impl_->memo_payload(area,field,native);   // DQ-0084 B2
        if(type=='G') throw Error(Code::unsupported,"General field storage has no x64 decoder");
        if(std::string("CNFDLIYBT").find(type)==std::string::npos)   // T: DQ-0250 step 5
            throw Error(Code::unsupported,"Field needs a lossless session-owned ODBC decoder");
        if(area.fields().at(field-1).type!='B') return native;
        if(native.empty()) return native;
        std::uint64_t offset=1;
        for(int i=1;i<field;++i) offset+=area.fields()[i-1].length;
        const auto rec=area.recno64(), width=area.recLength64(), start=area.dataStart64();
        if(!rec || offset>width || width-offset<8 || rec-1>(UINT64_MAX-start-offset)/width)
            throw Error(Code::conversion,"Invalid double record geometry");
        std::ifstream in(area.filename(),std::ios::binary);
        in.seekg(static_cast<std::streamoff>(start+(rec-1)*width+offset));
        unsigned char bytes[8]{};
        if(!in.read(reinterpret_cast<char*>(bytes),8)) throw Error(Code::io,"Double field read failed");
        std::uint64_t bits=0; for(int i=0;i<8;++i) bits|=std::uint64_t(bytes[i])<<(8*i);
        const double number=std::bit_cast<double>(bits);
        if(!std::isfinite(number)) throw Error(Code::conversion,"Non-finite double field");
        char text[64]; const auto converted=std::to_chars(text,text+sizeof(text),number,std::chars_format::general,std::numeric_limits<double>::max_digits10);
        if(converted.ec!=std::errc{}) throw Error(Code::conversion,"Double conversion failed");
        return std::string(text,converted.ptr);
        } catch(const Error& e) { resolution_error=e.code; throw; }
    };
    std::vector<xbase::DbArea*> touched;
    std::vector<std::string> touched_names;   // WM-11: parallel to touched
    impl_->last_base_tables.clear();
    impl_->query_context.resolve_table = [this,&resolution_error,&touched,&touched_names](const std::string& name)->xbase::DbArea* {
        const std::string key = upper(name);
        // WM-7: a table this connection's open transaction has touched is read
        // through the same DbArea, so the SELECT sees its staged rows (D3).
        // Any other table is read fresh, as on a read-only connection.
        if (const auto written = impl_->write_tables.find(key);
            written != impl_->write_tables.end() && transaction_active() && impl_->fresh.count(key)) {
            auto* area = written->second.get();
            if (std::find(touched.begin(),touched.end(),area)==touched.end()) { touched.push_back(area); touched_names.push_back(name); }
            return area;
        }
        auto it = impl_->query_tables.find(key);
        if (it == impl_->query_tables.end()) {
            try { it = impl_->query_tables.emplace(key, open_table_impl(name,true)).first; }
            catch (const Error& e) {
                if (e.code == Code::invalid_path) return nullptr;
                resolution_error=e.code;
                throw;
            }
        }
        auto* area=&impl_->scans.at(it->second)->area;
        if (std::find(touched.begin(),touched.end(),area)==touched.end()) { touched.push_back(area); touched_names.push_back(name); }
        return area;
    };
    // WM-7: in the connection's DML context, so staged rows are folded in and
    // its reader leases are taken as the connection's owner.
    std::optional<sqlsel::DmlContextScope> in_context;
    if (impl_->dml) in_context.emplace(*impl_->dml);
    auto result=sqlsel::execute_select(impl_->query_context, sql);
    in_context.reset();
    // D7 (ODBC-018): SQLSEL reports a memo column as 'M'. Report a binary-flagged
    // source as 'W' by its field name; refuse rather than guess when same-named
    // memo fields in this statement disagree on the flag.
    if (result.rows.ok) for (auto& column : result.rows.columns.mut()) {
        if (column.ftype!='M') continue;
        bool text=false, binary=false;
        for (auto* area : touched) {
            int index=0;
            for (const auto& f : area->fields()) {
                ++index;
                if (f.type=='M' && upper(f.name)==upper(column.field))
                    (binary_field(*area,index) ? binary : text)=true;
            }
        }
        if (binary && text) {
            result.rows={};
            result.diagnostics.emplace_back(sqlsel::DiagnosticCode::Unsupported,
                "Memo column " + column.field + " is binary in one source and text in another");
            break;
        }
        if (binary) column.ftype='W';
    }
    if(resolution_error!=Code::closed) for(auto& d:result.diagnostics) if(d.is_error())
        d.code=resolution_error==Code::unsupported ? sqlsel::DiagnosticCode::Unsupported : sqlsel::DiagnosticCode::AccessDenied;
    if(!impl_->journal_refusal.empty()) {
        // WM-7c: the table's own reason, not the core's generic one.
        result.rows={};
        result.diagnostics.clear();
        result.diagnostics.emplace_back(sqlsel::DiagnosticCode::AccessDenied, impl_->journal_refusal);
    }
    impl_->last_text_table = touched.empty() ? std::string() : touched.front()->filename();
    // WM-11: a column of a one-table SELECT that names one of that table's
    // fields has it as its base table. Anything else (an expression, a
    // join) has none, so a client does not write through it.
    if (result.rows.ok) {
        impl_->last_base_tables.assign(result.rows.columns.size(), std::string());
        if (touched.size()==1) {
            for (size_t i=0;i<result.rows.columns.size();++i) {
                const auto field=upper(result.rows.columns[i].field);
                for (const auto& f : touched.front()->fields())
                    if (upper(f.name)==field) { impl_->last_base_tables[i]=touched_names.front(); break; }
            }
        }
    }
    // AIF-201 U5b: a column that is a plain copy of a table field, under that
    // field's own name, takes the caption its database STORES for the field.
    // An AS alias names the column itself and wins; an expression has no
    // field origin. Catalogs are read once per table per statement, through
    // the area the statement already opened when there is one.
    impl_->last_labels.clear();
    if (result.rows.ok) {
        impl_->last_labels.assign(result.rows.columns.size(), std::string());
        std::unordered_map<std::string, std::unordered_map<std::string, std::string>> captions_by_path;
        for (size_t i=0;i<result.rows.columns.size();++i) {
            const auto& column=result.rows.columns[i];
            const auto* origin=dottalk::column_source(column.source);
            if (!origin) continue;
            const auto dot=column.name.rfind('.');
            const std::string label=dot==std::string::npos ? column.name : column.name.substr(dot+1);
            if (upper(label)!=upper(origin->field)) continue;
            auto found=captions_by_path.find(origin->path);
            if (found==captions_by_path.end())
                found=captions_by_path.emplace(origin->path,stored_captions(origin->path,touched)).first;
            if (const auto caption=found->second.find(upper(origin->field)); caption!=found->second.end())
                impl_->last_labels[i]=caption->second;
        }
    }
    // Do not retain a callback borrowing this invocation's error slot.
    impl_->query_context.resolve_table={};
    impl_->query_context.decode_field={};
    impl_->memos.clear();
    return result;
}
const std::string& Session::last_select_text_table() const noexcept {
    return impl_->last_text_table;
}
const std::vector<std::string>& Session::last_select_base_tables() const noexcept {
    return impl_->last_base_tables;
}
const std::vector<std::string>& Session::last_select_labels() const noexcept {
    return impl_->last_labels;
}
bool Session::fetch(Cursor cursor, Row& row) {
    impl_->require_connected();
    const auto it = impl_->scans.find(cursor);
    if (it == impl_->scans.end()) throw Error(Code::invalid_handle, "Cursor does not belong to session");
    auto& scan = *it->second;
    row = {};
    while (scan.next <= scan.area.recCount64()) {
        const auto record = scan.next;
        if (!scan.area.gotoRec64(record) || !scan.area.readCurrent())
            throw Error(Code::io, "Native record read failed");
        if (scan.area.isDeleted()) { ++scan.next; continue; }
        Row candidate{record, {}};
        int column = 0;
        for (const auto& f : scan.area.fields()) {
            ++column;
            if (scan.area.fieldIsNull(column)) { candidate.cells.emplace_back(std::monostate{}); continue; }
            auto value = scan.area.get(column);
            if (f.type == 'C') {
                // Preserve native text, including padding. No encoding claim.
                candidate.cells.emplace_back(std::move(value));
            } else {
                value = trim_spaces(std::move(value));
                std::int64_t number{};
                const auto result = std::from_chars(value.data(), value.data() + value.size(), number);
                if (value.empty() || result.ec != std::errc{} || result.ptr != value.data() + value.size())
                    throw Error(Code::conversion, "Integral numeric value is blank, invalid or out of range");
                candidate.cells.emplace_back(number);
            }
        }
        row = std::move(candidate);
        ++scan.next;
        return true;
    }
    return false;
}
void Session::close_cursor(Cursor cursor) {
    impl_->require_connected();
    if (impl_->scans.erase(cursor) == 0) throw Error(Code::invalid_handle, "Unknown cursor");
}
void Session::disconnect() noexcept {
    // WM-7b (s4.2): a connection that goes away with a transaction open rolls
    // it back. A created context does not do this itself, and its intent
    // locks and journals would otherwise outlive it in this process.
    if (impl_->connected && transaction_active()) {
        try {
            const SysScope sys(impl_->sys_root, impl_->lmdb_root);
            (void)sqlsel::execute_dml_statement(*impl_->dml, "ROLLBACK");
        } catch (...) {}
    }
    impl_->dml.reset();   // before the tables it may name
    try {
        const QuietStdout quiet;   // closing an area saves its CNX
        for (auto& [key, area] : impl_->write_tables) cli_memo::memo_auto_on_close(*area);
        impl_->write_tables.clear();
    } catch (...) {}
    impl_->memos.clear();
    impl_->query_tables.clear();
    impl_->scans.clear();
    impl_->connected = false;
}
}
