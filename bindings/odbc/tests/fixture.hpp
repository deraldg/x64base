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
