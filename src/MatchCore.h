#pragma once
#include "Spectrum.h"
#include "Params.h"

// Model-independent analysis, manual settings and calibration.
namespace tt {
inline Patch settings(const Profile& p){
 Patch v=patches[p.preset].values;
 if(!p.loaded)return v;
 v[Width]=float(p.width);
 if(p.preset!=p.estimate.family)return v;
 const auto& a=p.estimate;
 v[Drive]=a.drive10*.1f;v[Sag]=float(a.sag);v[Touch]=float(a.touch);
 v[Sparkle]=float(a.sparkle);v[Cab]=10.f*a.cutoff10;
 // Reduce level jumps with changes in inferred gain.
 float gain=v[Drive]-patches[p.preset].values[Drive];
 v[Output]=std::clamp(.1f*std::round(10*(v[Output]-gain*(v[Drive]<16?.78f:.27f))),lo[Output],hi[Output]);
 return v;
}
inline Curve fit(const Curve& target,const Curve& source){
 // Solve for overlapping broad parametric filters. Soft constraints on
 // gain and adjacent differences keep narrow note peaks and source holes
 // from being copied wholesale. No FFT runs in the plug-in process callback.
 double a[bands][bands]{},w[bands]{},d[bands]{},x[bands]{};
 for(int i=0;i<bands;i++){
  w[i]=std::clamp((45.+std::min(target[i],source[i]))/17.,.12,1.);
  if(i<2)w[i]*=i?.79:.51;
  if(i==bands-1)w[i]*=.7;
  d[i]=std::clamp(double(target[i]-source[i]),-10.,10.);
  for(int j=0;j<bands;j++){
   double r=std::tan(3.141592653589793*center(i)/48000.)/std::tan(3.141592653589793*center(j)/48000.);
   a[i][j]=1/(1+std::pow(1.82*(r-1/r),2));
  }
 }
 for(int pass=0;pass<44;pass++){
  double g[bands]{};
  for(int i=0;i<bands;i++){
   double predicted=0;
   for(int j=0;j<bands;j++)predicted+=a[i][j]*x[j];
   for(int j=0;j<bands;j++)g[j]+=w[i]*a[i][j]*(predicted-d[i]);
  }
  for(int j=0;j<bands;j++){
   g[j]+=.11*x[j];
   if(j>0)g[j]+=.42*(x[j]-x[j-1]);
   if(j<bands-1)g[j]+=.42*(x[j]-x[j+1]);
  }
  for(int j=0;j<bands;j++)x[j]=std::clamp(x[j]-.15*g[j],-6.,6.);
 }
 // Minimize loudness jumps by retaining the source's integrated band energy.
 double before=0,after=0;
 for(int i=0;i<bands;i++){
  double y=0;
  for(int j=0;j<bands;j++)y+=a[i][j]*x[j];
  before+=std::pow(10.,.1*source[i]);after+=std::pow(10.,.1*(source[i]+y));
 }
 double trim=std::clamp(10*std::log10(before/after),-4.,4.);
 Curve result{};
 for(int j=0;j<bands;j++){
  double sum=std::accumulate(a[j],a[j]+bands,0.);
  result[j]=float(.01*std::round(100*std::clamp(x[j]+trim/sum,-6.,6.)));
 }
 return result;
}
inline Dynamics dynamicsOf(const Fingerprint& fp){
 // Crest factor, log kurtosis, high-band spread, level variation, attack
 // and release. All are relative measures, independent of recording gain.
 Dynamics d{};
 int i=0;
 for(auto k:{14,17,20,21,25,26})d[i++]=.01f*float(std::round(100*fp.x[k]));
 return d;
}
inline Profile referenceProfile(const Fingerprint& result,const std::string& name){
 Profile p;
 p.loaded=true;p.name=name;p.tenths=int(std::lround(10*result.seconds));
 p.target=result.db;
 p.dynamics=dynamicsOf(result);p.hasDynamics=true;
 for(auto& db:p.target)db=.01f*std::round(100*db);
 p.width=int(std::lround(86*std::sqrt(result.decorrelation/(2-result.decorrelation))));
 return p;
}
inline void selectModel(Profile& p,int preset){
 p.preset=preset;p.personal=false;
 p.edited=0;p.bypassEQ=false;p.tuning={};p.ampEQ={};p.eq={};
}
}
