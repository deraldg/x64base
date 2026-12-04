// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: standalone SQLsel read-only connection isolation proof
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
// Real standalone consumer; no shell engine, workareas or CLI stubs.
#include "session.hpp"
#include "fixture.hpp"
#include <chrono>
#include <iostream>
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(){
 namespace fs=std::filesystem;
 auto root=fs::temp_directory_path()/("sqlsel-native-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return 2;
 try {
  fs::create_directory(root/"a");fs::create_directory(root/"b");sql_fixture(root/"a",100);sql_fixture(root/"b",4294967296LL);
  auto beforeA=sql_bytes(root/"a/rows.dbf"),beforeB=sql_bytes(root/"b/rows.dbf");
  {
   x64odbc::Session a(root/"a"),b(root/"b");
   for(int i=0;i<3;++i){
    auto ra=a.execute_select("SELECT ID, LABEL FROM rows ORDER BY ID"),rb=b.execute_select("SELECT ID FROM rows WHERE ID IN (SELECT ID FROM rows)");
    require(ra.rows.ok && rb.rows.ok,"two-root execution");
    require(ra.rows.rows.size()==3 && rb.rows.rows.size()==3,"row counts");
    require(std::stoll(ra.rows.rows[0].values[0])==100 && std::stoll(rb.rows.rows[0].values[0])==4294967296LL,"context isolation");
    require(ra.rows.rows[1].cell_kind(1)==dottalk::TupleCellKind::Null && ra.rows.rows[2].cell_kind(1)==dottalk::TupleCellKind::Present,"NULL vs blank");
   }
   require(a.execute_select("SELECT a.ID FROM rows a JOIN rows b ON a.ID=b.ID").rows.ok,"native read-only JOIN");
   auto qualified=a.execute_select("SELECT a.ID, b.ID FROM rows a JOIN rows b ON a.ID=b.ID WHERE a.ID=100 ORDER BY b.ID");
   require(qualified.rows.ok && qualified.rows.columns[0].name=="a.ID" &&
       qualified.rows.columns[1].name=="b.ID" && qualified.rows.rows.size()==1 &&
       qualified.rows.rows[0].values[0]==qualified.rows.rows[0].values[1],
       "ODBC labels changed internal qualified names or resolution");
   require(a.execute_select("SELECT SUM(ID) FROM rows").rows.ok,"native aggregate");
   require(!a.execute_select("SELECT FILE('rows.dbf') FROM rows").rows.ok,"host FILE function leaked into native core");
   auto missing=a.execute_select("SELECT ID FROM absent");require(!missing.rows.ok && missing.diagnostics[0].code==sqlsel::DiagnosticCode::UnknownTable,"missing diagnostic");
   require(!a.execute_select("DELETE FROM rows WHERE ID=100").rows.ok,"DML accepted");
   a.disconnect();require(b.execute_select("SELECT ID FROM rows").rows.ok,"disconnect affected other session");
  }
  require(beforeA==sql_bytes(root/"a/rows.dbf") && beforeB==sql_bytes(root/"b/rows.dbf"),"table bytes changed");
  fs::remove_all(root);std::cout<<"standalone SQLsel roots, NULLs, JOIN, aggregate, errors and immutable files: PASS\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"; fixture retained: "<<root<<"\n";return 1;}
}
