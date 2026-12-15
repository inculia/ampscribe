// This code is never built into the plug-in. All renders use the product DSP.
#include "Calibration.h"
#include "Matching.h"
#include "Voice.h"
#include <chrono>
#include <cstring>
#include <memory>

namespace {
constexpr int rate=48000;
static_assert(N==20 && tt::bands==14);
using Clock=std::chrono::steady_clock;
double millis(Clock::time_point start){
 return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
}
void store(float* out,const tt::Profile& v,const Patch& p){
 auto knobs=calibrated(p,v.applied());auto eq=v.audible();
 std::copy(knobs.begin(),knobs.end(),out);
 std::copy(eq.begin(),eq.end(),out+N);
 out[34]=float(v.preset);out[35]=v.applied().trim;out[36]=v.applied().drive;
 out[37]=v.applied().touch;out[38]=v.applied().sag;
}
}
extern "C" {
int lab_count(){return NP;}
int lab_stereo(const float* x,int n,float* out){
 tt::Analyzer analyzer(rate);
 tt::Fingerprint f;
 analyzer.push(x,n,2);
 if(analyzer.finish(f)!=tt::Error::Ok)return 1;
 auto q=tt::analyzeProfile(f,"Reference");
 store(out,q,tt::settings(q));
 return 0;
}
// Factorial diagnostic only. Keep drive, supply and the dynamic speaker path
// with the amp. Swap the static cabinet and both post-power low-pass filters.
int lab_swap(int head,int cabinet,const float* x,int n,float* out,int eq,const float* gains){
 if(head<0||head>=NP||cabinet<0||cabinet>=NP||head==tt::EndTone||cabinet==tt::EndTone)return 1;
 Channel a,b;
 auto p=patches[head].values;
 a.setup(rate,p,circuits[head]);
 b.setup(rate,patches[cabinet].values,circuits[cabinet]);
 for(auto field:{&Channel::lp,&Channel::lp2,&Channel::dc,&Channel::res,&Channel::box,
                  &Channel::cone,&Channel::smooth,&Channel::low,&Channel::focus,
                  &Channel::edge,&Channel::cut,&Channel::extra,&Channel::notch,
                  &Channel::shelf,&Channel::lowmid,&Channel::thump,&Channel::air,
                  &Channel::clarity})a.*field=b.*field;
 tt::TraceEQ filter;
 tt::Curve curve{};
 if(eq)std::copy_n(gains,tt::bands,curve.begin());
 filter.reset(rate,curve,p[Match]);
 for(int i=0;i<n;i++){
  double v=a.tick(x[i],p[LiveMode]),r=v;
  if(eq)filter.run(v,r);
  out[i]=float(v);
 }
 return 0;
}
int lab_rank(const float* x,int n,double* out){
 tt::Analyzer analyzer(rate);
 tt::Fingerprint f;
 analyzer.push(x,n,1);
 if(analyzer.finish(f)!=tt::Error::Ok)return 1;
 tt::ai::Scores ranking{};
 tt::ai::estimate(f,&ranking);
 std::copy(ranking.begin(),ranking.end(),out);return 0;
}
int lab_eq(const float* target,const float* x,int n,float* out){
 tt::Analyzer analyzer(rate);
 tt::Fingerprint f;
 analyzer.push(x,n,1);
 if(analyzer.finish(f)!=tt::Error::Ok)return 1;
 tt::Curve curve{};
 std::copy_n(target,tt::bands,curve.begin());
 auto adjustment=tt::fit(curve,f.db);
 std::copy(adjustment.begin(),adjustment.end(),out);
 return 0;
}
int lab_features(const float* x,int n,double* out){
 tt::Analyzer analyzer(rate);
 tt::Fingerprint f;
 analyzer.push(x,n,1);
 if(analyzer.finish(f)!=tt::Error::Ok)return 1;
 std::copy(f.x.begin(),f.x.end(),out);
 return 0;
}
const char* lab_stock(int i,float* state){
 if(i<0||i>=NP)return nullptr;
 tt::Profile q;q.preset=i;store(state,q,patches[i].values);
 return patches[i].title;
}
int lab_size(int i){
 switch(i){
 case 0:return sizeof(Amp);
 case 1:return sizeof(UiMemory);
 case 2:return sizeof(tt::Take);
 default:return 0;
 }
}
// Pipeline state uses the same serialization as .ttai, including manual pins.
int lab_state(const char* text,float* state){
 tt::Voice q;
 if(!tt::parseVoice(text,q))return 1;
 store(state,q.profile,q.patch);
 return 0;
}
int lab_analyze(const float* x,int n,int forced,char* out,float* state,double* times){
 auto start=Clock::now();
 tt::Analyzer a(rate);tt::Fingerprint f;
 a.push(x,n,1);
 if(a.finish(f)!=tt::Error::Ok)return 1;
 auto q=tt::analyzeProfile(f,"Reference");
 if(forced>=0){
  if(forced>=NP)return 2;
  tt::switchModel(q,forced);
 }
 auto p=tt::settings(q);
 times[0]=millis(start);
 store(state,q,p);
 auto text=tt::voiceText(q,p);
 if(text.size()>1024)return 3;
 std::memcpy(out,text.c_str(),text.size()+1);
 return 0;
}
int lab_take(const char* text,const float* x,int n,char* result,float* state,double* times){
 tt::Voice voice;
 if(!tt::parseVoice(text,voice))return 1;
 auto take=std::make_unique<tt::Take>();
 auto id=take->begin();
 Amp dsp;
 auto& q=voice.profile;
 auto p=calibrated(voice.patch,q.applied());
 dsp.reset(rate,p,q.audible(),q.preset,q.applied().trim);
 for(int i=0;i<n && take->block(rate);i+=64){
  dsp.prepare(p,64);
  for(int j=i;j<std::min(i+64,n);j++){
   float l,r;dsp.tick(x[j],x[j],l,r);
   take->push(dsp.unmatched,x[j],x[j]);
  }
  take->endBlock();
 }
 auto start=Clock::now();
 std::vector<tt::Sample> data;double sr;
 if(!take->read(id,data,sr))return 2;
 std::atomic<bool> cancel{false};tt::Profile adjusted;
 if(tt::learn::calibrate(data,sr,voice.patch,q,cancel,adjusted)!=tt::Error::Ok)return 3;
 times[0]=millis(start);
 store(state,adjusted,voice.patch);
 auto s=tt::voiceText(adjusted,voice.patch);
 if(s.size()>1024)return 4;
 std::memcpy(result,s.c_str(),s.size()+1);
 return 0;
}
// mode 0 = real stereo output. mode 1 = isolated channel with no master controls.
// mode 2 = measured cab section from just past the power-stage lowpass.
int lab_render(const float* state,const float* x,int n,float* out,int mode,int sr){
 int m=int(state[34]);if(m<0||m>=NP)return 1;
 Patch p{};tt::Curve eq{};
 std::copy_n(state,N,p.begin());std::copy_n(state+N,tt::bands,eq.begin());
 if(mode){
  Channel ch;ch.setup(sr,p,circuits[m]);
  for(int j=0;j<n;j++){
   if(mode==1){out[j]=float(ch.tick(x[j],p[LiveMode])); continue;}
   out[j]=float(ch.cabinet(x[j]));
  }
  return 0;
 }
 Amp a;a.reset(sr,p,eq,m,state[35]);
 for(int i=0;i<n;i+=64){
  a.prepare(p,std::min(64,n-i));
  for(int j=i;j<std::min(i+64,n);j++)a.tick(x[j],x[j],out[2*j],out[2*j+1]);
 }
 return 0;
}
}
