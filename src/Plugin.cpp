#include "DistrhoPlugin.hpp"
#include "Engine.h"
#include <mutex>
#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#endif
// Flush denormals to zero in the audio callback and restore the host's mode.
struct NoDenormals {
#if defined(__SSE__) || defined(_M_X64)
 unsigned saved=_mm_getcsr();
 NoDenormals(){_mm_setcsr(saved|0x8040);} // FTZ | DAZ
 ~NoDenormals(){_mm_setcsr(saved);}
#endif
};
START_NAMESPACE_DISTRHO
class AmpScribe final: public Plugin {
 std::array<std::atomic<float>,N> params{};
 Patch readParams()const {
  Patch out{};
  for(unsigned i=0;i<N;i++)out[i]=params[i].load(std::memory_order_relaxed);
  return out;
 }
 Amp dsp;
 mutable std::mutex stateMutex;
 std::string serialized="TA10000";
 tt::Curve curve{};
 tt::Tuning tuning{};
 uint64_t revision=0;
 int family=0;
public:
 UiMemory memory;
 AmpScribe():Plugin(N,0,1){for(int i=0;i<N;i++)params[i].store(defaults[i]);activate();}
 const char* getLabel()const override{return "AmpScribe";}
 const char* getMaker()const override{return "inculia";}
 const char* getLicense()const override{return "ISC";}
 uint32_t getVersion()const override{return d_version(1,0,0);}
 void initState(uint32_t,State& state)override{
  state.key="trace";state.defaultValue="TA10000";
 }
 String getState(const char*)const override{
  std::lock_guard<std::mutex> l(stateMutex);return String(serialized.c_str());
 }
 void setState(const char*,const char* value)override{
  tt::Profile profile;
  if(!value||!tt::decode(value,profile))return;
  std::lock_guard<std::mutex> l(stateMutex);
  serialized=value;memory.selected.store(profile.preset);
  memory.exchange.publish(profile.audible(),profile.preset,profile.applied());
 }
 void initParameter(uint32_t i,Parameter& v)override{
  if(i==Bypass){v.initDesignation(kParameterDesignationBypass);return;}
  v.name=i==InputLock?"Input Lock":names[i];v.symbol=names[i];v.unit=units[i];
  v.hints=kParameterIsAutomatable;
  if(i==LiveMode||i==InputLock)v.hints|=kParameterIsBoolean|kParameterIsInteger;
  v.ranges.min=lo[i];v.ranges.max=hi[i];v.ranges.def=defaults[i];
 }
 float getParameterValue(uint32_t i)const override{return i<N?params[i].load(std::memory_order_relaxed):0;}
 void setParameterValue(uint32_t i,float v)override{
  if(i<N&&std::isfinite(v))params[i].store(std::clamp(v,lo[i],hi[i]),std::memory_order_relaxed);
 }
 void activate()override{
  memory.exchange.read(curve,family,tuning,revision);
  dsp.reset(getSampleRate(),calibrated(readParams(),tuning),curve,family,tuning.trim);
 }
 void run(const float** in,float** out,uint32_t frames)override{
  const NoDenormals guard;
  if(dsp.sr!=getSampleRate())activate();
  if(memory.exchange.read(curve,family,tuning,revision)){
   dsp.trace.change(curve);dsp.model(family);dsp.wetTrim(tuning.trim);
  }
  auto p=calibrated(readParams(),tuning);
  const bool learning=memory.take.block(dsp.sr);
  const bool mono=out[0]==out[1];
  if(mono)p[Width]=0;
  dsp.inputPeak=dsp.outputPeak=0;
  for(uint32_t b=0;b<frames;b+=64){
   auto end=std::min(frames,b+64);
   dsp.prepare(p,int(end-b));
   if(mono){dsp.amount=0;dsp.normalize=1;}
   for(auto j=b;j<end;j++){
    float left,right;dsp.tick(in[0][j],in[1][j],left,right);
    if(learning)memory.take.push(dsp.unmatched,in[0][j],in[1][j]);
    out[0][j]=left;if(!mono)out[1][j]=right;
   }
  }
  if(learning)memory.take.endBlock();
  for(int i=0;i<2;i++){
   float a=i?dsp.outputPeak:dsp.inputPeak;
   auto& m=memory.peaks[i];
   if(m.load(std::memory_order_relaxed)<a)m.store(a,std::memory_order_relaxed);
  }
 }
};
Plugin* createPlugin(){return new AmpScribe;}
END_NAMESPACE_DISTRHO
UiMemory* getMemory(void* instance){
 return instance?&static_cast<DISTRHO::AmpScribe*>(static_cast<DISTRHO::Plugin*>(instance))->memory:nullptr;
}
