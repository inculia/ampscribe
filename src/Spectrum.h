#pragma once
#include "Trace.h"
#include <complex>
#include <numeric>
#include <vector>

namespace tt {
enum class Error { Ok, Cancelled, File, Format, Short, Silent, Invalid, Memory };
// 14 half-octave levels, crest, inter-bin roughness and 12 time / harmonic
// statistics. Every descriptor is level-invariant. No filename metadata.
constexpr int features=bands+14;
using Features=std::array<double,features>;
struct Fingerprint {
 Curve db{};
 Features x{};
 std::vector<Features> segments;
 double rate=0,seconds=0,crest=0,decorrelation=0,flatness=0;
};
// Windowed stereo FFT. The two channels are packed as the real and imaginary
// components. Adding the power of +k and -k prevents stereo phase cancellation.
class Analyzer {
 using Complex=std::complex<double>;
 using Power=std::array<double,bands>;
 struct Frame { Power power{}; double energy=0,peak=0,texture=0,ll=0,rr=0,lr=0,m4=0,m3=0,treble=0,entropy=0; };
 struct Windows {
  const Frame* data;
  size_t size;
  const Frame* begin()const{return data;}
  const Frame* end()const{return data+size;}
 };
 std::vector<Frame> frames;
 std::vector<Frame> sides[2];
 std::vector<Complex> chunk,z,roots;
 std::vector<int> reverse;
 std::vector<double> win;
 struct Bin {int k,b;double f;};
 std::vector<Bin> bins;
 int n=0,pos=0;
 size_t total=0;
 double sr;
 struct Bins {
  double sum=0,rough=0,prev=0,hi=0,hi2=0,tail=0,priorHigh=0;
  void add(Frame& t,const Bin& x,double p){
   if(x.b>=0)t.power[x.b]+=p*(1-x.f);
   if(x.b+1<bands)t.power[x.b+1]+=p*x.f;
   if(x.b>=9&&x.b<=12){
    hi+=p;hi2+=p*p;tail+=std::abs(p-priorHigh);priorHigh=p;
   }
   if(x.b>=4&&x.b<=12){
    rough+=std::abs(p-prev);sum+=p;prev=p;
   }
  }
  void finish(Frame& t)const{
   t.treble=hi>0?1-std::clamp((tail+priorHigh)/(2*hi),0.,1.):0;
   t.entropy=std::log1p(hi2>0?hi*hi/hi2:0.);
   t.energy=std::accumulate(t.power.begin(),t.power.end(),0.);
   t.texture=1-std::clamp((rough+prev)/(2*sum+1e-35),0.,1.);
  }
 };
 void frame(bool stereo){
  Frame t,side[2];
  for(int i=0;i<n;i++){
   double l=chunk[i].real(),r=chunk[i].imag();
   t.ll+=l*l;t.rr+=r*r;t.lr+=l*r;
   t.peak=std::max(t.peak,l*l+r*r);
   t.m4+=l*l*l*l+r*r*r*r;t.m3+=l*l*l+r*r*r;
   if(stereo){
    side[0].peak=std::max(side[0].peak,2*l*l);
    side[1].peak=std::max(side[1].peak,2*r*r);
    side[0].m4+=2*l*l*l*l;side[0].m3+=2*l*l*l;
    side[1].m4+=2*r*r*r*r;side[1].m3+=2*r*r*r;
   }
   z[reverse[i]]=chunk[i]*win[i];
  }
  if(t.peak<1e-11)return;
  for(int len=2;len<=n;len*=2){
   int half=len/2;
   for(int i=0;i<n;i+=len)for(int j=0;j<half;j++){
    auto w=z[i+j+half]*roots[j*(n/len)],v=z[i+j];
    z[i+j]=v+w;z[i+j+half]=v-w;
   }
  }
  Bins total,individual[2];
  for(const auto& x:bins){
   double p=(std::norm(z[x.k])+std::norm(z[n-x.k]))/(n*double(n));
   total.add(t,x,p);
   if(stereo){
    // Recover both real spectra from the packed FFT. A double track can
    // look like a hard limiter if its combined peak and entropy are used.
    const auto a=z[x.k],b=std::conj(z[n-x.k]);
    individual[0].add(side[0],x,std::norm(a+b)/(n*double(n)));
    individual[1].add(side[1],x,std::norm(a-b)/(n*double(n)));
   }
  }
  total.finish(t);
  if(t.energy<=1e-11)return;
  frames.push_back(t);
  if(stereo)for(int i=0;i<2;i++){
   auto& s=side[i];s.ll=s.rr=s.lr=i?t.rr:t.ll;
   individual[i].finish(s);sides[i].push_back(s);
  }
 }
public:
 explicit Analyzer(double sampleRate):sr(sampleRate){
  n=1024;while(n<sr*.064&&n<16384)n*=2;
  chunk.resize(n);z.resize(n);roots.resize(n/2);win.resize(n);reverse.resize(n);
  for(int i=0;i<n;i++){
   win[i]=.5-.5*std::cos(tau*i/n);
   reverse[i]=(reverse[i>>1]>>1)|((i&1)*(n>>1));
   if(i<n/2)roots[i]=std::polar(1.,-tau*i/n);
   if(i>0&&i<n/2){
    double c=2*std::log2(i*sr/n/80.0);
    if(c> -1&&c<bands){
     int b=int(std::floor(c));bins.push_back({i,b,c-b});
    }
   }
  }
 }
 void push(const float* in,size_t count,int channels){
  auto clean=[](float f){return std::isfinite(f)?std::clamp(double(f),-8.,8.):0.;};
  for(size_t j=0;j<count;j++,in+=channels){
   double a=clean(in[0]),b=channels==2?clean(in[1]):a;
   chunk[pos++]={a,b};
   if(pos==n){
    frame(channels==2);pos=n/2;
    std::copy(chunk.begin()+pos,chunk.end(),chunk.begin());
   }
  }
  total+=count;
 }
 Error finish(Fingerprint& result){
  if(total<.35*sr)return Error::Short;
  if(frames.empty())return Error::Silent;
  Error e=describeStereo(0,frames.size(),result);
  if(e!=Error::Ok)return e;
  // Short feature windows match the model training distribution. A robust
  // vote over the different notes helps on long and highly dynamic stems.
  size_t stride=std::max<size_t>(1,size_t(3*sr/n)-1);
  if(frames.size()>stride*3/2){
   for(size_t i=0;i+stride/2<frames.size();i+=stride){
    Fingerprint local;
    if(describeStereo(i,std::min(stride,frames.size()-i),local)==Error::Ok)
     result.segments.push_back(local.x);
   }
  }
  return Error::Ok;
 }
private:
 Error describeStereo(size_t begin,size_t count,Fingerprint& result)const{
  Error e=describe({frames.data()+begin,count},result);
  if(e!=Error::Ok||result.decorrelation<=.15||sides[0].size()!=frames.size())return e;
  Fingerprint a,b;
  if(describe({sides[0].data()+begin,count},a)!=Error::Ok||
     describe({sides[1].data()+begin,count},b)!=Error::Ok)return e;
  // Keep reference energy, EQ and width stereo. Only shape and dynamics
  // should follow the constituent guitars. Fade in as channels diverge.
  double l=0,r=0;
  for(size_t i=begin;i<begin+count;i++){l+=frames[i].ll;r+=frames[i].rr;}
  double k=std::clamp((result.decorrelation-.15)/.55,0.,1.);
  for(int i=bands;i<features;i++)
   result.x[i]+=k*((a.x[i]*l+b.x[i]*r)/(l+r)-result.x[i]);
  result.crest=result.x[bands];result.flatness=result.x[bands+1];
  return e;
 }
 Error describe(Windows active,Fingerprint& result)const{
  std::vector<double> rank;
  for(auto& t:active)rank.push_back(t.energy);
  std::sort(rank.begin(),rank.end());
  // Ignore silence. Cap a single loud attack's influence on the whole match.
  double high=rank[std::min(rank.size()-1,rank.size()*95/100)];
  if(high<1e-10)return Error::Silent;
  double l=0,r=0,lr=0,weight=0,crest=0,texture=0;
  int valid=0;
  // Short windows let us compare distortion tails with pick transients.
  double loud=0,loud2=0,bright=0,bright2=0,lb=0,shape=0,skew=0,treble=0;
  double ent=0,attack=0,release=0,cr2=0,previous=-1,flux=0,prevBright=0;

  Power sum{};
  for(const auto& t:active){
   if(t.energy<high*.001)continue;
   ++valid;
   double w=std::pow(std::min(1.,t.energy/high),.76);
   for(int i=0;i<bands;i++)sum[i]+=w*t.power[i]/t.energy;
   l+=t.ll;r+=t.rr;lr+=t.lr;weight+=w;
   texture+=w*t.texture;
   double c=10*std::log10(std::max(1.,n*t.peak/(t.ll+t.rr+1e-32)));
   double db=10*std::log10(t.energy/high);
   double top=10*std::log10(1e-6+std::accumulate(t.power.begin()+9,t.power.end(),0.)/t.energy);
   crest+=w*c;cr2+=w*c*c;treble+=w*t.treble;ent+=w*t.entropy;
   shape+=w*std::log(std::max(1.,n*t.m4/(t.ll*t.ll+t.rr*t.rr+1e-32)));
   skew+=w*std::abs(std::sqrt(double(n))*t.m3)/(std::pow(t.ll,1.5)+std::pow(t.rr,1.5)+1e-32);
   loud+=w*db;loud2+=w*db*db;bright+=w*top;bright2+=w*top*top;lb+=w*db*top;
   if(valid>1){
    double change=db-previous;
    attack+=w*std::clamp(change,0.,12.);
    release+=w*std::clamp(-change,0.,12.);
    flux+=w*std::min(15.,std::abs(top-prevBright));
   }
   previous=db;prevBright=top;
  }
  if(valid*n<.38*sr||weight<=0)return Error::Silent;
  result={};result.rate=sr;result.seconds=total/sr;
  result.crest=crest/weight;result.flatness=texture/weight;
  result.decorrelation=std::min(l,r)<1e-5*std::max(l,r)?0:
      1-std::clamp(std::abs(lr)/std::sqrt(std::max(1e-30,l*r)),0.,1.);
  for(int i=0;i<bands;i++){
   double p=.84*sum[i]+.08*(sum[std::max(0,i-1)]+sum[std::min(bands-1,i+1)]);
   result.db[i]=float(10*std::log10(std::clamp(p/weight,1e-7,1.)));
  }
  auto& x=result.x;
  for(int i=0;i<bands;i++)x[i]=result.db[i];
  auto variance=[weight](double a,double b){return std::max(0.,(b-a*a/weight)/weight);};
  int i=bands;
  x[i++]=result.crest;x[i++]=result.flatness;
  x[i++]=std::sqrt(variance(crest,cr2));
  x[i++]=shape/weight;x[i++]=skew/weight;x[i++]=treble/weight;
  x[i++]=ent/weight;x[i++]=std::sqrt(variance(loud,loud2));
  x[i++]=bright/weight;x[i++]=std::sqrt(variance(bright,bright2));
  x[i++]=(lb-loud*bright/weight)/weight/(1+variance(loud,loud2));
  x[i++]=attack/weight;x[i++]=release/weight;x[i++]=flux/weight;
  return Error::Ok;
 }
};
}
