#pragma once
#include "Live.h"
#include "Circuit.h"
#include "DriveStage.h"
#include "TraceEQ.h"
struct Filter {
 double b=1,c=0,d=0,a=0,h=0,x=0,y=0;
 void set(double sr,double f,double db,int type=0){
  double w=6.28318530718*std::min(.44,f/sr),u=cos(w),v=sin(w)/(type?1.414:2.8),g=pow(10.,db/40),r=1/(1+v/g);
  a=-2*u*r;h=(1-v/g)*r;
  b=(1+v*g)*r;c=a;d=(1-v*g)*r;
  if(type){b=d=(1-type*u)*r*.5;c=2*type*b;}
 }
 double tick(double z){
  double o=b*z+x;x=c*z-a*o+y;y=d*z-h*o;
  // Do not hold denormal states in the silent tail.
  if(std::abs(x)+std::abs(y)<1e-30)x=y=0;
  return o;
 }
};
struct Channel {
 feel::Response touch;
 DriveStage path;
 Filter clarity,thump,lowmid,air,shelf,notch,low,focus,edge,cut,extra,hp,bite,inter,bright,mid,body,pres,dc,lp,lp2,res,box,cone,smooth;
 double gain=1,drive=1,power=1,level=1,sag=0,mix=1,threshold=0;
 double last=0,load=0,peak=0,open=0,release=0,attack=0,decay=0,recover=0;
 double cap=0,capPole=0,shine=0,classic=0,skew=0,grid=0,knee=0,stages=0,supply=0;
 double offset=0,bias=0,pre=0;
 void setup(double sr,const Patch&p,const Circuit& c=circuits[0]){
  touch.setup(sr,p);
  gain=pow(10.,p[Input]/20.);drive=pow(10.,p[Drive]/20.)*c[PreGain];
  classic=c[EndTonePath];skew=c[Asymmetry];grid=c[BiasShift];knee=c[Knee];stages=c[Cascade];supply=c[SoftSupply];
  // At lower gains the treble bypass around the volume control is stronger.
  capPole=feel::pole(2050,sr);
  shine=.01*p[Sparkle]*c[BrightCap]*1.48/(1+std::pow(p[Drive]/24.,2));
  power=c[PowerGain]+p[Drive]*(.006+.017*classic);level=pow(10.,p[Output]/20.);
  threshold=p[Gate]<=-89.9?0:pow(10.,p[Gate]/20.);
  release=exp(-1/(.036*sr));attack=1-exp(-1/(.00025*sr));
  decay=1-exp(-1/(.042*sr));recover=1-exp(-1/(.105*sr));
  double os=sr*4;
  path.setup(os,c);
  if(path.active){
   decay=feel::relax(.042-.022*path.diode-.034*path.split-.028*path.fuzz,sr);
   recover=feel::relax(.105+.036*path.diode-.063*path.split+.064*path.fuzz,sr);
  }
  sag=p[Sag]*.01;mix=p[Mix]*.01;
  double deep=classic*std::clamp((120.-p[Tight])/60.,0.,1.);
  hp.set(sr,p[Tight],0,-1);bite.set(sr,1450,c[PreMid]-3*deep);
  inter.set(os,47+16*classic+218*path.diode+48*path.split,0,-1);
  bright.set(os,9400-1800*classic-2600*path.fuzz,0,1);
  mid.set(os,660+120*classic,p[Mid]-2*classic);
  body.set(os,225,p[Body]*.35);pres.set(os,2850,p[Presence]);
  lp.set(os,p[Cab],0,1);lp2.set(os,p[Cab]*1.12,0,1);
  dc.set(sr,39+25*classic,0,-1);res.set(sr,c[CabLow],c[CabRes]-.8*deep);
  box.set(sr,c[StackFreq],c[StackLoss]-deep*1.2);
  low.set(sr,39+27*classic-18*deep+91*path.diode,0,-1);focus.set(sr,730,1.7*classic);
  edge.set(sr,4020,c[CabEdge]);cut.set(sr,c[CabHi],0,1);extra.set(sr,c[CabHi],0,1);
  shelf.set(sr,2400,0,1);notch.set(sr,242,-1.5*classic);
  thump.set(sr,82,10.5*deep);lowmid.set(sr,200,p[Body]*.75+deep*1.5);
  air.set(sr,5300,4.1*classic+.033*p[Sparkle]);
  clarity.set(sr,1450,1.55*classic-1.8*deep);
  cone.set(sr,2550,c[ConeGain]);smooth.set(sr,4350,-p[Smooth]);
 }
 double stage(double z){
  // Vary the shape and asymmetry of the first stage, then vary how much
  // of a second saturated triode drives the power stage. All run at 4x.
  double u=z*pre+bias;
  double a=path.weight>=1.?0.:tanh(u)-offset;
  if(knee>0) {
   double tight=u/std::sqrt(1+u*u);
   a+=knee*(tight-bias/std::sqrt(1+bias*bias)-a);
  }
  if(path.active)a=(1-path.weight)*a+path.preamp(z*pre,bias,touch.amount*touch.hit);
  double b=pres.tick(mid.tick(body.tick(bright.tick(inter.tick(a)))));
  if(stages>0)b+=stages*(tanh(1.95*b-.105)+.10461581914865053-b);
  double w=path.active?path.output(b*power,supply*sag*load):tanh(b*power/(1+supply*sag*load));
  return lp2.tick(lp.tick(w));
 }
 double tick(double in,double live){
  double v=in*gain;
  peak=std::max(fabs(v),peak*release);
  if(peak<1e-20)peak=0;
  double target=threshold==0?1:std::clamp(peak/threshold-.5,0.,1.);
  open+=(target-open)*(target>open?attack:decay);
  if(open<1e-20)open=0;
  double z=bite.tick(hp.tick(v*open+1e-24)),sum=0;
  touch.sense(z,drive,live);
  // High pass in parallel, ahead of the distortion. The bright pick
  // transient can drive the tubes without amplifying the low strings.
  z+=shine*(z-feel::follow(cap,z,capPole))*(1+.28*touch.amount*touch.hit);
  pre=drive*touch.boost;
  bias=.16*skew+grid*(touch.bias-.16);
  offset=classic==1?touch.offset:tanh(bias);
  for(int i=1;i<=4;i++)sum+=stage(last+(z-last)*(.25*i));
  last=z;sum*=.25;
  load+=(sum*sum-load)*(sum*sum>load?decay:recover);
  return touch.speaker(cabinet(sum),load,sag);
 }
 double cabinet(double sum){
  double cab=smooth.tick(cone.tick(box.tick(res.tick(dc.tick(sum)))));
  cab=extra.tick(cut.tick(edge.tick(focus.tick(low.tick(cab)))));
  cab=notch.tick(cab);cab=(1+1.35*classic)*cab-1.13*classic*shelf.tick(cab);
  return clarity.tick(air.tick(thump.tick(lowmid.tick(cab))));
 }
};
struct Spread {
 static constexpr int mask=16383;
 float mem[mask+1]{};
 unsigned at=0;
 double phase=0,lfo=0,step=0,rate=48000;
 Filter high;
 // Clear in place. A temporary would put 64 KB on the audio thread stack.
 void reset(double sr){
  std::fill(mem,mem+mask+1,0.f);
  at=0;phase=lfo=0;high=Filter{};setup(sr);
 }
 void setup(double sr){
  rate=std::min(sr,384000.);high.set(sr,145,0,-1);
  step=6.28318530718*.43/sr;
 }
 double tick(double z){
  mem[at]=float(high.tick(z));
  double delay=rate*(.014+.00092*sin(phase)+.00053*sin(lfo));
  phase+=step;lfo+=step*1.67;
  if(phase>6.28318530718)phase-=6.28318530718;
  if(lfo>6.28318530718)lfo-=6.28318530718;
  unsigned j=unsigned(delay);double f=delay-j;
  double y=mem[(at-j)&mask]*(1-f)+mem[(at-j-1)&mask]*f;
  at=(at+1)&mask;
  return y;
 }
};
struct Amp {
 Morph circuit;
 void model(int id){circuit.target(id);}
 feel::RoomMic room;
 tt::TraceEQ trace;
 float unmatched=0;
 double wetGain=1,wetGoal=1;
 void wetTrim(float db){wetGoal=db==0?1:std::pow(10.,db/20.);}
 double live=1,liveRamp=0;
 Channel ch[2];Spread spread;Patch smooth=defaults;
 double sr=48000, amount=0,normalize=1,ramp=0,on=1;
 float inputPeak=0,outputPeak=0;
 void reset(double rate,const Patch& settings,const tt::Curve& curve={},int family=0,float trim=0){
  circuit.reset(family);
  wetTrim(trim);wetGain=wetGoal;
  trace.reset(rate,curve,settings[Match]);unmatched=0;
  sr=rate;room.reset(rate);live=settings[LiveMode];liveRamp=1/(.024*rate);
  for(auto& channel:ch)channel=Channel{};
  spread.reset(sr);
  smooth=settings;on=1-settings[Bypass];ramp=1/(.005*sr);
  inputPeak=outputPeak=0;
  prepare(settings,1,true);
 }
 void prepare(const Patch& settings,int n,bool force=false){
  trace.prepare(settings[Match],n);
  if(wetGain!=wetGoal){
   wetGain+=(1-exp(-n/(.013*sr)))*(wetGoal-wetGain);
   if(std::abs(wetGoal-wetGain)<1e-6)wetGain=wetGoal;
  }
  if(!force&&!circuit.moving&&settings==smooth)return;
  double k=1-exp(-n/(.013*sr));
  for(int i=0;i<N;i++){
   float delta=settings[i]-smooth[i];
   if(fabs(delta)<.000005*std::max(1.f,hi[i]-lo[i]))smooth[i]=settings[i];
   else smooth[i]+=float(k*delta);
  }
  smooth[Bypass]=settings[Bypass];smooth[LiveMode]=settings[LiveMode];
  circuit.advance(k);
  for(auto& c:ch)c.setup(sr,smooth,circuit.current);
  amount=smooth[Width]*.0105;normalize=1/sqrt(1+amount*amount*.95);
 }
 static double protect(double v){
  double a=fabs(v);
  return a<.82?v:copysign(.82+.165*tanh((a-.82)/.165),v);
 }
 // Output ceiling after protect(). Linear up to 0.70 (-3.1 dBFS), then
 // approaches 0.84 (-1.5 dBFS) to leave headroom for inter-sample peaks.
 // Zero latency, so the true peak is lowered but not guaranteed.
 // protect() alone still shapes the training data in examples.cpp.
 static constexpr double knee=.70,ceiling=.84;
 static double limit(double v){
  double a=fabs(v);
  return a<=knee?v:copysign(knee+(ceiling-knee)*tanh((a-knee)/(ceiling-knee)),v);
 }
 void tick(float l,float r,float& left,float& right){
  if(!std::isfinite(l))l=0;if(!std::isfinite(r))r=0;
  live=std::clamp(live+(smooth[LiveMode]>.5?liveRamp:-liveRamp),0.,1.);
  double a=ch[0].tick(l,live),b=ch[1].tick(r,live);
  unmatched=float(.5*(a+b));
  a*=wetGain;b*=wetGain;
  trace.run(a,b);
  double side=amount*spread.tick((a+b)*.5);
  double reflections,stereo;
  room.process((a+b)*.5,reflections,stereo);
  double send=smooth[Room]*.01*live;
  // Preserve mono at WIDTH 0. The lateral component cancels when folded down.
  side+=stereo*send*amount;
  a+=send*reflections;b+=send*reflections;
  double mix=ch[0].mix,level=ch[0].level;
  double L=limit(protect(level*((1-mix)*l+mix*normalize*(a+side))));
  double R=limit(protect(level*((1-mix)*r+mix*normalize*(b-side))));
  on=std::clamp(on+(smooth[Bypass]>.5?-ramp:ramp),0.,1.);
  left=float(l+(L-l)*on);right=float(r+(R-r)*on);
  inputPeak=std::max(inputPeak,float(ch[0].gain*std::max(fabs(l),fabs(r))));
  outputPeak=std::max(outputPeak,std::max(std::abs(left),std::abs(right)));
 }
};
