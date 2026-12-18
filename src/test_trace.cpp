#include "MatchCore.h"
#include "Matching.h"
#include "Engine.h"
#include "Voice.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <random>
using namespace tt;
static Fingerprint measure(const std::vector<float>& in,double sr,int channels){
 Analyzer a(sr);Fingerprint f;
 a.push(in.data(),in.size()/channels,channels);assert(a.finish(f)==Error::Ok);
 return f;
}
static double diff(const Curve& a,const Curve& b){
 double d=0;for(int i=0;i<bands;i++)d+=std::pow(a[i]-b[i],2);return std::sqrt(d/bands);
}
void checkProfile(){
 for(int i=0;i<NP;i++){
  Profile p;p.loaded=true;p.name="ギターの音色.flac";p.tenths=122;
  p.estimate={i,143,58,56,34,584};p.preset=i;
  p.target=baseline(p);switchModel(p,i);
  assert(settings(p)[Sparkle]==34&&std::abs(settings(p)[Drive]-14.3f)<.001);
  for(float x:p.eq)assert(std::abs(x)<.01);
  std::string encoded=encode(p);Profile clone;
  assert(decode(encoded,clone)&&clone.name==p.name&&encode(clone)==encoded);
  auto v=voiceText(p,patches[i].values);Voice decoded;
  assert(parseVoice(v,decoded));assert(encode(decoded.profile)==encoded);
  for(int j=0;j<N;j++)assert(std::abs(decoded.patch[j]-patches[i].values[j])<.005);
  for(size_t j=0;j<v.size();j++)assert(!parseVoice(v.substr(0,j),decoded));
  assert(!parseVoice(v+"x",decoded));
  selectModel(clone,(i+1)%NP);assert(encode(clone)!=encoded);
  assert(clone.loaded&&clone.preset!=i&&!clone.personal);
  assert(settings(clone)[Drive]==patches[clone.preset].values[Drive]);
  selectModel(clone,i);assert(settings(clone)==settings(p));
  p.name=std::string(108,'a');assert(decode(encode(p),clone));
  p.name+="a";assert(!decode(encode(p),clone));
  p.name="abc";p.estimate.drive10=481;assert(!decode(encode(p),clone));
  p.estimate.drive10=80;p.estimate.family=NP;assert(!decode(encode(p),clone));
 }
 Profile p;
 for(int id=0;id<NP;id++){
  p.preset=id;
  const char expected[]="0123456789A";
  assert(encode(p).substr(3,2)==std::string("0")+expected[id]);
 }
 assert(decode("TA10700",p)&&p.preset==tt::EndTone&&!decode("TA10B00",p));
 assert(!decode("TA1Z021",p)&&!decode("TA1FF00",p)&&!decode("TA10002",p));
 assert(!validName("path/file.wav")&&!validName("\xc0\x80")&&!validName("\xed\xa0\x80")&&validName("ソロ.mp3"));
 std::mt19937 random(1467);
 for(int n=0;n<5000;n++){
  std::string data(random()%380,'A');for(char& c:data)c=char(random()&255);
  if(n%2==0&&data.size()>3)data.replace(0,3,"TA1");
  Voice voice;parseVoice(data,voice);decode(data,p);
 }
 puts("model selection, profile and voice validation OK");
}
void checkTake(double sr){
 auto take=std::make_unique<Take>();std::vector<Sample> result;
 double rate;auto old=take->begin();assert(take->block(sr));take->push(.2f,.1f,.1f);
 take->cancel();assert(!take->block(sr));assert(!take->read(old,result,rate));
 auto id=take->begin();assert(take->block(sr));
 for(int i=0;i<2000;i++)take->push(0,0,0);
 for(int i=0;i<5*sr;i+=97){
  if(take->block(sr))for(int j=0;j<97;j++)take->push(.25f,.12f,-.3f);
  take->endBlock();
 }
 assert(take->read(id,result,rate)&&take->percent()==100);
 assert(rate<=48000&&std::abs(result.size()/rate-5)<.001);
 for(auto x:result)assert(x.wet==.25f&&x.l==.12f&&x.r==-.3f);
 assert(!take->block(sr)&&!take->read(old,result,rate));take->cancel();
}
void checkAnalysis(int sr){
 std::vector<float> mono(sr,0),stereo(2*sr,0);
 Fingerprint silent;
 Analyzer blank(sr);blank.push(mono.data(),sr/10,1);assert(blank.finish(silent)==Error::Short);
 blank.push(mono.data(),sr/2,1);assert(blank.finish(silent)==Error::Silent);
 // Different energy tilt with identical guitar-like partials, including
 // an exact polarity inversion that must not cancel the analysis.
 for(int i=0;i<sr;i++){
  for(int j=0;j<bands;j++){
   double w=tau*center(j)*i/sr;
   mono[i]+=float(.022*std::sin(w+.13*j));
   stereo[2*i]+=float(.022*std::sin(w+.13*j)*std::exp(.11*(j-6)));
  }
  stereo[2*i+1]=-stereo[2*i];
 }
 auto original=measure(mono,sr,1),wanted=measure(stereo,sr,2);
 assert(wanted.decorrelation<.0001);
 auto gains=fit(wanted.db,original.db);
 for(float x:gains)assert(std::isfinite(x)&&std::abs(x)<=6);
 TraceEQ filter;filter.reset(sr,gains,85);
 for(auto& s:mono){double l=s,r=s;filter.run(l,r);assert(l==r);s=float(l);}
 auto matched=measure(mono,sr,1);
 double d=diff(original.db,wanted.db),after=diff(matched.db,wanted.db);
 printf("sample rate %d, RMS spectral error %.3f -> %.3f dB\n",sr,d,after);
 assert(d>2&&after<.48*d);
 // Removing the reference, automated sweeps and bypass must stay finite.
 Amp dsp;auto patch=defaults;dsp.reset(sr,patch,gains);
 for(int j=0;j<sr;j++){
  if(j%43==0){
   patch[Match]=(j%3)?100:0;
   if(j>sr/2)dsp.trace.change({});
   dsp.prepare(patch,43);
  }
  float a,b;dsp.tick(mono[j],mono[j],a,b);
  assert(std::isfinite(a)&&std::isfinite(b)&&std::abs(a)<1&&std::abs(b)<1);
 }
 assert(!dsp.trace.active);
}
void blindAnalysis(){
 // Analysis cannot use a title, absolute gain, or a path to choose a voice.
 constexpr double sr=48000;
 std::vector<float> x(int(4*sr)),y(x.size());
 for(size_t j=0;j<x.size();j++){
  double t=j/sr,z=std::fmod(t,.25);
  x[j]=.15f*std::exp(-4*z)*(std::sin(tau*220*t)+.3*std::sin(tau*139*t));
  y[j]=x[j]*.25f;
 }
 auto a=measure(x,sr,1),b=measure(y,sr,1);assert(a.segments.size()>1);
 for(size_t j=0;j<a.x.size();j++)assert(std::abs(a.x[j]-b.x[j])<1.e-4);
 auto left=referenceProfile(a,"crunch.wav"),right=referenceProfile(b,"clean.wav");
 left=analyzeProfile(a,"crunch.wav");right=analyzeProfile(b,"clean.wav");
 switchModel(left,left.preset);
 assert(settings(left)==settings(right)&&left.eq==right.eq);
 assert(encode(left)!=encode(right));
 // An exchange publishes the choice and all bands together.
 Exchange e;uint64_t rev=0;int m=-1;Curve c{};
 Tuning t{};
 e.publish(left.eq,7);assert(e.read(c,m,t,rev)&&c==left.eq&&m==7);
 assert(!e.read(c,m,t,rev));
}
// Highest steady-state gain of the matching EQ with every band at +6 dB.
double eqPeak(double sr){
 TraceEQ q;Curve c;c.fill(6);q.reset(sr,c,100);double top=0;
 for(double f=40;f<sr*.49;f*=1.04){
  for(auto& p:q.filters)for(auto& m:p.mem)m[0]=m[1]=0;
  const int n=int(sr*.25);
  for(int i=0;i<n;i++){
   double a=std::sin(tau*f*i/sr),b=a;q.run(a,b);
   if(i>n/2)top=std::max(top,std::abs(a));
  }
 }
 return 20*std::log10(top);
}
void lowRateEQ(){
 // Bands above the clamp frequency must not stack at very low rates.
 const double reference=eqPeak(48000);
 for(double sr:{8000.,11025.,16000.})assert(eqPeak(sr)<reference+.5);
}
int main(){
 lowRateEQ();
 blindAnalysis();
 checkProfile();
 for(int sr:{32000,44100,48000,88200,96000,192000}){checkTake(sr);checkAnalysis(sr);}
 puts("AmpScribe profile, calibration and DSP checks OK");
}
