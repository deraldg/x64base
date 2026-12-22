// @dottalk.file v1
// subsystem: sqlsel
// layer: test
// owns: explicit context isolation regression
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
#include "sqlsel/dml_context.hpp"
#include "sqlsel/select_context.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <chrono>
#include <stdexcept>

extern "C" xbase::XBaseEngine* shell_engine();
void cmd_LOCK(xbase::DbArea&, std::istringstream&);
namespace {
struct Capture {
    std::ostringstream text;
    std::streambuf* previous = std::cout.rdbuf(text.rdbuf());
    ~Capture() { std::cout.rdbuf(previous); }
};
void check(bool ok, const char* why) { if (!ok) throw std::runtime_error(why); }
std::string bytes(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void fixture(const std::filesystem::path& p, long long seed) {
    std::string error;
    check(xbase::dbf_create::create_dbf(p.string(),
        {{"ID", 'N', 18, 0}, {"LABEL", 'C', 12, 0, "", true}},
        xbase::dbf_create::Flavor::X64, error), error.c_str());
    xbase::DbArea a; a.open(p.string());
    for (int i=0;i<3;++i) {
        check(a.appendBlank(), "append fixture");
        check(a.set(1,std::to_string(seed+i)), "set fixture id");
        check(a.set(2,i==0 ? "" : "value"), "set fixture label");
        if (i==1) check(a.setFieldNull(2), "set stored null");
        check(a.writeCurrent(), "write fixture");
    }
}
bool has(const sqlsel::SelectResult& r, sqlsel::DiagnosticCode code) {
    for (const auto& d : r.diagnostics) if (d.code==code && d.is_error()) return true;
    return false;
}
void good(const sqlsel::SelectResult& r) {
    if (!r.rows.ok) {
        std::string why = "query failed: ";
        for (const auto& d:r.diagnostics) why += d.text;
        throw std::runtime_error(why);
    }
    for (const auto& d:r.diagnostics) check(!d.is_error(),d.text.c_str());
}
}
bool run_sqlsel_context_regression() {
    namespace fs = std::filesystem;
    const auto root=fs::temp_directory_path()/ ("sqlcontext_"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return false;
    bool ok=false;
    try {
        fs::create_directory(root/"a"); fs::create_directory(root/"b");
        const auto pa=root/"a/rows.dbf", pb=root/"b/rows.dbf";
        fixture(pa,100); fixture(pb,4294967296LL);
        const auto beforeA=bytes(pa), beforeB=bytes(pb);
        {
            xbase::DbArea a,b;
            a.open(pa.string(),xbase::DbArea::OpenMode::ReadOnly);
            b.open(pb.string(),xbase::DbArea::OpenMode::ReadOnly);
            a.gotoRec64(2); b.gotoRec64(3);
            sqlsel::SelectContext ca,cb;
            ca.resolve_table=[&](const std::string& name){ return name=="rows" ? &a : nullptr; };
            cb.resolve_table=[&](const std::string& name){ return name=="rows" ? &b : nullptr; };
            const int shell_area = shell_engine()->currentArea();
            Capture capture;
            for (int i=0;i<3;++i) {
                auto ra=sqlsel::execute_select(ca,"SELECT ID, LABEL FROM rows ORDER BY ID"); good(ra);
                auto rb=sqlsel::execute_select(cb,"SELECT ID FROM rows ORDER BY ID"); good(rb);
                check(ra.rows.rows.size()==3 && rb.rows.rows.size()==3,"result counts");
                check(std::stoll(ra.rows.rows[0].values[0])==100 &&
                      std::stoll(rb.rows.rows[0].values[0])==4294967296LL,"same-name roots contaminated");
                check(ra.rows.rows[0].cell_kind(1)==dottalk::TupleCellKind::Present &&
                      ra.rows.rows[1].cell_kind(1)==dottalk::TupleCellKind::Null,"blank versus stored NULL");
                check(a.recno64()==2 && b.recno64()==3,"cursor restoration");
            }
            auto nested=sqlsel::execute_select(cb,"SELECT ID FROM rows WHERE ID IN (SELECT ID FROM rows WHERE ID > 4294967296)");
            good(nested); check(nested.rows.rows.size()==2,"nested context resolution");
            auto empty=sqlsel::execute_select(ca,"SELECT ID FROM rows WHERE ID = 999"); good(empty); check(empty.rows.rows.empty(),"empty result");
            auto set=sqlsel::execute_select(ca,"SELECT ID FROM rows UNION SELECT ID FROM rows"); good(set); check(set.rows.rows.size()==3,"set operation context");
            auto agg=sqlsel::execute_select(ca,"SELECT SUM(ID) FROM rows"); good(agg);
            auto join=sqlsel::execute_select(ca,"SELECT a.ID FROM rows a INNER JOIN rows b ON a.ID = b.ID"); good(join); check(join.rows.rows.size()==3,"read-only JOIN");
            check(xbase::locks::reader_lock_holders(a).empty(),"JOIN lease cleanup");
            xbase::DbArea writer; writer.open(pa.string());
            const auto foreign=xbase::locks::new_owner(); std::string error;
            check(xbase::locks::try_lock_table(writer,foreign,&error),"writer fixture lock");
            auto conflict=sqlsel::execute_select(ca,"SELECT a.ID FROM rows a INNER JOIN rows b ON a.ID = b.ID");
            check(!conflict.rows.ok && has(conflict,sqlsel::DiagnosticCode::LockConflict),"JOIN contention diagnostic");
            xbase::locks::unlock_table(writer,foreign,&error); writer.close();
            check(has(sqlsel::execute_select(ca,"SELECT ID FROM absent"),sqlsel::DiagnosticCode::UnknownTable),"unknown table diagnostic");
            check(has(sqlsel::execute_select(ca,"SELECT MISSING FROM rows"),sqlsel::DiagnosticCode::UnknownColumn),"unknown column diagnostic");
            check(has(sqlsel::execute_select(ca,"SELECT ID"),sqlsel::DiagnosticCode::Syntax),"syntax diagnostic");
            bool resolved=false;
            sqlsel::SelectContext broken;
            broken.resolve_table=[&](const std::string&)->xbase::DbArea* { resolved=true; throw std::domain_error("resolver failure"); };
            check(has(sqlsel::execute_select(broken,"DELETE FROM rows"),sqlsel::DiagnosticCode::Unsupported) && !resolved,"DML rejected before resolution");
            check(has(sqlsel::execute_select(broken,"SELECT ID FROM rows"),sqlsel::DiagnosticCode::Internal),"resolver exception diagnostic");
            good(sqlsel::execute_select(cb,"SELECT ID FROM rows"));
            sqlsel::SelectContext partial;
            partial.resolve_table=[&](const std::string& name)->xbase::DbArea* {
                if (name=="rows") return &a;
                throw std::runtime_error("nested resolver failure");
            };
            check(has(sqlsel::execute_select(partial,"SELECT ID FROM rows WHERE ID IN (SELECT ID FROM absent)"),
                      sqlsel::DiagnosticCode::Internal),"nested resolver exception");
            sqlsel::SelectContext reentrant;
            reentrant.resolve_table=[&](const std::string&)->xbase::DbArea* {
                auto inner=sqlsel::execute_select(cb,"SELECT ID FROM rows"); good(inner);
                check(std::stoll(inner.rows.rows[0].values[0])==4294967296LL,"reentrant other context");
                return &a;
            };
            good(sqlsel::execute_select(reentrant,"SELECT ID FROM rows"));
            check(shell_engine()->currentArea()==shell_area,"external query changed selected shell area");
            check(capture.text.str().empty(),"external query rendered CLI output");
            check(xbase::locks::try_lock_read(a,ca.lock_owner,&error),"WHO reader lease");
            std::istringstream who("WHO READERS");
            cmd_LOCK(a,who);
            check(capture.text.str().find(ca.lock_owner.id)!=std::string::npos,"LOCK WHO omitted reader owner");
            xbase::locks::unlock_read(a,ca.lock_owner,&error);
            check(a.recno64()==2 && b.recno64()==3,"error cursor restoration");
        }
        check(bytes(pa)==beforeA && bytes(pb)==beforeB,"query changed DBF bytes");
        {
            // DQ-0198: locks name the member logged in NOW. The CLI's context
            // already exists here (the queries above used it), which is the
            // case of a USER LOGIN after the first SQL statement.
            struct MemberBack {
                std::string was=xbase::locks::current_owner().member;
                ~MemberBack() { xbase::locks::set_current_member(was); }
            } member_back;
            const std::string id=sqlsel::dml_context_owner(sqlsel::current_dml_context()).id;
            xbase::locks::set_current_member("member.context.probe");
            const auto& cli_owner=sqlsel::dml_context_owner(sqlsel::current_dml_context());
            check(cli_owner.member=="member.context.probe" && cli_owner.id==id,"the CLI context follows a login");
            const auto connection=sqlsel::create_dml_context();
            check(sqlsel::dml_context_owner(*connection).member=="member.context.probe","a connection's owner names the member");
        }
        ok=true;
    } catch (const std::exception& e) { std::cout << "SQLCONTEXT failure: " << e.what() << "\n"; }
    std::error_code ec; fs::remove_all(root,ec);
    if (ec) ok=false;
    std::cout << "SQLCONTEXT isolation, diagnostics, NULLs, cursors, JOIN locks: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}
