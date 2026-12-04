// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: isolated native DBF fixtures for ODBC read-only tests
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#pragma once
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "memo/memostore.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>
inline void sql_fixture(const std::filesystem::path& root, long long seed) {
 std::string error;
 if(!xbase::dbf_create::create_dbf((root/"rows.dbf").string(),{{"ID",'N',18,0},{"LABEL",'C',12,0,"",true}},xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
 xbase::DbArea a;a.open((root/"rows.dbf").string());
 for(int i=0;i<3;++i) {
  if(!a.appendBlank() || !a.set(1,std::to_string(seed+i)) || !a.set(2,i==0 ? "abcdef" : "")) throw std::runtime_error("fixture write");
  if(i==1 && !a.setFieldNull(2)) throw std::runtime_error("fixture null");
  if(!a.writeCurrent()) throw std::runtime_error("fixture flush");
 }
}
inline std::string sql_bytes(const std::filesystem::path& p) {std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
inline void memo_fixture(const std::filesystem::path& root, const std::string& name,
                         const std::string& payload, bool token=false) {
 std::string error;
 if(!xbase::dbf_create::create_dbf((root/(name+".dbf")).string(),
    {{"ID",'N',4,0},{"NOTES",'M',token ? 16u : 8u,0,"",true}},
    xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
 dottalk::memo::MemoStore store;
 if(!store.open((root/(name+".dtx")).string(),dottalk::memo::OpenMode::TruncateAndCreate).ok)
    throw std::runtime_error("memo fixture open");
 const auto id=store.put_text_id(payload,&error);
 if(!id) throw std::runtime_error(error);
 std::string readback;
 if(!store.get_text_id(id,readback) || readback!=payload) throw std::runtime_error("memo fixture readback");
 xbase::DbArea area; area.open((root/(name+".dbf")).string());
 for(int row=1;row<=3;++row) {
    if(!area.appendBlank() || !area.set(1,std::to_string(row))) throw std::runtime_error("memo fixture append");
    if(row==1 && !area.set(2,token ? store.ref_from_object_id(id).token : std::to_string(id))) throw std::runtime_error("memo fixture reference");
    if(row==3 && !area.set(2,"")) throw std::runtime_error("memo fixture empty");
    if(row==2 && !area.setFieldNull(2)) throw std::runtime_error("memo fixture NULL");
    if(!area.writeCurrent()) throw std::runtime_error("memo fixture write");
 }
}
// D7 (ODBC-018). The engine has no writer for a binary memo, so the fixture
// writes the payload with the ordinary DTX writer, then sets the VFP binary
// flag (0x04) on the NOTES descriptor and, when asked, flips the one object's
// payload kind to Binary. Both patches are verified by reading them back.
inline void patch_byte(const std::filesystem::path& p, std::size_t offset, unsigned char value) {
 std::fstream f(p,std::ios::in|std::ios::out|std::ios::binary);
 f.seekp(static_cast<std::streamoff>(offset)); f.put(static_cast<char>(value));
 if(!f) throw std::runtime_error("fixture patch");
}
inline std::size_t descriptor_offset(const std::filesystem::path& dbf, const std::string& name) {
 const auto bytes=sql_bytes(dbf);
 const auto at=bytes.find(name+std::string(1,'\0'),32);
 if(at==std::string::npos) throw std::runtime_error("fixture descriptor "+name);
 return at;
}
inline void binary_memo_fixture(const std::filesystem::path& root, const std::string& name,
                                const std::string& payload, bool binary_kind, bool token=false) {
 memo_fixture(root,name,payload,token);
 const auto dbf=root/(name+".dbf");
 const auto at=descriptor_offset(dbf,"NOTES");
 patch_byte(dbf,at+18,static_cast<unsigned char>(sql_bytes(dbf)[at+18]|0x04));
 if(binary_kind) patch_byte(root/(name+".dtx"),dottalk::memo::dtx::kHeaderBytes+6,
    static_cast<unsigned char>(dottalk::memo::dtx::PayloadKind::Binary));
 xbase::DbArea area; area.open(dbf.string(),xbase::DbArea::OpenMode::ReadOnly);
 if(area.fieldExtras().size()<2 || !area.fieldExtras()[1].binary || !area.fieldExtras()[1].nullable)
    throw std::runtime_error("fixture binary flag");
 dottalk::memo::MemoStore store;
 if(!store.open_read_only((root/(name+".dtx")).string()).ok) throw std::runtime_error("fixture dtx reopen");
 const auto st=store.stat(store.ref_from_object_id(1));
 if(!st.exists || (st.kind==dottalk::memo::MemoPayloadKind::Binary)!=binary_kind) throw std::runtime_error("fixture payload kind");
}
// A table whose STAMP column (T) SELECT cannot decode over ODBC yet.
inline void stamp_fixture(const std::filesystem::path& root) {
 std::string error;
 if(!xbase::dbf_create::create_dbf((root/"stamped.dbf").string(),{{"ID",'N',4,0},{"STAMP",'T',8,0}},
    xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
 xbase::DbArea area; area.open((root/"stamped.dbf").string());
 for(int row=1;row<=2;++row)
    if(!area.appendBlank() || !area.set(1,std::to_string(row)) || !area.writeCurrent()) throw std::runtime_error("stamp fixture");
}
inline void typed_fixture(const std::filesystem::path& root) {
 std::string error;
 if(!xbase::dbf_create::create_dbf((root/"typed.dbf").string(),{{"AMOUNT",'N',20,4},{"DAY",'D',8,0},{"FLAG",'L',1,0}},xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
 xbase::DbArea a;a.open((root/"typed.dbf").string());
 if(!a.appendBlank() || !a.set(1,"12345678901234.5678") || !a.set(2,"20240229") || !a.set(3,"T") || !a.writeCurrent()) throw std::runtime_error("typed fixture write");
 if(!a.appendBlank() || !a.writeCurrent()) throw std::runtime_error("blank typed fixture");
 if(!xbase::dbf_create::create_dbf((root/"precise.dbf").string(),{{"VALUE",'B',8,0}},xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
 xbase::DbArea b;b.open((root/"precise.dbf").string());
 if(!b.appendBlank() || !b.set(1,"0.12345678901234566") || !b.writeCurrent()) throw std::runtime_error("precise double fixture");
}
