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
#include "session/session.hpp"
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
  std::string blob; for(int i=0;i<256;++i) blob.push_back(static_cast<char>(i));
  binary_memo_fixture(root/"a","blobs",blob,true);
  binary_memo_fixture(root/"a","blobtext",blob,false);
  binary_memo_fixture(root/"a","blobtok",blob,true,true);
  binary_memo_fixture(root/"a","textbad","not text",true);
  { // A TEXT column whose object is Binary: reading it as text must refuse.
   const auto dbf=root/"a/textbad.dbf"; const auto at=descriptor_offset(dbf,"NOTES");
   patch_byte(dbf,at+18,static_cast<unsigned char>(sql_bytes(dbf)[at+18]&~0x04));
  }
  stamp_fixture(root/"a");
  { // General: no flavour creates G, so retype a C(8) descriptor in place.
   std::string error;
   require(xbase::dbf_create::create_dbf((root/"a/general.dbf").string(),{{"ID",'N',4,0},{"PIC",'C',8,0}},
       xbase::dbf_create::Flavor::X64,error),"general create");
   { xbase::DbArea g; g.open((root/"a/general.dbf").string());
     require(g.appendBlank() && g.set(1,"1") && g.writeCurrent(),"general row"); }
   patch_byte(root/"a/general.dbf",descriptor_offset(root/"a/general.dbf","PIC")+11,'G');
  }
  const auto blobDb=sql_bytes(root/"a/blobs.dbf"),blobDtx=sql_bytes(root/"a/blobs.dtx");
  std::string ole("\x15\x1c",2); ole+=std::string("PBrush\0\0BM",10); ole.push_back('\xff');
  vfp_fpt_fixture(root/"a",std::string("caf\xe9 \x80",6),ole);
  const auto vfpDb=sql_bytes(root/"a/vfpmemo.dbf"),vfpFpt=sql_bytes(root/"a/vfpmemo.fpt");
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
   // D7 binary memo (ODBC-018): payload bytes, either DTX kind, M8 and M16.
   for(const char* table:{"blobs","blobtext","blobtok"}) {
    auto br=a.execute_select(std::string("SELECT ID, NOTES FROM ")+table+" ORDER BY ID");
    require(br.rows.ok && br.rows.rows.size()==3,"binary memo select");
    require(br.rows.columns[1].ftype=='W',"binary memo not reported as binary");
    require(br.rows.rows[0].values[1]==blob,"binary memo payload bytes changed");
    require(br.rows.rows[1].cell_kind(1)==dottalk::TupleCellKind::Null,"binary NULL became a value");
    require(br.rows.rows[2].cell_kind(1)==dottalk::TupleCellKind::Present && br.rows.rows[2].values[1].empty(),"binary empty became NULL");
   }
   {
    const auto fields=a.describe_table("blobs");
    require(fields.size()==2 && fields[1].type=='W' && a.describe_table("notes")[1].type=='M',"binary memo catalog type");
   }
   require(!a.execute_select("SELECT NOTES FROM textbad WHERE ID=1").rows.ok,"text memo read a Binary object");
   auto bj=a.execute_select("SELECT a.NOTES FROM blobs a JOIN blobs b ON a.ID=b.ID WHERE a.ID=1");
   require(bj.rows.ok && bj.rows.columns[0].ftype=='W' && bj.rows.rows[0].values[0]==blob,"binary memo JOIN decode");
   auto mixed=a.execute_select("SELECT a.NOTES FROM blobs a JOIN notes b ON a.ID=b.ID");
   require(!mixed.rows.ok && mixed.diagnostics.back().code==sqlsel::DiagnosticCode::Unsupported,"mixed binary/text memo name guessed");
   {
    const auto gf=a.describe_table("general");
    require(gf.size()==2 && gf[1].type=='G',"General catalog type");
    auto gid=a.execute_select("SELECT ID FROM general");
    require(gid.rows.ok && gid.rows.rows.size()==1,"unselected General blocked its table");
    auto gpic=a.execute_select("SELECT PIC FROM general");
    require(!gpic.rows.ok && gpic.diagnostics.back().code==sqlsel::DiagnosticCode::Unsupported,"General read without a decoder");
    require(a.execute_select("SELECT a.ID FROM general a JOIN general b ON a.ID=b.ID").rows.ok,"unselected General blocked JOIN");
   }
   // AIF-117: a calculation with no answer is an error with its own SQLSTATE.
   for(const auto& [sql,state]:std::vector<std::pair<std::string,std::string>>{
        {"SELECT ID/(ID-ID) FROM notes","22012"},{"SELECT MOD(ID,0) FROM notes","22012"},
        {"SELECT ID FROM notes WHERE ID/0=1","22012"},{"SELECT SUM(ID/0) FROM notes","22012"},
        {"SELECT ID, SUM(ID)/0 FROM notes GROUP BY ID","22012"},
        {"SELECT ID FROM notes GROUP BY ID HAVING SUM(ID)/0>1","22012"},
        {"SELECT a.ID FROM notes a JOIN notes b ON a.ID/0=b.ID","22012"},
        {"SELECT CAST('abc' AS INTEGER) FROM notes","22018"},{"SELECT ID FROM notes WHERE CAST('abc' AS DOUBLE)=1","22018"}}) {
    auto r=a.execute_select(sql);
    require(!r.rows.ok && !r.diagnostics.empty() && r.diagnostics.back().sqlstate()==state,
            (sql+" gave "+(r.diagnostics.empty()?std::string("no diagnostic"):std::string(r.diagnostics.back().sqlstate())+" "+r.diagnostics.back().text)).c_str());
   }
   {
    auto r=a.execute_select("SELECT ID/NULLIF(0,0), CAST('' AS INTEGER) FROM notes WHERE ID=1");
    require(r.rows.ok && r.rows.rows[0].cell_kind(0)==dottalk::TupleCellKind::Null && r.rows.rows[0].cell_kind(1)==dottalk::TupleCellKind::Null,"NULLIF or CAST of a blank is not NULL");
   }
   { // FoxPro/VFP .fpt: M as UTF-8 text by language driver, G as raw bytes.
    auto vm=a.execute_select("SELECT NOTES FROM vfpmemo WHERE ID=1");
    require(vm.rows.ok && vm.rows.columns[0].ftype=='M' && vm.rows.rows[0].values[0]=="caf\xc3\xa9 \xe2\x82\xac","VFP text memo");
    auto vg=a.execute_select("SELECT PIC FROM vfpmemo WHERE ID=1");
    require(vg.rows.ok && vg.rows.columns[0].ftype=='G' && vg.rows.rows[0].values[0]==ole,"VFP General raw bytes");
    auto vw=a.execute_select("SELECT BLB FROM vfpmemo WHERE ID=1");   // DQ-0242: bytes, not text
    require(vw.rows.ok && vw.rows.columns[0].ftype=='W' && vw.rows.rows[0].values[0]==std::string("caf\xe9 \x80",6),"VFP Blob raw bytes");
    require(!a.execute_select("SELECT BLB FROM vfpmemo WHERE ID=3").rows.ok,"VFP Blob on another block type was read");
    auto vn=a.execute_select("SELECT NOTES, PIC FROM vfpmemo WHERE ID=2");
    require(vn.rows.ok && vn.rows.rows[0].values[0].empty() && vn.rows.rows[0].values[1].empty(),"VFP null memo");
    auto vbad=a.execute_select("SELECT NOTES FROM vfpmemo WHERE ID=3");
    require(!vbad.rows.ok,"VFP memo past EOF was read");
    require(a.execute_select("SELECT ID FROM vfpmemo WHERE ID=3").rows.ok,"unselected bad VFP memo blocked its table");
   }
   // D7 pruning (ODBC-018): an unused field a JOIN source cannot decode does not fail it.
   for(const char* q:{"SELECT a.ID FROM stamped a JOIN stamped b ON a.ID=b.ID",
                      "SELECT a.ID, b.ID FROM stamped a LEFT JOIN rows b ON a.ID=b.ID ORDER BY a.ID",
                      "SELECT COUNT(*) FROM stamped a JOIN stamped b ON a.ID=b.ID",
                      "SELECT a.ID*2 FROM stamped a JOIN stamped b ON a.ID=b.ID",
                      "SELECT a.ID FROM stamped a JOIN stamped b ON a.ID=b.ID JOIN stamped c ON b.ID=c.ID",
                      "SELECT a.ID FROM missing a JOIN missing b ON a.ID=b.ID",
                      "SELECT a.ID FROM corrupt a JOIN stamped b ON a.ID=b.ID WHERE b.ID=1"}) {
    auto r=a.execute_select(q);
    if(!r.rows.ok) throw std::runtime_error(std::string("unused undecodable field blocked JOIN: ")+q+" -- "+(r.diagnostics.empty() ? std::string() : r.diagnostics.back().text));
   }
   auto counted=a.execute_select("SELECT COUNT(*) FROM stamped a JOIN stamped b ON a.ID=b.ID");
   require(counted.rows.rows[0].values[0]=="2","pruned JOIN count");
   for(const char* q:{"SELECT a.STAMP FROM stamped a JOIN stamped b ON a.ID=b.ID",
                      "SELECT * FROM stamped a JOIN stamped b ON a.ID=b.ID",
                      "SELECT a.* FROM stamped a JOIN stamped b ON a.ID=b.ID",
                      "SELECT a.ID FROM stamped a JOIN stamped b ON a.ID=b.ID WHERE a.STAMP IS NULL",
                      "SELECT a.ID, a.NOTES FROM missing a JOIN missing b ON a.ID=b.ID"})
    require(!a.execute_select(q).rows.ok,"referenced undecodable field was skipped");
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
  require(blobDb==sql_bytes(root/"a/blobs.dbf") && blobDtx==sql_bytes(root/"a/blobs.dtx"),"binary memo bytes changed");
  require(vfpDb==sql_bytes(root/"a/vfpmemo.dbf") && vfpFpt==sql_bytes(root/"a/vfpmemo.fpt"),"VFP table or .fpt bytes changed");
  fs::remove_all(root);std::cout<<"standalone SQLsel roots, NULLs, JOIN, aggregate, errors and immutable files: PASS\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"; fixture retained: "<<root<<"\n";return 1;}
}
