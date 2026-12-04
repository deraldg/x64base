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
  memo_fixture(root/"a","notes","memo A"); memo_fixture(root/"b","notes","memo B");
  memo_fixture(root/"a","tokens","token text",true);
  memo_fixture(root/"a","missing","lost sidecar"); fs::remove(root/"a/missing.dtx");
  memo_fixture(root/"a","corrupt","broken sidecar");
  memo_fixture(root/"a","sorted","zulu");
  {
   dottalk::memo::MemoStore store;
   require(store.open((root/"a/sorted.dtx").string(),dottalk::memo::OpenMode::OpenExisting).ok,"sort memo open");
   auto id=store.put_text_id("alpha"); require(id!=0,"sort memo append");
   xbase::DbArea area; area.open((root/"a/sorted.dbf").string());
   require(area.gotoRec64(3) && area.readCurrent() && area.set(2,std::to_string(id)) && area.writeCurrent(),"sort memo link");
  }
  { std::ofstream bad(root/"a/corrupt.dtx",std::ios::binary|std::ios::trunc); bad << "not a DTX"; }
  const auto memoDb=sql_bytes(root/"a/notes.dbf"),memoDtx=sql_bytes(root/"a/notes.dtx");
  {
   x64odbc::Session a(root/"a"),b(root/"b");
   auto ma=a.execute_select("SELECT NOTES FROM notes WHERE ID=1"),mb=b.execute_select("SELECT NOTES FROM notes WHERE ID=1");
   require(ma.rows.ok && mb.rows.ok && ma.rows.rows[0].values[0]=="memo A" && mb.rows.rows[0].values[0]=="memo B","memo root isolation");
   auto tok=a.execute_select("SELECT NOTES FROM tokens WHERE ID=1");
   require(tok.rows.ok && tok.rows.rows[0].values[0]=="token text","M16 reference decode");
   require(a.execute_select("SELECT ID FROM missing WHERE ID=1").rows.ok,"unselected missing memo blocked table");
   require(!a.execute_select("SELECT NOTES FROM missing WHERE ID=1").rows.ok,"missing memo silently read");
   require(!fs::exists(root/"a/missing.dtx"),"read created memo sidecar");
   require(a.execute_select("SELECT ID FROM corrupt WHERE ID=1").rows.ok,"unselected corrupt memo blocked table");
   require(!a.execute_select("SELECT NOTES FROM corrupt WHERE ID=1").rows.ok,"corrupt memo silently read");
   require(sql_bytes(root/"a/corrupt.dtx")=="not a DTX","read repaired corrupt sidecar");
   auto jm=a.execute_select("SELECT a.NOTES FROM notes a JOIN notes b ON a.ID=b.ID WHERE a.ID=1");
   require(jm.rows.ok && jm.rows.rows[0].values[0]=="memo A","memo JOIN decode");
   auto predicate=a.execute_select("SELECT ID FROM notes WHERE NOTES='memo A'");
   require(predicate.rows.ok && predicate.rows.rows.size()==1,"memo predicate used reference");
   auto sorted=a.execute_select("SELECT ID FROM sorted WHERE NOTES IS NOT NULL ORDER BY NOTES");
   require(sorted.rows.ok && sorted.rows.rows.size()==2 && std::stoll(sorted.rows.rows[0].values[0])==3,"memo ORDER BY used object ids");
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
  require(memoDb==sql_bytes(root/"a/notes.dbf") && memoDtx==sql_bytes(root/"a/notes.dtx"),"memo bytes changed");
  fs::remove_all(root);std::cout<<"standalone SQLsel roots, NULLs, JOIN, aggregate, errors and immutable files: PASS\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"; fixture retained: "<<root<<"\n";return 1;}
}
