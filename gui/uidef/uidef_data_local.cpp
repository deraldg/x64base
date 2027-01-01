// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: the in-process uidef::data provider (engine in the app's own process)
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_data_local.cpp -- uidef::data::Provider over the host's engine.
//
// Every engine call a generated frontend used to make inline (selectArea, the
// relation anchor, DbTupleStream, DESCRIBE, the Workbench staged edit, COMMIT /
// ROLLBACK, CLOSE ALL, SHUTDOWN) lives here now, unchanged in what it does. The
// generated file asks; this file answers. A client provider answers the same
// questions over a socket (owner 2026-12-17: "definitely go client mode").
//
// The engine is the host's (wx_host.cpp owns it, shell_engine() names it);
// uidef_host_release() is the host's half of shutdown that destroys it.

#include "uidef_data.hpp"
#include "uidef_rules.hpp"
#include "uidef_sql_literal.hpp"

#include <algorithm>
#include <cstdlib>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include "xbase.hpp"
#include "db_tuple_stream.hpp"
#include "set_relations.hpp"
#include "cli/display_catalog_read.hpp"
#include "common/path_state.hpp"
#include "cli/settings.hpp"           // SET DELETED: the grids hide deleted rows like LIST

#ifdef UIDEF_HOST_IN_TREE
#include <filesystem>
#include "cli/shell_commands.hpp"
#include "workbench_table.hpp"
#include "cli/output_router.hpp"
#include "shell_api.hpp"              // shell_execute_line: the Workbench's DELETE route
#include "cli/table_state.hpp"
#include "cli/table_object.hpp"
#include "cli/table_buffer.hpp"        // commit_group: every staged table as one
#include "cli/ddl_sidecar_relations.hpp"   // the relations a table declares
#include "cli/key_catalog.hpp"        // the declared UNIQUE keys
#include "cli/index_upkeep.hpp"       // come_back: a table opened as the host opened it
#include "cli/row_key_plan.hpp"       // the keys COMMIT minted (DQ-0057, as XWP 1.3)
#include "sqlsel/select_context.hpp"  // the look-up behind a link
#include "sqlsel_statement.hpp"
#include "sqlsel/select_context.hpp"   // a view's rows (Provider::view)
#include "cli/memo_display.hpp"
#include <map>
#include <memory>
void cmd_SHUTDOWN_from(xbase::DbArea&, std::istringstream&, const std::filesystem::path&);
#endif

extern "C" xbase::XBaseEngine* shell_engine();
void uidef_host_release();   // wx_host.cpp: hook off, engine destroyed

namespace {

std::string upper(std::string v) {
    for (char& ch : v) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return v;
}

std::string trim(std::string v) {
    const auto b = v.find_first_not_of(' ');
    v.erase(0, b == std::string::npos ? v.size() : b);
    const auto e = v.find_last_not_of(' ');
    v.erase(e == std::string::npos ? 0 : e + 1);
    return v;
}

// 1-based field number, or 0.
int field_number(const xbase::DbArea& a, const std::string& name) {
    const std::string want = upper(name);
    for (std::size_t i = 0; i < a.fields().size(); ++i)
        if (upper(a.fields()[i].name) == want) return static_cast<int>(i) + 1;
    return 0;
}

// True when every part of a tuple spec is <table>.<field> or <table>.*. A bare
// name is not: it is looked up in whatever area is current.
bool names_only(const std::string& spec, const std::string& table) {
    std::istringstream in(spec);
    std::string part;
    bool any = false;
    while (std::getline(in, part, ',')) {
        const auto dot = part.find('.');
        if (dot == std::string::npos || upper(trim(part.substr(0, dot))) != upper(table)) return false;
        any = true;
    }
    return any;
}

// What a table's rows are now, as a short text that is another one when a byte
// of its file is; empty when that cannot be known for certain, and the caller
// reads the rows again. The file is read whole (all 55 tables of the
// pseudo-SAP app, 7 MB, in a few ms), because no cheaper sign is certain: the
// write generation in an x64 header moves once per open (dbf_file.cpp), so a
// program that stays open changes rows without moving it, and Windows writes a
// file's modified time late while the file is open. Every row write is flushed
// to the file, by this program and by others, so the file is what a read sees.
constexpr std::uintmax_t kMostToCompare = 64u * 1024u * 1024u;

std::string bytes_of(const xbase::DbArea* a) {
    if (!a || !a->isOpen()) return {};
    // A memo's text is in another file, which can change on its own.
    for (const auto& f : a->fields())
        if (std::strchr("MGPW", std::toupper(static_cast<unsigned char>(f.type)))) return {};
    std::ifstream in(std::filesystem::path(a->filename()), std::ios::binary);   // a RAM table has none
    if (!in) return {};
    std::uint64_t h = 0x9E3779B97F4A7C15ull;
    std::uintmax_t size = 0;
    std::vector<char> part(256 * 1024);
    for (;;) {
        in.read(part.data(), static_cast<std::streamsize>(part.size()));
        const auto got = static_cast<std::size_t>(in.gcount());
        if (!got) break;
        if ((size += got) > kMostToCompare) return {};
        std::fill(part.begin() + static_cast<std::ptrdiff_t>(got), part.begin() + static_cast<std::ptrdiff_t>(std::min(part.size(), (got + 7) / 8 * 8)), '\0');
        for (std::size_t i = 0; i < got; i += 8) {
            std::uint64_t word;
            std::memcpy(&word, part.data() + i, sizeof word);
            h = (h ^ word) * 0x9E3779B97F4A7C15ull;
            h ^= h >> 32;
        }
    }
    if (!in.eof()) return {};
    return std::to_string(size) + ":" + std::to_string(h) + ":" + std::to_string(a->recCount64());
}

uidef::data::Cursor::Since compared(const std::string& then, const std::string& now) {
    using Since = uidef::data::Cursor::Since;
    return then.empty() || now.empty() ? Since::Unknown : then == now ? Since::Same : Since::Changed;
}

class LocalCursor final : public uidef::data::Cursor {
public:
    LocalCursor(const std::string& spec, int slot, std::string anchor)
        : stream_(spec), slot_(slot), anchor_(std::move(anchor)) {
        // A linked list is filtered by its parent's key (uidef_grid.cpp drill),
        // so a grid of one table's columns needs no relation to read its rows.
        // With them on, one customer click read the tables 77,000 times.
        xbase::XBaseEngine* eng = shell_engine();
        const xbase::DbArea* a = eng && slot_ >= 0 ? eng->areaPtr(slot_) : nullptr;
        own_only_ = a && a->isOpen() && names_only(spec, std::filesystem::path(a->filename()).stem().string());
        if (a && a->isOpen()) stream_.set_own_columns_only(own_only_);
    }

    int slot() const override { return slot_; }
    void set_order_physical() override { ordered_ = false; stream_.set_order_physical(); }
    // R73: set_order_inx() and set_order_cnx() are byte-identical in the engine.
    void set_order_ordered() override { ordered_ = true; stream_.set_order_cnx(); }
    void set_filter(const std::string& for_expr) override { filter_ = for_expr; stream_.set_filter_for(for_expr); }

    // R70.5: DbTupleStream walks the engine's CURRENT area, and every tuple
    // refreshes from the relation anchor, so a grid's own area drives and is
    // the anchor while it reads.
    void focus() override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot_ < 0) return;
        eng->selectArea(slot_);
        if (!anchor_.empty()) relations_api::set_current_parent_name(anchor_);
    }

    // SET DELETED ON (the session default) hides this table's deleted rows,
    // as LIST and the server's SQL do. DbTupleStream walks every record, so
    // the grid's own fragment is checked here; a staged delete stays shown
    // until Commit writes the flag (DQ-0057, found when a committed delete
    // stayed on screen in-process).
    std::vector<dottalk::TupleRow> page(std::size_t max_rows) override {
        return page_from(0, max_rows);
    }

    // DQ-0134: the same read, skipping the first `skip` rows it would keep
    // (after the filter and SET DELETED), for paging.
    std::vector<dottalk::TupleRow> page_from(std::size_t skip, std::size_t max_rows) override {
        // A read is not a move (DQ-0135; Workbench shared-grids thread: after a
        // refill, Ctrl+Right skipped from row 100). The table's record and the
        // selected area are put back when the page has been read. EOF is not:
        // DbArea has no public way to set it, and that is engine core.
        struct Keep {
            xbase::XBaseEngine* eng; int area; xbase::DbArea* a; std::uint64_t rn; bool eof;
            ~Keep() {
                if (!eng) return;
                if (a && a->isOpen() && !eof && rn >= 1 && rn <= a->recCount64()) (void)a->gotoRec64(rn);
                if (area >= 0) eng->selectArea(area);
            }
        };
        xbase::XBaseEngine* eng = shell_engine();
        xbase::DbArea* a = (eng && slot_ >= 0) ? eng->areaPtr(slot_) : nullptr;
        const Keep keep{eng, eng ? eng->currentArea() : -1, a,
                        (a && a->isOpen()) ? a->recno64() : 0, (a && a->isOpen()) ? a->eof() : true};
        read_ = sees();   // before the rows: what is written meanwhile is a change
        focus();
        stream_.top();
        // DbTupleStream::next_page(n) STEPS n records and keeps the ones the
        // FOR filter passes, so one call over a filter whose matches lie past
        // the first n records returns none (measured by the Workbench
        // shared-grids thread, 2026-12-19: 205 rows, FOR NUMBER > 200,
        // page(100) gave 0). A short page is therefore not the end. Read on
        // until max_rows rows are kept or the stream stops moving: at the last
        // record step() fails and the stream stays put, so the next call either
        // repeats a record already read or does not move at all.
        const bool hide_deleted = cli::Settings::deletedOn();
        std::vector<dottalk::TupleRow> out;
        std::set<std::uint64_t> seen;           // records read, this table (any order)
        auto own = [this](const dottalk::TupleRow& row) -> const dottalk::TupleFragment* {
            for (const auto& f : row.fragments)
                if (f.area_slot == slot_) return &f;
            return nullptr;
        };
        std::size_t skipped = 0;
        while (out.size() < max_rows) {
            const std::size_t want = max_rows - out.size() + (skip - skipped);
            const auto before = stream_.current_pos();
            auto part = stream_.next_page(want);
            bool again = false;                 // a record already read: the end
            for (auto& row : part) {
                const auto* f = own(row);
                const std::uint64_t rn = f ? static_cast<std::uint64_t>(f->recno) : 0;
                if (rn && !seen.insert(rn).second) { again = true; break; }
                if (hide_deleted && f && f->deleted) continue;
                if (skipped < skip) { ++skipped; continue; }
                if (out.size() < max_rows) out.push_back(std::move(row));
            }
            if (again || stream_.current_pos() == before) break;
        }
        return out;
    }

    // DQ-0134: Deleted from the record's flag; Buffered or Delete pending
    // from the TABLE buffer's overlay (what COMMIT would write).
    std::vector<RowState> states(const std::vector<std::uint64_t>& records) override {
        std::vector<RowState> out(records.size(), RowState::Current);
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot_ < 0) return out;
        xbase::DbArea* a = eng->areaPtr(slot_);
        if (!a || !a->isOpen()) return out;
        const std::uint64_t keep = static_cast<std::uint64_t>(a->recno());
#ifdef UIDEF_HOST_IN_TREE
        // The TABLE buffer is the root build's (the standalone sample has none).
        std::unique_ptr<dottalk::table::Table> tb;
        if (dottalk::table::is_enabled(slot_)) tb = std::make_unique<dottalk::table::Table>(*eng, slot_);
#endif
        for (std::size_t i = 0; i < records.size(); ++i) {
            const std::uint64_t rn = records[i];
            if (!rn) continue;
#ifdef UIDEF_HOST_IN_TREE
            if (tb) {
                const auto ov = tb->overlay_for(rn);
                if (ov.has && (ov.flags & dottalk::table::CHANGE_DELETE)) { out[i] = RowState::DeletePending; continue; }
                if (ov.has) { out[i] = RowState::Buffered; continue; }
            }
#endif
            if (a->gotoRec64(rn) && a->isDeleted()) out[i] = RowState::Deleted;
        }
        if (keep) (void)a->gotoRec64(keep);
        return out;
    }

    Since since_read() override { return compared(read_, sees()); }

    std::uint64_t current_record() override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot_ < 0) return 0;
        const xbase::DbArea* a = eng->areaPtr(slot_);
        if (!a || !a->isOpen()) return 0;
        const auto rn = a->recno();
        return rn > 0 ? static_cast<std::uint64_t>(rn) : 0;
    }

    std::string status(std::uint64_t recno) override {
        focus();
        if (recno > 0) (void)stream_.goto_record(recno);
        return stream_.status_line();
    }

    bool field_text(const std::string& field, std::string& value, char& type) override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot_ < 0) return false;
        const xbase::DbArea* a = eng->areaPtr(slot_);
        if (!a || !a->isOpen()) return false;
        const int n = field_number(*a, field);
        if (!n) return false;
        type = a->fields()[static_cast<std::size_t>(n - 1)].type;
        value = trim(a->get(n));
        return true;
    }

private:
    // Everything this list's rows come from, or empty when that is more than
    // its own table's file: an index's order, fields of other tables, a filter
    // that calls a function, changes staged in the TABLE buffer.
    std::string sees() const {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot_ < 0 || !own_only_ || ordered_ || filter_.find('(') != std::string::npos) return {};
#ifdef UIDEF_HOST_IN_TREE
        if (dottalk::table::is_dirty(slot_) || sqlsel::transaction_active()) return {};
#endif
        const std::string table = bytes_of(eng->areaPtr(slot_));
        return table.empty() ? table : table + (cli::Settings::deletedOn() ? " hidden " : " shown ") + filter_;
    }

    dottalk::DbTupleStream stream_;
    int slot_;
    std::string anchor_, filter_;
    std::string read_;        // sees(), when the rows were last read
    bool own_only_ = false, ordered_ = false;
};

#ifdef UIDEF_HOST_IN_TREE
xbase::DbArea* open_area(const std::string& table) {
    xbase::XBaseEngine* eng = shell_engine();
    for (int i = 0; eng && i < xbase::MAX_AREA; ++i) {
        xbase::DbArea* a = eng->areaPtr(i);
        if (a && a->isOpen() && upper(std::filesystem::path(a->filename()).stem().string()) == upper(table)) return a;
    }
    return nullptr;
}

// A saved SELECT over the app's open tables (Provider::view): the entry the
// ODBC driver and x64base_sqld use, so both modes give the same rows. It reads
// what is written; a change staged in a TABLE buffer shows after its COMMIT.
class LocalView final : public uidef::data::Cursor {
public:
    LocalView(std::string name, std::string select, int slot)
        : name_(std::move(name)), select_(std::move(select)), slot_(slot) {}

    int slot() const override { return slot_; }
    void set_order_physical() override {}
    void set_order_ordered() override {}
    void set_filter(const std::string& for_expr) override { filter_ = for_expr; }
    void focus() override {}

    std::vector<dottalk::TupleRow> page(std::size_t max_rows) override {
        rows_.clear();
        error_.clear();
        cur_ = 0;
        from_.clear();
        // The one filter a list that follows another gets (uidef_grid.cpp drill):
        // FIELD = value. Its rows are taken from the whole result, below.
        std::string field, value;
        if (!filter_.empty()) {
            const auto eq = filter_.find(" = ");
            if (eq == std::string::npos) return fail("a view takes only FIELD = value as its filter: " + filter_);
            field = upper(trim(filter_.substr(0, eq)));
            value = trim(filter_.substr(eq + 3));
            if (value.size() > 1 && value.front() == '"' && value.back() == '"') value = trim(value.substr(1, value.size() - 2));
        }
        sqlsel::SelectContext context;
        context.resolve_table = [this](const std::string& table) {
            xbase::DbArea* a = open_area(table);
            from_.emplace(upper(table), bytes_of(a));   // before its rows are read
            return a;
        };
        context.decode_field = [](xbase::DbArea& a, int field1, const std::string& raw) {
            const char t = a.fields().at(static_cast<std::size_t>(field1 - 1)).type;
            return t == 'M' || t == 'G' || t == 'P' || t == 'W' ? cli_memo::resolve_display_value(a, field1, raw) : raw;
        };
        auto result = sqlsel::execute_select(context, select_);
        for (const auto& d : result.diagnostics) if (d.is_error()) return fail(d.text);
        if (!result.rows.ok) return fail("the SELECT produced no result");
        // Each column is the describing table's field of that name.
        std::vector<dottalk::TupleColumn> cols;
        for (std::size_t i = 0; i < result.rows.columns.size(); ++i) {
            dottalk::TupleColumn c = result.rows.columns[i];
            c.area_slot = slot_;
            // "so.Status" is Status, as the server names it.
            if (const auto dot = c.name.rfind('.'); dot != std::string::npos) c.name.erase(0, dot + 1);
            c.field = c.name;
            cols.push_back(std::move(c));
        }
        const dottalk::TupleColumns shared(std::move(cols));
        rows_ = std::move(result.rows.rows);
        if (!field.empty()) {
            std::size_t at = 0;
            while (at < shared.size() && upper(shared[at].name) != field) ++at;
            if (at == shared.size()) { rows_.clear(); return fail("it has no column " + field + " to follow by"); }
            rows_.erase(std::remove_if(rows_.begin(), rows_.end(), [&](const dottalk::TupleRow& r) {
                return at >= r.values.size() || trim(r.values[at]) != value; }), rows_.end());
        }
        std::uint64_t n = 0;
        for (auto& row : rows_) {
            for (std::size_t i = 0; i < row.values.size() && i < row.cell_kinds.size(); ++i)
                if (row.cell_kinds[i] != dottalk::TupleCellKind::Present) row.values[i].clear();
            row.columns = shared;
            dottalk::TupleFragment f;
            f.area_slot = slot_;
            f.recno = ++n;   // the row's place in this result, not a record number
            row.fragments.assign(1, f);
        }
        cur_ = rows_.empty() ? 0 : 1;
        day_ = today();
        return {rows_.begin(), rows_.begin() + static_cast<std::ptrdiff_t>(std::min(max_rows, rows_.size()))};
    }

    // The tables the SELECT read, and the day, for one that asks what day it is.
    Since since_read() override {
        if (!error_.empty() || from_.empty() || day_ != today() || sqlsel::transaction_active()) return Since::Unknown;
        for (const auto& [table, then] : from_)
            if (const Since s = compared(then, bytes_of(open_area(table))); s != Since::Same) return s;
        return Since::Same;
    }

    std::string status(std::uint64_t recno) override {
        if (recno > 0 && recno <= rows_.size()) cur_ = recno;
        const std::string where = "LIVE  [" + name_ + "]  ";
        return where + (error_.empty() && rows_.empty() ? uidef::words::tr("no rows") : error_.empty() ? uidef::words::tr("row {n} / {all}", {{"n", std::to_string(cur_)}, {"all", std::to_string(rows_.size())}}) : error_);
    }

    bool field_text(const std::string& field, std::string& value, char& type) override {
        if (!cur_) return false;
        const auto& row = rows_[cur_ - 1];
        for (std::size_t i = 0; i < row.columns.size() && i < row.values.size(); ++i) {
            if (upper(row.columns[i].name) != upper(field)) continue;
            value = trim(row.values[i]);
            type = row.columns[i].ftype;
            return true;
        }
        return false;
    }

private:
    static std::string today() {
        const std::time_t now = std::time(nullptr);
        char day[16] = {};
        if (const std::tm* t = std::localtime(&now)) std::strftime(day, sizeof day, "%Y%m%d", t);
        return day;
    }
    std::vector<dottalk::TupleRow> fail(const std::string& why) {
        error_ = trim(why.substr(0, why.find_last_not_of("\r\n") + 1));
        std::cout << "uidef_data_local: " << name_ << ": " << error_ << std::endl;
        return {};
    }
    std::string name_, select_, filter_, error_;
    int slot_;
    std::vector<dottalk::TupleRow> rows_;
    std::uint64_t cur_ = 0;   // 1-based row in rows_
    std::map<std::string, std::string> from_;   // each table read, and its bytes_of() then
    std::string day_;
};
#endif

class LocalProvider final : public uidef::data::Provider {
public:
    void attach(const std::vector<uidef::data::Relation>& relations,
                const std::string& anchor) override {
        xbase::XBaseEngine* eng = shell_engine();
        relations_ = relations;
        if (!eng) return;
        // R72: run_shell()'s setup shape (src/cli/shell.cpp attach at 532-534).
        relations_api::attach_engine(eng);
        for (const auto& r : relations)
            relations_api::add_relation(upper(r.parent), upper(r.child), {upper(r.on)});
        anchor_ = upper(anchor);
        if (!anchor_.empty()) relations_api::set_current_parent_name(anchor_);
        relations_api::set_autorefresh(true);
    }

    std::unique_ptr<uidef::data::Cursor> cursor(const std::string& spec, int slot,
                                                const std::string& anchor) override {
        return std::make_unique<LocalCursor>(spec, slot, upper(anchor));
    }

#ifdef UIDEF_HOST_IN_TREE
    std::unique_ptr<uidef::data::Cursor> view(const std::string& name, const std::string& select,
                                              const std::string&, int slot) override {
        return std::make_unique<LocalView>(name, select, slot);
    }
#endif

    void home() override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng) return;
        if (!anchor_.empty()) relations_api::set_current_parent_name(anchor_);
        eng->selectArea(0);
    }

#ifdef UIDEF_HOST_IN_TREE
    // The default form's tables (DESCRIBE step D5): the .dbf files of the DBF
    // path slot, which is where the host opened the document's own.
    std::vector<std::string> tables() override {
        namespace fs = std::filesystem;
        std::map<std::string, std::string> found;   // by upper-case name
        std::error_code ec;
        for (fs::directory_iterator it(dottalk::paths::get_slot(dottalk::paths::Slot::DBF), ec), end;
             !ec && it != end; it.increment(ec)) {
            std::error_code type_ec;
            if (!it->is_regular_file(type_ec) || upper(it->path().extension().string()) != ".DBF") continue;
            const std::string stem = it->path().stem().string();
            found.emplace(upper(stem), stem);
        }
        std::vector<std::string> out;
        for (const auto& [key, name] : found) out.push_back(name);
        return out;
    }

    // A table already open in some area answers with that area: a tuple spec
    // names its table by alias, so a second area under the same alias would be
    // ambiguous, and staged edits live in the area that made them. Otherwise
    // the shell's own USE opens it (NOINDEX: physical order, index kept for
    // upkeep), so there is one way a table is opened.
    uidef::data::OpenTable open_table(const std::string& name) override {
        uidef::data::OpenTable t;
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng) { t.error = uidef::words::tr("No engine."); return t; }
        for (const auto& have : tables()) if (upper(have) == upper(trim(name))) t.table = have;
        if (t.table.empty()) { t.error = uidef::words::tr("There is no table {table} in this database.", {{"table", name}}); return t; }
        t.slot = area_of(t.table);
        if (t.slot < 0) {
            const int at = eng->currentArea();
            // USE asks first when the area it is typed in has changes waiting,
            // on a console this app does not have. IN FREE leaves that area
            // alone anyway, so it is typed in one with none.
            int from = at;
            for (int i = 0; dottalk::table::is_dirty(from) && i < xbase::MAX_AREA; ++i)
                if (!dottalk::table::is_dirty(i)) from = i;
            eng->selectArea(from);
            const std::string said = quietly([&] {
                (void)shell_execute_line(eng->area(from), "USE " + t.table + " NOINDEX IN FREE");
            });
            eng->selectArea(at);
            t.slot = area_of(t.table);
            if (t.slot < 0) {
                t.error = said.empty() ? uidef::words::tr("Could not open {table}. The app's log says why.", {{"table", t.table}}) : said;
                return t;
            }
            opened_[t.slot] = 0;
        }
        if (const auto it = opened_.find(t.slot); it != opened_.end()) ++it->second;
        t.spec = t.table + ".*";
        return t;
    }

    void close_table(int slot) override {
        const auto it = opened_.find(slot);
        if (it == opened_.end() || --it->second > 0) return;
        opened_.erase(it);
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng) return;
        const int at = eng->currentArea();
        eng->selectArea(slot);
        (void)quietly([&] {
            std::istringstream none("");
            // Changes nobody committed are dropped: CLOSE would ask about them
            // on a console this app does not have. The form asked first.
            if (dottalk::table::is_dirty(slot)) cmd_ROLLBACK(eng->area(slot), none);
            none.clear();
            cmd_CLOSE(eng->area(slot), none);
        });
        eng->selectArea(at);
    }
#endif

    std::vector<cli::fielddisp::FieldDescription> describe(int slot) override {
        std::vector<cli::fielddisp::FieldDescription> ds;
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot < 0) return ds;
        try {
            const xbase::DbArea* a = eng->areaPtr(slot);
            if (a && a->isOpen()) {
                ds = cli::fielddisp::describe_fields(*a);
                std::string src;
                (void)dottalk::display::overlay_all(*a, ds, src);
                uidef::words::own_fields(ds);
            }
        } catch (...) { ds.clear(); }
        return ds;
    }

#ifdef UIDEF_HOST_IN_TREE
    // Why a field of a declared UNIQUE key (SYSKEY) is locked on a saved row
    // (uidef_rules.hpp). Empty = not in one.
    std::string unique_code(int slot, const xbase::DbArea& area, const std::string& field) {
        const auto handle = area.areaHandle();   // asked for every box of every record, so read once
        auto it = unique_.find(handle);
        if (it == unique_.end()) {
            it = unique_.emplace(handle, std::map<std::string, std::string>{}).first;
            for (const auto& key : dottalk::keys::keys_for_area(area))
                for (const auto& part : key.fields)
                    it->second[upper(part)] = uidef::rules::locked_code(uidef::rules::caption_of(describe(slot), part));
        }
        const auto found = it->second.find(upper(field));
        return found == it->second.end() ? std::string() : found->second;
    }

    // uidef_rules.hpp's check that an ID exists in the table it points to. The
    // declaration is the schema's own relations[] (the .ddl.json beside the table).
    std::string no_such_parent(int slot, const std::string& field, const std::string& typed) {
        if (trim(typed).empty()) return {};
        const xbase::DbArea& area = shell_engine()->area(slot);
        const auto handle = area.areaHandle();
        auto it = links_.find(handle);
        if (it == links_.end()) {
            const std::filesystem::path file(area.filename());
            const auto dir = std::filesystem::absolute(file).parent_path();
            const auto declared = cli::ddlrel::read_table_relations(dir.parent_path(), dir, file.stem().string());
            if (!declared.error.empty()) return uidef::words::tr("could not be checked, the table's links are unreadable: {why}", {{"why", declared.error}});
            it = links_.emplace(handle, std::vector<uidef::rules::Link>{}).first;
            for (const auto& r : declared.items)
                if (upper(r.enforce) == "HARD" && r.on.size() == 1)
                    it->second.push_back({r.on[0].child, r.parent, r.on[0].parent});
        }
        return uidef::rules::no_such_parent(it->second, field, typed,
            [this](const uidef::rules::Link& link, const std::string& value) { return in_parent(link, value); });
    }

    uidef::rules::Parent in_parent(const uidef::rules::Link& link, const std::string& value) {
        uidef::rules::Parent p;
        const auto parent = open_table(cli::ddlrel::resolve_table_name(link.parent, tables()));
        if (!parent.error.empty()) { p.error = parent.error; return p; }
        p.table = parent.table;
        xbase::DbArea& other = shell_engine()->area(parent.slot);
        if (const int n = field_number(other, link.parent_field)) {
            const auto& key = other.fields()[static_cast<std::size_t>(n - 1)];
            std::string literal;
            if (uidef::sqllit::to_literal(key.type, value, literal, p.error)) {
                sqlsel::SelectContext look;
                look.resolve_table = [&](const std::string&) { return &other; };
                // Keys only: a parent with memo fields needs a decoder named, and none is asked for.
                look.decode_field = [](xbase::DbArea&, int, const std::string& stored) { return stored; };
                const auto rows = sqlsel::execute_select(look, uidef::rules::parent_sql(other.logicalName(), key.name, literal));
                if (rows.rows.ok) p.found = !rows.rows.rows.empty();
                else p.error = rows.diagnostics.empty() ? uidef::words::tr("the look-up failed.") : rows.diagnostics.front().text;
            }
        } else p.error = uidef::words::tr("{table} has no field {field}.", {{"table", parent.table}, {"field", link.parent_field}});
        close_table(parent.slot);
        return p;
    }

    // Editing (owner go 2026-12-16). No second write path: the Workbench's
    // stage_field_edit (field rules, width, gates, "changed while open", TABLE
    // buffer), and the engine's own COMMIT / ROLLBACK on that table.
    uidef::data::EditField edit_begin(int slot, std::uint64_t record,
                                      const std::string& field) override {
        uidef::data::EditField f;
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot < 0) { f.error = uidef::words::tr("No engine."); return f; }
        auto& area = eng->area(slot);
        f.field1 = field_number(area, field);
        if (!f.field1 || !record) { f.error = uidef::words::tr("No such field or record."); return f; }
        // Asking about a cell leaves the app's selected table as it was: the
        // default form asks for every field of the row it shows.
        const BackTo selected(eng, true);
        eng->selectArea(slot);
        f.field_name = area.fields()[static_cast<std::size_t>(f.field1 - 1)].name;
        f.handle = area.areaHandle();
        f.record = record;
        const auto fv = dottalk::workbench::read_field_value(*eng, slot, f.handle, record,
                                                             f.field1, f.field_name);
        f.error = fv.error;
        f.editable = fv.editable;
        f.reason = fv.editable ? std::string()
                 : (fv.edit_reason.empty() ? uidef::words::tr("This field cannot be edited here.")
                                           : fv.edit_reason);
        if (f.editable) {
            f.reason = unique_code(slot, area, f.field_name);
            f.editable = f.reason.empty();
        }
        f.title = fv.title;
        f.text = fv.text;
        f.key = area.primaryFieldIndex() == f.field1;
        return f;
    }

    std::string edit_stage(int slot, const uidef::data::EditField& field,
                           const std::string& value) override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot < 0) return uidef::words::tr("No engine.");
        dottalk::workbench::FieldEdit ed;
        ed.slot = slot; ed.field1 = field.field1; ed.handle = field.handle;
        ed.record = field.record; ed.field_name = field.field_name;
        ed.expected_value = field.text; ed.value = value;
        const BackTo selected(eng, opened_.count(slot) != 0);
        eng->selectArea(slot);
        if (eng->area(slot).areaHandle() == field.handle)   // else the edit itself is refused
            if (const std::string said = no_such_parent(slot, field.field_name, value); !said.empty()) return said;
        return dottalk::workbench::stage_field_edit(*eng, ed);
    }

    // Every table with staged changes, as one: the engine's group commit writes
    // all of them or none, as the server's transaction does.
    std::string edit_finish(int slot, bool commit) override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot < 0) return uidef::words::tr("No engine.");
        int n = 0;
        std::vector<cli::commit::GroupMember> tables;
        for (int i = 0; i < xbase::MAX_AREA; ++i) {
            const int here = eng->areaPtr(i) && eng->area(i).isOpen() ? staged_in(i) : 0;
            if (!here && !(i == slot && dottalk::table::is_dirty(i))) continue;
            n += here;
            tables.push_back({&eng->area(i), i});
        }
        if (tables.empty()) return uidef::data::nothing_to(commit);
        if (sqlsel::transaction_active()) return uidef::words::tr("End the active SQL transaction first.");
        const BackTo selected(eng, true);
        cli::commit::GroupCommitResult done;
        const std::string said = quietly([&] {
            if (commit) { done = cli::commit::commit_group(tables, /*talk=*/false, /*interactive_rebuild=*/false); return; }
            for (const auto& t : tables) {
                std::istringstream none;
                eng->selectArea(t.area0);
                cmd_ROLLBACK(*t.A, none);
            }
        });
        if (!commit) return uidef::rules::finished(false, n);
        const std::string why = said.empty() ? done.error : said;
        if (!done.committed) return uidef::words::tr("Commit failed, nothing was written and your changes are still here: {why}", {{"why", why}});
        if (done.applied_bad || !done.error.empty())
            return uidef::words::tr("Committed, but {n} row(s) are not in the table yet: {why}", {{"n", std::to_string(done.applied_bad)}, {"why", why}});
        return uidef::rules::finished(true, n);
    }

    uidef::data::Staged staged(int slot) override {
        if (slot < 0) return {};
        int all = 0;
        if (xbase::XBaseEngine* eng = shell_engine())
            for (int i = 0; i < xbase::MAX_AREA; ++i)
                if (eng->areaPtr(i) && eng->area(i).isOpen()) all += staged_in(i);
        const int here = staged_in(slot);
        return {here, all - here};
    }
#else
    uidef::data::EditField edit_begin(int, std::uint64_t, const std::string&) override {
        uidef::data::EditField f;
        f.error = "Editing needs the root build (cascade_app).";
        return f;
    }
    std::string edit_stage(int, const uidef::data::EditField&, const std::string&) override {
        return "Editing needs the root build (cascade_app).";
    }
    std::string edit_finish(int, bool) override {
        return "Editing needs the root build (cascade_app).";
    }
#endif

#ifdef UIDEF_HOST_IN_TREE
    // Rows in-process (DQ-0057). No second write path, the same routes as the
    // server: a delete is the Workbench's (TABLE buffer on, DELETE, so Commit
    // edits / Roll back decide it); an add is the SQLSEL INSERT the server runs,
    // here inside the app, and the key COMMIT minted is read the same way
    // (dottalk::rowkeys::minted_rows_arm/take, include/cli/row_key_plan.hpp).
    uidef::data::EditField row_delete_begin(int slot, std::uint64_t record) override {
        uidef::data::EditField f;
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot < 0) { f.error = uidef::words::tr("No engine."); return f; }
        auto& area = eng->area(slot);
        if (!area.isOpen() || !record || record > area.recCount64()) { f.error = uidef::words::tr("That row is not there any more; refresh the grid."); return f; }
        if (sqlsel::transaction_active()) { f.reason = uidef::words::tr("End the active SQL transaction first."); return f; }
        f.record = record;
        f.handle = area.areaHandle();
        const BackTo selected(eng, opened_.count(slot) != 0);
        eng->selectArea(slot);
        area.gotoRec64(record);
        (void)area.readCurrent();
        std::string text;
        const int key = area.primaryFieldIndex();
        if (key > 0) text = area.fields()[static_cast<std::size_t>(key - 1)].name + " " + trim(area.get(key));
        else text = uidef::words::tr("record {n}", {{"n", std::to_string(record)}});
        int named = 0;
        for (int i = 1; i <= area.fieldCount() && named < 3; ++i) {
            if (i == key) continue;
            const char t = area.fields()[static_cast<std::size_t>(i - 1)].type;
            if (t != 'C' && t != 'V') continue;
            const std::string v = trim(area.get(i));
            if (v.empty()) continue;
            text += ", " + v; ++named;
        }
        f.title = uidef::words::tr("Delete row");
        f.text = text;
        f.editable = true;
        return f;
    }

    std::string row_delete(int slot, const uidef::data::EditField& row) override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot < 0) return uidef::words::tr("No engine.");
        auto& area = eng->area(slot);
        if (!area.isOpen() || area.areaHandle() != row.handle) return uidef::words::tr("The table was reopened; refresh the grid.");
        if (!row.record || row.record > area.recCount64()) return uidef::words::tr("That row is not there any more; refresh the grid.");
        const BackTo selected(eng, opened_.count(slot) != 0);
        eng->selectArea(slot);
        // workbench_session.cpp Action::TableCommand "delete", same steps.
        if (!dottalk::table::is_enabled(slot)) { std::istringstream on("ON"); cmd_TABLE_BUFFER(area, on); }
        if (!dottalk::table::is_enabled(slot)) return uidef::words::tr("Could not enable the table buffer.");
        area.gotoRec64(row.record);
        const std::string said = quietly([&] { (void)shell_execute_line(area, "DELETE"); });
        if (!(dottalk::table::Table(*eng, slot).overlay_for(row.record).flags & dottalk::table::CHANGE_DELETE))
            return said.empty() ? uidef::words::tr("Delete was not buffered.") : said;
        return {};
    }

    uidef::data::NewRow row_add_begin(int slot) override {
        uidef::data::NewRow r;
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng || slot < 0) { r.error = uidef::words::tr("No engine."); return r; }
        auto& area = eng->area(slot);
        if (!area.isOpen()) { r.error = uidef::words::tr("The table is not open."); return r; }
        const int key = area.primaryFieldIndex();
        if (key <= 0) {
            r.reason = uidef::words::tr("A new row for {table} cannot be typed in here. This button works only for a table whose numbers the engine gives out by itself.", {{"table", area.logicalName()}}) +
                       "\n\n" + uidef::words::tr("If the app has a form that adds one, use the form.");
            return r;
        }
        r.key = area.fields()[static_cast<std::size_t>(key - 1)].name;
        if (sqlsel::transaction_active()) { r.reason = uidef::words::tr("End the active SQL transaction first."); return r; }
        if (const auto n = staged(slot); n.here + n.elsewhere) {
            r.reason = uidef::rules::finish_first(n.here + n.elsewhere);
            return r;
        }
        uidef::rules::add_form(r, describe(slot));
        return r;
    }

    std::string row_add(int slot, const std::vector<std::pair<std::string, std::string>>& values,
                        std::string& key) override {
        key.clear();
        added_recno_ = 0; added_key_.clear();
        const auto nr = row_add_begin(slot);
        if (!nr.error.empty()) return nr.error;
        if (!nr.reason.empty()) return nr.reason;
        std::string names, lits;
        if (const std::string wrong = uidef::rules::insert_lists(nr, values,
                [&](const std::string& f, const std::string& v) { return no_such_parent(slot, f, v); }, names, lits);
            !wrong.empty()) return wrong;
        xbase::XBaseEngine* eng = shell_engine();
        auto& area = eng->area(slot);
        const BackTo selected(eng, opened_.count(slot) != 0);
        eng->selectArea(slot);
        // A clean TABLE buffer left on by earlier edits is switched off first:
        // the Workbench refuses an append under TABLE ON (workbench_session.cpp).
        if (dottalk::table::is_enabled(slot)) { std::istringstream off("OFF"); cmd_TABLE_BUFFER(area, off); }
        dottalk::rowkeys::minted_rows_arm();
        const std::string said = quietly([&] {
            (void)shell_execute_line(area, "SQLSEL INSERT INTO " + area.logicalName() + " (" + names + ") VALUES (" + lits + ")");
        });
        const auto minted = dottalk::rowkeys::minted_rows_take();
        for (const auto& m : minted) {
            for (const auto& [name, value] : m.keys)
                if (upper(name) == upper(nr.key)) { key = trim(value); break; }
            added_recno_ = m.recno;
            break;
        }
        if (!added_recno_)
            return said.empty() ? uidef::words::tr("The row was not added.")
                                : uidef::sqllit::plain_refusal(said, nr.fields, nr.captions);
        added_key_ = key;
        return {};
    }

    std::uint64_t row_of_key(int, const std::string& key) override {
        return !key.empty() && key == added_key_ ? added_recno_ : 0;
    }
#else
    uidef::data::EditField row_delete_begin(int, std::uint64_t) override {
        uidef::data::EditField f;
        f.reason = "Deleting rows needs the root build (cascade_app).";
        return f;
    }
    std::string row_delete(int, const uidef::data::EditField&) override {
        return "Deleting rows needs the root build (cascade_app).";
    }
    uidef::data::NewRow row_add_begin(int) override {
        uidef::data::NewRow r;
        r.reason = "Adding rows needs the root build (cascade_app).";
        return r;
    }
    std::string row_add(int, const std::vector<std::pair<std::string, std::string>>&, std::string&) override {
        return "Adding rows needs the root build (cascade_app).";
    }
    std::uint64_t row_of_key(int, const std::string&) override { return 0; }
#endif

#ifdef UIDEF_HOST_IN_TREE
    std::string step_aside() override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng) return uidef::words::tr("No engine.");
        if (sqlsel::transaction_active()) return uidef::words::tr("End the active SQL transaction first.");
        aside_.clear();
        int n = 0;
        for (int i = 0; i < xbase::MAX_AREA; ++i) {
            const xbase::DbArea* a = eng->areaPtr(i);
            if (!a || !a->isOpen()) continue;
            n += staged_in(i);
            aside_.emplace_back(i, a->filename());
        }
        if (n) {
            aside_.clear();
            return uidef::words::tr("Commit or roll back the {n} staged change(s) first. This step writes to the same tables.", {{"n", std::to_string(n)}});
        }
        close_all();
        return {};
    }

    std::string come_back() override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng) return uidef::words::tr("No engine.");
        std::string wrong;
        for (const auto& [slot, file] : aside_) {
            try {
                eng->selectArea(slot);
                eng->area(slot).open(file);
                cli::index_upkeep::report(cli::index_upkeep::attach_for_upkeep(eng->area(slot)));   // as the host opened it
            } catch (const std::exception& e) {
                wrong += (wrong.empty() ? "" : "\n") + uidef::words::tr("{file} could not be opened again: {why}", {{"file", file}, {"why", e.what()}});
            }
        }
        aside_.clear();
        relations_api::clear_all_relations();
        attach(std::vector<uidef::data::Relation>(relations_), anchor_);
        home();
        return wrong.empty() ? wrong : wrong + "\n" + uidef::words::tr("Start the app again.");
    }
#endif

    int match_count(const std::string& child) override {
        return relations_api::match_count_for_child(child);
    }

    std::vector<std::string> tree_lines(int max_depth) override {
        std::vector<std::string> out;
        for (const auto& r : relations_api::list_tree_for_current_parent(true, max_depth))
            out.push_back(r.line);
        return out;
    }

    void detach() override {
        relations_api::clear_all_relations();
        relations_api::attach_engine(nullptr);
    }

    // "The gui can send a message to the engine to close the files" (owner
    // 2026-12-17). In-process the message is the shell's own CLOSE ALL.
    void close_all() override {
        xbase::XBaseEngine* eng = shell_engine();
        if (!eng) return;
#ifdef UIDEF_HOST_IN_TREE
        try {
            std::istringstream all("ALL");
            cmd_CLOSE(eng->area(eng->currentArea()), all);
        } catch (...) {}
#else
        // Standalone samples have no CLI runtime: close what the engine holds.
        for (int i = 0; i < xbase::MAX_AREA; ++i)
            if (auto* a = eng->areaPtr(i); a && a->isOpen()) { try { a->close(); } catch (...) {} }
#endif
    }

    // SHUTDOWN (shutdown.ini from the BIN slot), then the host destroys the
    // engine while the statics its areas call into are alive (2026-12-17 PT,
    // Windows MSVC close crash).
    void shutdown() override {
#ifdef UIDEF_HOST_IN_TREE
        if (xbase::XBaseEngine* eng = shell_engine()) {
            try {
                xbase::DbArea& cur = eng->area(eng->currentArea());
                std::istringstream none("");
                const std::filesystem::path bin =
                    dottalk::paths::get_slot(dottalk::paths::Slot::BIN);
                if (!bin.empty()) cmd_SHUTDOWN_from(cur, none, bin);
                else              cmd_SHUTDOWN(cur, none);
            } catch (...) {}
        }
#endif
        uidef_host_release();
    }

private:
#ifdef UIDEF_HOST_IN_TREE
    // Changes the TABLE buffer of one area holds.
    static int staged_in(int slot) {
        int n = 0;
        for (const auto& [recno, change] : dottalk::table::get_tb_const(slot).changes)
            n += std::max(1, static_cast<int>(change.new_values.size()));
        return n;
    }
    // The area holding the table whose file is named `stem`, or -1.
    static int area_of(const std::string& stem) {
        xbase::XBaseEngine* eng = shell_engine();
        for (int i = 0; eng && i < xbase::MAX_AREA; ++i) {
            const xbase::DbArea* a = eng->areaPtr(i);
            if (a && a->isOpen() && upper(std::filesystem::path(a->filename()).stem().string()) == upper(stem)) return i;
        }
        return -1;
    }
    // Selects the area that was selected before, when it goes. A default form
    // edits a table the app's own window does not show, so that window's
    // table stays the selected one; a designed screen's edit selects its table.
    struct BackTo {
        BackTo(xbase::XBaseEngine* e, bool on) : eng(on ? e : nullptr), at(e->currentArea()) {}
        ~BackTo() { if (eng) eng->selectArea(at); }
        BackTo(const BackTo&) = delete;
        BackTo& operator=(const BackTo&) = delete;
        xbase::XBaseEngine* eng;
        int at;
    };
    std::map<std::uint64_t, std::map<std::string, std::string>> unique_;   // open table -> UNIQUE key field -> why it is locked
    std::map<std::uint64_t, std::vector<uidef::rules::Link>> links_;       // open table -> its HARD relations
    std::vector<std::pair<int, std::string>> aside_;   // step_aside: the open tables, by area
    std::map<int, int> opened_;       // areas open_table() opened -> forms on them
#endif
    std::string anchor_;
    std::vector<uidef::data::Relation> relations_;
    std::uint64_t added_recno_ = 0;   // the row the last row_add wrote
    std::string added_key_;
    // Runs an engine command with its console output captured, trimmed. The
    // index's trace lines (on by default, DOTTALK_INDEX_TRACE) are left out:
    // the text ends up in a message box.
    template <class F> static std::string quietly(F&& f) {
#ifdef UIDEF_HOST_IN_TREE
        // The router keeps the buffer std::cout had when it was first used;
        // first used in here, it would keep one that is gone afterwards.
        (void)cli::OutputRouter::instance();
#endif
        std::ostringstream out;
        auto* old = std::cout.rdbuf(out.rdbuf());
        try { f(); } catch (const std::exception& x) { out << x.what(); }
        std::cout.rdbuf(old);
        return uidef::sqllit::without_trace(out.str());
    }
};

} // namespace

namespace uidef::data {
Provider& provider() {
#ifdef UIDEF_WITH_SERVER
    // Client mode (owner 2026-12-17, "definitely go client mode"): chosen once,
    // by the environment the launcher's -Server switch sets.
    static Provider& chosen = []() -> Provider& {
        if (const char* s = std::getenv("UIDEF_SERVER"); s && *s) return server_provider();
        static LocalProvider p;
        return p;
    }();
    return chosen;
#else
    static LocalProvider p;
    return p;
#endif
}
} // namespace uidef::data
