#pragma once
#include "Engine.h"
#include "MatchCore.h"

// Worker only. No inference, probe passes or allocation in the audio callback.
namespace tt { namespace learn {
struct Measurement {
 Fingerprint fp;
 double power=0;
};
inline Error measure(const std::vector<Sample>& take,double rate,const Patch& p,int family,
                     const std::atomic<bool>& stop,Measurement& m,bool recorded=false){
 Analyzer analyzer(rate);
 Channel a,b;
 if(!recorded){
  a.setup(rate,p,circuits[family]);b.setup(rate,p,circuits[family]);
 }
 bool mono=true;
 if(!recorded)for(const auto& v:take)if(v.l!=v.r){mono=false;break;}
 float block[1024];
 auto clean=[](float x){return std::isfinite(x)?x:0.f;};
 for(size_t start=0;start<take.size();start+=1024){
  if(stop.load(std::memory_order_relaxed))return Error::Cancelled;
  auto n=std::min<size_t>(1024,take.size()-start);
  for(size_t i=0;i<n;i++){
   const auto& x=take[start+i];
   double y=x.wet;
   if(!recorded){
    y=a.tick(clean(x.l),p[LiveMode]);
    if(!mono)y=.5*(y+b.tick(clean(x.r),p[LiveMode]));
   }
   if(!std::isfinite(y))return Error::Invalid;
   m.power+=y*y;
   block[i]=float(y);
  }
  analyzer.push(block,n,1);
 }
 return analyzer.finish(m.fp);
}

// Differences between reference and playing can be caused by the notes,
// pickup and recording chain too. Limit each residual before fitting and
// regularize all three controls, especially ones with very little influence.
using Vector=std::array<double,bands+6>;
inline Vector distance(const Profile& ref,const Fingerprint& a,const Fingerprint& b,bool target){
 Vector v{};
 if(ref.hasDynamics){
  constexpr double units[]={1.25,.22,.55,1.25,.72,.50};
  constexpr int features[]={14,17,20,21,25,26};
  for(int i=0;i<6;i++){
   double value=target?ref.dynamics[i]:b.x[features[i]];
   v[i]=(value-a.x[features[i]])/units[i];
   if(target)v[i]=std::clamp(v[i],-1.6,1.6);
  }
 }
 // A small spectral term also supplies a conservative fallback for 1.0
 // references which have no time-domain descriptors in their saved state.
 for(int i=0;i<bands;i++){
  double gain=(ref.hasDynamics?.054:.13)*std::clamp((43.+std::min(ref.target[i],a.db[i]))/18.,0.,1.);
  double diff=(target?ref.target[i]:b.db[i])-a.db[i];
  v[6+i]=gain*(target?std::clamp(diff,-5.,5.):diff);
 }
 return v;
}
inline double norm2(const Vector& v){return std::inner_product(v.begin(),v.end(),v.begin(),0.);}

inline Error calibrate(const std::vector<Sample>& take,double rate,const Patch& patch,
                       const Profile& ref,const std::atomic<bool>& stop,Profile& result){
 if(stop.load())return Error::Cancelled;
 Measurement recorded;
 auto status=measure(take,rate,patch,ref.preset,stop,recorded,true);
 if(status!=Error::Ok)return status;
 // Always probe relative to the actual knob settings. Repeating a take
 // cannot stack hidden boosts, even with a previous calibration engaged.
 Measurement base;
 status=measure(take,rate,patch,ref.preset,stop,base);
 if(status==Error::Cancelled)return status;
 Profile out=ref;
 out.personal=true;out.tuning={};out.ampEQ={};
 const auto& source=ref.tuned()&&status==Error::Ok?base.fp.db:recorded.fp.db;
 out.eq=fit(ref.target,source);
 result=out;
 // A very short sound, sustained tone or nearly silent pickup contains
 // too little evidence to distinguish compression from playing dynamics.
 if(status!=Error::Ok||base.fp.segments.size()<2||base.fp.x[21]<.6||
    base.fp.x[25]<.08||base.power<1e-8)return Error::Ok;
 Vector goal=distance(ref,base.fp,base.fp,true);
 const double before=norm2(goal);
 if(before<.004)return Error::Ok;
 constexpr int ids[]={Drive,Touch,Sag};
 constexpr double limit[]={3,16,12};
 constexpr double penalty[]={.45,.40,.22};
 const double bound=ref.hasDynamics?1.:.5;
 Vector delta[3]{};
 for(int i=0;i<3;i++){
  int id=ids[i];
  if(id==Touch&&patch[LiveMode]<.5f)continue;
  double direction=patch[id]+limit[i]<=hi[id]?1.:-1.;
  auto probe=patch;probe[id]+=float(direction*limit[i]);
  Measurement changed;
  auto error=measure(take,rate,probe,ref.preset,stop,changed);
  if(error==Error::Cancelled)return error;
  if(error!=Error::Ok)continue;
  delta[i]=distance(ref,base.fp,changed.fp,false);
  for(auto& v:delta[i])v*=direction;
 }
 // Bounded least squares in fractions of the maximum knob travel.
 Vector residual=goal;
 double amount[3]{};
 for(int pass=0;pass<12;pass++)for(int i=0;i<3;i++){
  double influence=norm2(delta[i]);
  double dot=std::inner_product(residual.begin(),residual.end(),delta[i].begin(),0.);
  int id=ids[i];
  double next=std::clamp((dot+amount[i]*influence)/(influence+penalty[i]),
                         std::max(-bound,(lo[id]-patch[id])/limit[i]),
                         std::min(bound,(hi[id]-patch[id])/limit[i]));
  for(size_t j=0;j<residual.size();j++)residual[j]-=delta[i][j]*(next-amount[i]);
  amount[i]=next;
 }
 // A first-order estimate need not be accurate at the edge of breakup.
 // Re-render and accept only a measured improvement. Refit the EQ for
 // that sound and match the wet level without touching INPUT or OUTPUT.
 for(double fraction:{1.,.5}){
  Tuning t;
  t.drive=.1f*float(std::round(10*fraction*limit[0]*amount[0]));
  t.touch=float(std::round(fraction*limit[1]*amount[1]));
  t.sag=float(std::round(fraction*limit[2]*amount[2]));
  if(!t.active())break;
  Measurement check;
  auto error=measure(take,rate,calibrated(patch,t),ref.preset,stop,check);
  if(error==Error::Cancelled)return error;
  if(error!=Error::Ok||check.power<1e-8)continue;
  auto diff=distance(ref,base.fp,check.fp,false);
  for(size_t j=0;j<diff.size();j++)diff[j]-=goal[j];
  if(norm2(diff)>=before-.0001)continue;
  t.trim=.01f*float(std::round(100*std::clamp(10*std::log10(base.power/check.power),-4.,4.)));
  out.tuning=t;
  Curve adjusted=source;
  for(int i=0;i<bands;i++)adjusted[i]+=check.fp.db[i]-base.fp.db[i];
  out.ampEQ=fit(ref.target,adjusted);
  result=out;
  break;
 }
 return Error::Ok;
}
}}
