#pragma once
#include "Trace.h"
namespace tt {
struct Pair {
 double c=0,k=0,b0=1,b2=0,a1=0,a2=0,mem[2][2]{};
 void init(double sr,double hz){
  double w=tau*std::min(.435,hz/sr);
  c=-2*std::cos(w);k=std::sin(w)/(2*1.82);
 }
 void gain(double db){
  double a=std::exp(db*.05756462732485114),r=1/(1+k/a);
  b0=(1+k*a)*r;b2=(1-k*a)*r;
  a1=c*r;a2=(1-k/a)*r;
 }
 double sample(double x,int channel){
  auto* m=mem[channel];
  double y=x*b0+m[0];
  m[0]=a1*(x-y)+m[1];m[1]=b2*x-a2*y;
  // Do not hold denormal states in the silent tail.
  if(std::abs(m[0])+std::abs(m[1])<1e-26)m[0]=m[1]=0;
  return y;
 }
};
struct TraceEQ {
 std::array<Pair,bands> filters{};
 // Bands whose centre is above the clamp would stack at one frequency.
 std::array<bool,bands> audible{};
 Curve current{},goal{};
 bool active=false;
 float amount=-1;
 double rate=48000;
 void reset(double sr,const Curve& target={},float mix=0){
  rate=sr;amount=-1;goal=target;
  for(int i=0;i<bands;i++){
   filters[i]=Pair{};filters[i].init(sr,center(i));audible[i]=center(i)<=.435*sr;
   current[i]=goal[i]*mix*.01f;
  }
  prepare(mix,1,true);
 }
 void prepare(float mix,int frames,bool force=false){
  if(!force&&amount==mix)return;
  double smoothing=-std::expm1(-frames/(.024*rate));
  bool moving=false;active=false;
  for(int i=0;i<bands;i++){
   float aim=goal[i]*mix*.01f,delta=aim-current[i];
   if(std::abs(delta)<.0001f)current[i]=aim;
   else {current[i]+=float(smoothing*delta);moving=true;}
   const float db=audible[i]?current[i]:0.f;
   active|=db!=0;
   filters[i].gain(db);
  }
  if(!active)for(auto& f:filters)for(auto& channel:f.mem)channel[0]=channel[1]=0;
  amount=moving?-1:mix;
 }
 void change(const Curve& curve){goal=curve;amount=-1;}
 void run(double& a,double& b){
  if(!active)return;
  for(auto& f:filters){a=f.sample(a,0);b=f.sample(b,1);}
 }
};
}
