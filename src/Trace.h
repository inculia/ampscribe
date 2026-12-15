#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace tt {
constexpr int bands=14;
using Curve=std::array<float,bands>;
inline double center(int i){return 80*std::exp2(.5*i);}
constexpr double tau=6.28318530717958647692;

// Append only. TA1, TA2, host state and old .ttai voices store this index.
enum Family { USClean, USEdge, Studio, Chime, Tweed, Stack, Modern, EndTone,
              Prism, Iron, Fuzz, families };
static_assert(EndTone==7);
// The inferred settings travel with the source. Manually trying another
// family never destroys the original AI result. Store units at knob precision.
struct Estimate {
 int family=0, drive10=0, sag=0, touch=0, sparkle=0, cutoff10=280;
};
// Relative to the front-panel knobs. The fourth value only trims the wet signal.
struct Tuning {
 float drive=0,touch=0,sag=0,trim=0;
 bool active() const {return drive||touch||sag;}
};
using Dynamics=std::array<float,6>;
struct Profile {
 Estimate estimate{};
 int preset=0;
 bool loaded=false,personal=false;
 int tenths=0,width=0;
 Curve target{},eq{};
 std::string name;
 // An unedited band always follows its own calibration. A hand-set value
 // survives a new take and mode changes, until the user releases that band.
 unsigned edited=0;
 Curve manual{},ampEQ{};
 bool bypassEQ=false,withAmp=true,hasDynamics=false;
 Dynamics dynamics{};
 Tuning tuning{};
 bool hasEQ()const{return loaded||edited;}
 bool tuned()const{return withAmp&&tuning.active();}
 Tuning applied()const{return tuned()?tuning:Tuning{};}
 const Curve& automatic()const{return tuned()?ampEQ:eq;}
 bool pinned(int i)const{return (edited&(1u<<i))!=0;}
 float band(int i)const{return pinned(i)?manual[i]:automatic()[i];}
 void adjust(int i,float value){
  auto db=std::clamp(.01f*std::round(value*100),-6.f,6.f);
  if(!loaded&&db==0){edited&=~(1u<<i);return;}
  edited|=1u<<i;manual[i]=db;
 }
 Curve audible()const{
  Curve result{};
  if(!bypassEQ)for(int i=0;i<bands;i++)result[i]=band(i);
  return result;
 }
};
// A small ASCII component state with no paths, source audio, or external dependencies.
// Store the actual filter gains so old matches recall even after future analyzer changes.
inline std::string encode(const Profile& p){
 const int flags=(p.hasDynamics?1:0)|(p.tuning.active()?2:0)|(!p.withAmp?4:0)|
                 (p.bypassEQ?8:0)|(p.edited?16:0);
 std::string out=flags?"TA2":"TA1";
 auto byte=[&](unsigned a){constexpr char hex[]="0123456789ABCDEF";out+=hex[(a>>4)&15];out+=hex[a&15];};
 auto word=[&](int v){byte(unsigned(v)>>8);byte(unsigned(v));};
 byte(p.preset);
 byte(!p.loaded?0:p.personal?2:1);
 if(flags){
  byte(flags);
  if(p.hasDynamics)for(float x:p.dynamics)word(int(std::lround(x*100)));
  if(p.tuning.active()){
   byte(int(std::lround(10*p.tuning.drive))+64);
   byte(int(std::lround(p.tuning.touch))+64);
   byte(int(std::lround(p.tuning.sag))+64);
   word(int(std::lround(p.tuning.trim*100))+16384);
   for(float x:p.ampEQ)word(int(std::lround(x*100))+16384);
  }
  if(p.edited){
   word(p.edited);
   for(int i=0;i<bands;i++)if(p.pinned(i))word(int(std::lround(p.manual[i]*100))+16384);
  }
 }
 if(p.loaded){
  word(p.tenths);byte(p.width);
  const auto& a=p.estimate;
  byte(a.family);word(a.drive10);byte(a.sag);byte(a.touch);byte(a.sparkle);word(a.cutoff10);
  for(auto q:p.target)word(int(std::lround(100*q))+16384);
  for(auto q:p.eq)word(int(std::lround(100*q))+16384);
  for(unsigned char c:p.name)byte(c);
 }
 return out;
}
inline bool validName(const std::string& name){
 size_t i=0;
 while(i<name.size()){
  unsigned char head=name[i++];
  if(head<128){if(head<32||head==127||head==47||head==92)return false;continue;}
  if(head<194||head>244)return false;
  int n=head<224?1:head<240?2:3;
  unsigned scalar=head&((1u<<(6-n))-1);
  for(int j=0;j<n;j++){
   if(i>=name.size()||(name[i]&0xc0)!=0x80)return false;
   scalar=(scalar<<6)|(name[i++]&63);
  }
  if((n==2&&scalar<2048)||(n==3&&scalar<65536)||scalar>0x10ffff||
     (scalar>=0xd800&&scalar<=0xdfff))return false;
 }
 return true;
}
inline bool decode(const std::string& s,Profile& out){
 const bool extended=!s.compare(0,3,"TA2");
 if(s.size()<7||s.size()>509||s.size()%2==0||(!extended&&s.compare(0,3,"TA1")))return false;
 for(size_t j=3;j<s.size();j++){
  char c=s[j];
  if(!((c>='0'&&c<='9')||(c>='A'&&c<='F')))return false;
 }
 size_t i=3;
 auto digit=[&](){char c=s[i++];return c<='9'?c-'0':c-'A'+10;};
 auto byte=[&](){int a=digit();return 16*a+digit();};
 auto word=[&](){int a=byte();return 256*a+byte();};
 Profile p;
 p.preset=byte();int state=byte();
 if(p.preset>=families||state>2)return false;
 if(extended){
  if(i+2>s.size())return false;
  int flags=byte();
  if(!flags||flags>31)return false;
  p.withAmp=!(flags&4);p.bypassEQ=flags&8;
  if(flags&1){
   if(!state||i+4*p.dynamics.size()>s.size())return false;
   p.hasDynamics=true;
   for(float& x:p.dynamics){x=word()*.01f;if(x>60)return false;}
  }
  if(flags&2){
   if(state!=2||i+10+4*bands>s.size())return false;
   auto& t=p.tuning;
   t.drive=(byte()-64)*.1f;t.touch=float(byte()-64);t.sag=float(byte()-64);t.trim=(word()-16384)*.01f;
   if(!t.active()||std::abs(t.drive)>3||std::abs(t.touch)>16||std::abs(t.sag)>12||std::abs(t.trim)>4)return false;
   for(float& x:p.ampEQ){x=(word()-16384)*.01f;if(std::abs(x)>6)return false;}
  }
  if(flags&16){
   if(i+4>s.size())return false;
   p.edited=unsigned(word());
   if(!p.edited||p.edited>=(1u<<bands))return false;
   for(int j=0;j<bands;j++)if(p.pinned(j)){
    if(i+4>s.size())return false;
    p.manual[j]=(word()-16384)*.01f;
    if(std::abs(p.manual[j])>6)return false;
   }
  }
 }
 if(!state&&i!=s.size())return false;
 if(state){
  const size_t end=i+22+8*bands;
  if(s.size()<end||s.size()>end+216)return false;
  p.loaded=true;p.personal=state==2;
  p.tenths=word();p.width=byte();
  auto& a=p.estimate;
  a.family=byte();a.drive10=word();a.sag=byte();a.touch=byte();a.sparkle=byte();a.cutoff10=word();
  if(p.width>100||a.family>=families||a.drive10>480||a.sag>100||a.touch>100||
     a.sparkle>100||a.cutoff10<280||a.cutoff10>900)return false;
  for(float& q:p.target){q=(word()-16384)*.01f;if(q>0||q< -120)return false;}
  for(float& q:p.eq){q=(word()-16384)*.01f;if(std::abs(q)>9)return false;}
  while(i<s.size())p.name+=char(byte());
  if(!validName(p.name))return false;
 }
 out=p;return true;
}

// One producer (audio), one consumer (editor). The UI reads the buffer only
// after completion and never requests another take until it has finished reading.
struct Sample {float wet,l,r;};
class Take {
 static constexpr unsigned maxFrames=5*48000;
 std::array<Sample,maxFrames> data{};
 std::atomic<unsigned> request{0},complete{0},progress{0};
 unsigned serial=0; // editor only
 unsigned current=0,n=0,target=0,step=1,phase=0;
 double rate=0;
 bool armed=false;
public:
 unsigned begin(){
  if(!++serial)++serial;
  progress.store(0);request.store(serial);return serial;
 }
 void cancel(){request.store(0);}
 int percent() const {return int(progress.load());}
 bool read(unsigned id,std::vector<Sample>& dst,double& sr)const{
  if(!id||complete.load(std::memory_order_acquire)!=id||request.load()!=id)return false;
  sr=rate;dst.assign(data.begin(),data.begin()+target);return true;
 }
 bool block(double sr) {
  unsigned id=request.load(std::memory_order_acquire);
  if(!id||complete.load()==id)return false;
  if(id!=current||sr!=rate*step){
   current=id;step=unsigned(std::max(1.,std::ceil(sr/48000.)));rate=sr/step;
   target=std::clamp(unsigned(std::lround(5*rate)),1u,maxFrames);
   n=phase=0;armed=false;
  }
  return true;
 }
 void push(float x,float left,float right){
  if(n>=target)return;
  if(!armed){if(std::abs(x)<.001f)return;armed=true;}
  if(phase){--phase;return;}
  phase=step-1;
  data[n++]={x,left,right};
  if(n==target)complete.store(current,std::memory_order_release);
 }
 void endBlock(){progress.store(100*n/std::max(1u,target),std::memory_order_relaxed);}
};

// Lock-free snapshot for the audio thread. If state is in transit it keeps
// the old curve until the next block. Readers never spin or take a lock.
struct Exchange {
 std::array<std::atomic<float>,bands> values{};
 std::atomic<float> drive{0},touch{0},sag{0},trim{0};
 std::atomic<int> model{0};
 std::atomic<uint64_t> seq{0};
 Exchange(){for(auto& x:values)x.store(0);}
 void publish(const Curve& eq,int family,Tuning t={}){
  ++seq;model.store(family);for(int i=0;i<bands;i++)values[i].store(eq[i]);
  drive.store(t.drive);touch.store(t.touch);sag.store(t.sag);trim.store(t.trim);++seq;
 }
 bool read(Curve& eq,int& family,Tuning& tuning,uint64_t& last)const{
  auto start=seq.load();
  if(start==last||(start&1))return false;
  Curve candidate{};int choice=model.load();
  for(int i=0;i<bands;i++)candidate[i]=values[i].load();
  const Tuning t{drive.load(),touch.load(),sag.load(),trim.load()};
  if(seq.load()!=start)return false;
  eq=candidate;family=choice;tuning=t;last=start;return true;
 }
};
}
