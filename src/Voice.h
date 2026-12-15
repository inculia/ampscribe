#pragma once
#include "Params.h"
#include <charconv>

namespace tt {
struct Voice {Profile profile;Patch patch;};
inline std::string voiceText(const Profile& profile,const Patch& values){
 std::string text="TONETRACE2\n"+encode(profile)+"\n";
 for(int i=0;i<N;i++)text+=std::to_string(int(std::lround(values[i]*100)))+"\n";
 return text;
}
inline bool parseVoice(const std::string& text,Voice& out){
 if(text.size()>1024||text.compare(0,11,"TONETRACE2\n"))return false;
 size_t cut=text.find('\n',11);
 Voice voice{};
 if(cut==text.npos||!decode(text.substr(11,cut-11),voice.profile))return false;
 const char* e=text.data()+text.size();
 const char* pos=text.data()+cut+1;
 for(int i=0;i<N;i++){
  int value=0;
  auto r=std::from_chars(pos,e,value);
  if(r.ec!=std::errc{}||r.ptr>=e||*r.ptr!='\n')return false;
  if(value<std::lround(lo[i]*100)||value>std::lround(hi[i]*100))return false;
  voice.patch[i]=value*.01f;pos=r.ptr+1;
 }
 if(pos!=e)return false;
 out=voice;return true;
}
}
