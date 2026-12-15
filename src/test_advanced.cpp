#include "MatchCore.h"
#ifdef TEST_WITH_NETWORK
#include "Matching.h"
#endif
#include "Calibration.h"
#include "Voice.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <random>
using namespace tt;

static void stateTests(){
 Profile p;
 assert(encode(p)=="TA10000");
 for(int i=0;i<bands;i++)p.adjust(i,i%2?-7:7);
 assert(!p.loaded&&p.hasEQ()&&p.edited==16383);
 auto raw=voiceText(p,defaults);
 Voice voice;
 assert(parseVoice(raw,voice)&&voice.profile.edited==16383);
 for(int i=0;i<bands;i++)assert(voice.profile.band(i)==(i%2?-6:6));
 p.loaded=p.personal=p.hasDynamics=true;
 p.tuning={-3,16,-12,4};p.ampEQ.fill(-2);p.eq.fill(1);
 p.name=std::string(108,'z');
 auto encoded=encode(p);
 Profile read;
 assert(encoded.size()==509&&decode(encoded,read)&&encode(read)==encoded);
 assert(read.tuned()&&read.automatic()==p.ampEQ&&read.applied().touch==16);
 assert(read.audible()[0]==6&&read.audible()[1]==-6);
 read.edited&=~1u;assert(read.band(0)==-2);
 read.withAmp=false;assert(!read.applied().active()&&read.band(0)==1&&read.band(1)==-6);
 read.bypassEQ=true;assert(read.audible()==Curve{});
 assert(decode(encode(read),p)&&p.bypassEQ&&!p.withAmp&&p.pinned(1));
 selectModel(p,2);assert(!p.personal&&!p.tuning.active()&&!p.edited&&!p.bypassEQ&&p.hasDynamics);
 p=read;p.name.clear();encoded=encode(p);
 for(size_t i=0;i<encoded.size();i++)assert(!decode(encoded.substr(0,i),read));
 p.tuning.drive=3.1f;assert(!decode(encode(p),read));p.tuning.drive=0;
 p.manual[1]=-6.1f;assert(!decode(encode(p),read));p.manual[1]=0;
 p.ampEQ[1]=6.1f;assert(!decode(encode(p),read));p.ampEQ[1]=0;
 p.tuning.touch=-17;assert(!decode(encode(p),read));p.tuning.touch=0;
 p.tuning.sag=13;assert(!decode(encode(p),read));p.tuning.sag=1;
 p.tuning.trim=-4.01f;assert(!decode(encode(p),read));p.tuning.trim=0;
 p.dynamics[0]=61;assert(!decode(encode(p),read));
 assert(!decode("TA2000002",read)&&!decode("TA20000104000",read));
 std::mt19937 rng(777);
 for(int i=0;i<20000;i++){
  auto s=encoded;
  for(int j=0;j<3;j++)s[rng()%s.size()]="0123456789ABCDEF"[rng()%16];
  s.resize(1+rng()%s.size());
  if(decode(s,read))assert(encode(read)==s);
 }
 puts("1.0 state compatibility, manual bands, per-mode restore, malformed TA2 states OK");
}

static std::vector<Sample> playing(double sr,int model,const Patch& patch,bool stereo=false){
 std::vector<Sample> out(size_t(5*sr));
 Channel a,b;
 for(Channel* amp:{&a,&b})amp->setup(sr,patch,circuits[model]);
 for(size_t i=0;i<out.size();i++){
  const int note=int(i*4/sr);
  double t=i/sr-note*.25,f=82.41*std::exp2((note%7)/12.);
  double env=.21*std::exp(-7*t)*(1-std::exp(-1800*t))*(note%2==0?1.:.22);
  float l=float(env*(std::sin(tau*f*t)+.45*std::sin(tau*f*3*t)+.13*std::sin(tau*f*17*t)));
  float r=stereo?.67f*l:l;
  out[i]={float(.5*(a.tick(l,patch[LiveMode])+b.tick(r,patch[LiveMode]))),l,r};
 }
 return out;
}
static void learnTests(int model,float db,bool stereo,bool live){
 constexpr double rate=48000;
 std::atomic<bool> stop{false};
 auto patch=patches[model].values;patch[LiveMode]=float(live);
 auto take=playing(rate,model,patch,stereo);
 auto desired=patch;desired[Drive]+=db;desired[Touch]+=10;desired[Sag]+=5;
 learn::Measurement wanted,base,final;
 assert(learn::measure(take,rate,desired,model,stop,wanted)==Error::Ok);
 assert(learn::measure(take,rate,patch,model,stop,base)==Error::Ok);
 auto ref=referenceProfile(wanted.fp,"reference.wav");selectModel(ref,model);
 ref.adjust(2,-1.25f);
 Profile result;
 assert(learn::calibrate(take,rate,patch,ref,stop,result)==Error::Ok);
 auto trim=result.tuning;
 printf("%s  target %+.1f dB  DRIVE %+.1f  TOUCH %+.0f  SAG %+.0f  trim %+.2f\n",
        patches[model].title,db,trim.drive,trim.touch,trim.sag,trim.trim);
 assert(result.personal&&result.tuned()&&result.band(2)==-1.25f&&result.target==ref.target);
 assert(trim.drive*db>0&&std::abs(trim.drive)<=3&&std::abs(trim.touch)<=16&&std::abs(trim.sag)<=12);
 if(!live)assert(trim.touch==0);
 const auto actual=calibrated(patch,trim);
 for(int i=0;i<N;i++)if(i!=Drive&&i!=Touch&&i!=Sag)assert(patch[i]==actual[i]);
 assert(learn::measure(take,rate,actual,model,stop,final)==Error::Ok);
 assert(std::abs(10*std::log10(final.power/base.power)+trim.trim)<.01);
 auto goal=learn::distance(ref,base.fp,base.fp,true),change=learn::distance(ref,base.fp,final.fp,false);
 for(size_t i=0;i<change.size();i++)change[i]-=goal[i];
 assert(learn::norm2(change)<learn::norm2(goal));
 Profile again;
 assert(learn::calibrate(take,rate,patch,result,stop,again)==Error::Ok);
 assert(encode(result)==encode(again));
 assert(decode(encode(result),again)&&encode(again)==encode(result));
 assert(result.eq==fit(ref.target,base.fp.db));
 stop.store(true);
 assert(learn::calibrate(take,rate,patch,ref,stop,again)==Error::Cancelled);
 stop.store(false);
 auto same=referenceProfile(base.fp,"identical.wav");selectModel(same,model);
 assert(learn::calibrate(take,rate,patch,same,stop,again)==Error::Ok&&!again.tuned());
}
static void validation(){
 std::atomic<bool> stop{false};
 std::vector<Sample> empty(240000);
 Profile p;p.loaded=true;
 Profile result;
 assert(learn::calibrate(empty,48000,defaults,p,stop,result)==Error::Silent);
 // A steady tone should never create an amp correction.
 for(size_t i=0;i<empty.size();i++){
  float x=.04f*std::sin(tau*220*i/48000.);
  empty[i]={x,x,x};
 }
 assert(learn::calibrate(empty,48000,defaults,p,stop,result)==Error::Ok&&!result.tuned());
 Exchange exchange;
 Tuning tuning;uint64_t revision=0;int model=-1;Curve curve;
 p.adjust(3,-4);p.personal=true;p.tuning={3,-16,9,-2.71f};
 exchange.publish(p.audible(),1,p.applied());
 assert(exchange.read(curve,model,tuning,revision)&&model==1&&curve[3]==-4&&tuning.trim==p.tuning.trim);
 p.withAmp=false;p.bypassEQ=true;
 exchange.publish(p.audible(),2,p.applied());
 assert(exchange.read(curve,model,tuning,revision)&&model==2&&curve==Curve{}&&!tuning.active());
}
static void filterTests(int sr){
 Profile p;
 p.adjust(6,4);TraceEQ eq;
 for(float match:{0.f,50.f,100.f}){
  eq.reset(sr,p.audible(),match);
  double input=0,output=0;
  for(int n=0;n<sr/4;n++){
   double x=.1*std::sin(tau*center(6)*n/sr),l=x,r=-x;
   eq.run(l,r);assert(l==-r);
   if(n>sr/10){input+=x*x;output+=l*l;}
  }
  assert(std::abs(10*std::log10(output/input)-match*.04)<.001);
 }
 auto patch=defaults;patch[Mix]=0;patch[Output]=0;
 p.tuning={3,-16,12,4};
 Amp dsp;dsp.reset(sr,calibrated(patch,p.tuning),p.audible(),0,p.tuning.trim);
 for(int i=0;i<sr/4;i++){
  float x=.2f*std::sin(tau*220*i/sr),l,r;
  if(i%32==0){
   bool even=i%64==0;
   p.adjust(i%bands,even?6:-6);
   dsp.trace.change(p.audible());dsp.wetTrim(even?-4:4);
   dsp.prepare(calibrated(patch,p.tuning),32);
  }
  dsp.tick(x,-x,l,r);
  assert(l==x&&r==-x);
 }
}
int main(){
 stateTests();validation();
 for(int rate:{32000,44100,48000,88200,96000,192000})filterTests(rate);
 puts("Manual EQ at MATCH 0/50/100 and unprocessed dry mix at six rates OK");
 learnTests(USEdge,3,false,true);learnTests(Stack,-3,true,true);learnTests(Modern,3,false,false);
 puts("5 s offline calibration, headroom, repeatability, no signal and no variation OK");
}
