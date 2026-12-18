#pragma once
#include "Params.h"

namespace feel {
constexpr double tau=6.283185307179586;
inline double pole(double hz,double sr) {return -std::expm1(-tau*hz/sr);}
inline double relax(double seconds,double sr){return -std::expm1(-1/(seconds*sr));}
inline double follow(double& state,double input,double k){
 state+=k*(input-state);
 if(std::abs(state)<1e-25)state=0;
 return state;
}

// Unity-peak, narrow resonant contribution, in parallel with the 2.1 cabinet.
struct Resonance {
 double k=0,u=0,v=0,z1=0,z2=0;
 void tune(double rate,double hz,double q){
  double w=tau*hz/rate,a=sin(w)/(2*q);
  k=a/(1+a);u=2*cos(w)/(1+a);v=(a-1)/(a+1);
 }
 double run(double x){
  double y=k*x+z1;
  z1=u*y+z2;z2=v*y-k*x;
  if(std::abs(z1)+std::abs(z2)<1e-30)z1=z2=0;
  return y;
 }
};

struct Response {
 Resonance cabinet;
 double rise=0,fall=0,slow=0,charge=0,discharge=0,voice=0,cleanup=0;
 double env=0,mean=0,grid=0,hit=0,amount=0,boost=1,bias=.16,offset=.1586485042974989;
 void setup(double rate,const Patch& p){
  rise=relax(.00032,rate);fall=relax(.012,rate);slow=relax(.034,rate);
  charge=relax(.003,rate);discharge=relax(.052,rate);
  voice=p[Touch]*.01;
  // Keep the picked note responsive even when the preamp is heavily driven.
  cleanup=.13+.87*std::clamp((p[Drive]-5.)/28.,0.,1.);
  cabinet.tune(rate,91+std::clamp((p[Tight]-60.)*.27,0.,25.),2.8);
 }
 void sense(double input,double drive,double live){
  double a=std::abs(input);
  follow(env,a,a>env?rise:fall);
  follow(mean,env,slow);
  hit=std::clamp((env-mean)/(.036+env),0.,1.);
  // Smooth approximation of the shift in operating point after a strong note.
  double conduction=std::max(0.,a*drive-.87);
  double q=conduction/(1+conduction);
  follow(grid,q,q>grid?charge:discharge);
  amount=voice*live;
  if(amount==0){boost=1;bias=.16;offset=.1586485042974989;return;}
  double quiet=.001089/(.001089+env*env);
  boost=(1+.12*hit*amount)/(1+2.55*amount*cleanup*quiet*quiet);
  bias=.16+amount*(.07-.41*grid);
  offset=tanh(bias);
 }
 double speaker(double x,double load,double sag){
  double body=cabinet.run(x);
  if(amount==0)return x;
  // The cone rings briefly on a low attack, then tightens under sustained load.
  double damping=1/(1+.35*body*body);
  double punch=.30*hit-.12*sag*load;
  return x*(1+amount*punch)+amount*(.16+.22*hit)*body*damping;
 }
};

// Short, band-limited room. All taps are delayed. There is no delay on the dry path.
// Four different wall distances and an orthogonal feedback matrix prevent periodic flutter.
struct RoomMic {
 static constexpr unsigned M=8191;
 std::array<float,M+1> early{};
 std::array<std::array<float,M+1>,4> line{};
 unsigned write=0,taps[4]{},delays[4]{};
 double gains[4]{},damped[4]{},lp=0,high=0,lower=0,upper=0,wall=0;
 void reset(double sr){
  write=0;lp=high=0;early.fill(0);
  double tapMs[]={1.91,3.73,5.63,7.87};
  double pathMs[]={9.11,11.63,15.43,19.73};
  for(int j=0;j<4;j++){
   line[j].fill(0);damped[j]=0;
   taps[j]=unsigned(std::clamp(std::round(sr*.001*tapMs[j]),1.,double(M)));
   delays[j]=unsigned(std::clamp(std::round(sr*.001*pathMs[j]),1.,double(M)));
   gains[j]=exp(-6.90775527898*delays[j]/(.112*sr));
  }
  lower=pole(150,sr);upper=pole(4550,sr);wall=pole(3180,sr);
 }
 void process(double x,double& mid,double& side){
  double s=follow(lp,x-follow(high,x,lower),upper);
  early[write]=float(s);
  double e[4],d[4];
  for(int i=0;i<4;i++){
   e[i]=early[(write-taps[i])&M];
   d[i]=follow(damped[i],line[i][(write-delays[i])&M],wall);
  }
  double a=d[0]+d[1],b=d[0]-d[1],c=d[2]+d[3],f=d[2]-d[3];
  double bounce[]={a+c,b+f,a-c,b-f};
  double inject[]={.54*s,-.48*s,.45*s,.51*s};
  for(int i=0;i<4;i++)line[i][write]=float(inject[i]+.5*gains[i]*bounce[i]);
  mid=.34*e[0]-.23*e[1]+.19*e[2]+.12*e[3]+.24*(a-c);
  side=.13*e[0]+.29*e[1]-.16*e[2]+.22*e[3]+.34*(b+f);
  write=(write+1)&M;
 }
};
}
