#pragma once
#include <string>
#include <cstddef>
namespace ldgf_live {
// Same runtime path canonicalization as the local geometry tool. Do not
// strip Necola aliases or fall back to a different checksum/name.
inline std::string canonicalModelName(const char* s,size_t n){
 if(!s||!n||n>256)return {};
 std::string name(s,n);
 for(char& c:name){
  if(c=='\\')c='/';
  if(c>='A'&&c<='Z')c=char(c-'A'+'a');
  if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='/'||c=='-'))return {};
 }
 if(name.rfind("models/",0)!=0)name="models/"+name;
 if(name.rfind("models/infected/",0)!=0&&name.rfind("models/survivors/",0)!=0)return {};
 if(name.size()<4||name.compare(name.size()-4,4,".mdl")||name.find("..")!=std::string::npos||name.find("//")!=std::string::npos||name.find("/./")!=std::string::npos)return {};
 const auto slash=name.rfind('/');
 if(slash==std::string::npos||name.size()-slash<=5)return {};
 return name;
}
}
