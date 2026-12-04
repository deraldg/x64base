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
