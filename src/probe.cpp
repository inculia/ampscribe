// Inspect recognized audio and measure calibration renders on the native build.
#include <cstdio>
#include "Decode.h"
#include "Matching.h"
#include "Voice.h"
int main(int argc,char**argv){
 std::atomic<bool> stop{false};
 if((argc==4||argc==5)&&std::string(argv[1])=="--voice"){
  std::string file=argv[2],name=file.substr(file.find_last_of("/\\")+1);
  if(name.size()>96||!tt::validName(name))return 2;
  tt::Fingerprint fp;
  if(tt::fileAnalysis(file,fp,stop)!=tt::Error::Ok)return 3;
  auto profile=tt::analyzeProfile(fp,name);
  if(argc==5){
   int model=-1;
   const auto end=argv[4]+std::char_traits<char>::length(argv[4]);
   auto read=std::from_chars(argv[4],end,model);
   if(read.ec!=std::errc{}||read.ptr!=end||model<0||model>=NP)return 6;
   tt::switchModel(profile,model);
  }
  auto patch=tt::settings(profile);
  auto data=tt::voiceText(profile,patch);
  FILE* out=fopen(argv[3],"wbx");if(!out)return 4;
  bool ok=fwrite(data.data(),1,data.size(),out)==data.size();
  return fclose(out)||!ok?5:0;
 }
 for(int i=1;i<argc;i++){
  tt::Fingerprint f;
  tt::Error status=tt::fileAnalysis(argv[i],f,stop);
  if(status==tt::Error::Ok){
   auto p=tt::analyzeProfile(f,"reference");auto v=tt::settings(p);
   printf("%s [D %.1f, SAG %.0f, TOUCH %.0f, Sparkle %.0f, cab %.0f] ",patches[p.preset].title,v[Drive],v[Sag],v[Touch],v[Sparkle],v[Cab]);
  }
  printf("%s %d %.2f %.2f %.4f %.4f",argv[i],int(status),f.seconds,f.crest,f.decorrelation,f.flatness);
  for(auto value:f.db)printf(" %.3f",value);
  puts("");
 }
}
