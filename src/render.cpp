// Offline, single guitar input -> stereo 48 kHz float32 for tests and auditions.
#include "Engine.h"
#include "Voice.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
int main(int argc,char**argv){
 int n=0,first=2;
 Patch p=defaults;tt::Curve curve{};tt::Tuning tuning{};
 if(argc>=2&&std::string(argv[1])=="--voice"){
  if(argc<3)return 2;
  std::ifstream file(argv[2],std::ios::binary);
  if(!file)return 3;
  tt::Voice voice{};
  std::string data((std::istreambuf_iterator<char>(file)),{});
  if(!tt::parseVoice(data,voice))return 4;
  p=voice.patch;curve=voice.profile.audible();tuning=voice.profile.applied();n=voice.profile.preset;first=3;
 }else if(argc>=2){
  n=std::clamp(atoi(argv[1]),0,NP-1);
  p=patches[n].values;
 }
 for(int i=first;i+1<argc;i+=2){
  int index=atoi(argv[i]);double value=atof(argv[i+1]);
  if(index<0||index>=N||!std::isfinite(value)||value<lo[index]||value>hi[index])return 5;
  p[index]=float(value);
 }
 p=calibrated(p,tuning);
 Amp dsp;dsp.reset(48000,p,curve,n,tuning.trim);float x,y[2];
 while(fread(&x,sizeof(float),1,stdin)){
  dsp.tick(x,x,y[0],y[1]);if(fwrite(y,sizeof(float),2,stdout)!=2)return 6;
 }
 return ferror(stdin)||fflush(stdout)?7:0;
}
