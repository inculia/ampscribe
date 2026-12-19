#include "Engine.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <chrono>
#include <limits>
#include <vector>
// Make the Live controls independently testable, including by a native build.
void checkLive(int sr){
 Amp classic,none,amp;
 Patch original=defaults,flat=defaults,mono=defaults;
 original[LiveMode]=0;
 flat[Touch]=flat[Room]=0;
 mono[Room]=100;mono[Touch]=100;mono[Width]=0;
 classic.reset(sr,original);none.reset(sr,flat);amp.reset(sr,mono);
 double tail=0,energy=0;
 for(int j=0;j<sr/2;j++){
  float x=(j<sr/8)?float(.22*std::sin(6.283185307179586*147*j/sr)):0;
  float a,b,c,d,l,r;
  classic.tick(x,x,a,b);none.tick(x,x,c,d);amp.tick(x,x,l,r);
  assert(a==c&&b==d&&l==r&&std::isfinite(l));
  energy+=l*l;
  if(j>sr/8+sr/4)tail=std::max(tail,std::abs(double(l)));
 }
 assert(energy>.1&&tail<1e-5);
 // A level step should clean up as the guitar volume is rolled back.
 auto harmonic=[&](float level,bool live){
  Patch p=patches[tt::EndTone].values;p[Room]=p[Width]=0;p[LiveMode]=live?1:0;
  amp.reset(sr,p,{},tt::EndTone);
  double energy=0,re=0,im=0;
  for(int j=0;j<sr;j++){
   const double phase=6.283185307179586*196*j/sr;
   float a,b,x=float(level*std::sin(phase));amp.tick(x,x,a,b);
   if(j>=sr/2){energy+=a*a;re+=a*std::cos(phase);im+=a*std::sin(phase);}
  }
  double fundamental=2*(re*re+im*im)/(sr/2);
  return 10*std::log10(std::max(1e-15,(energy-fundamental)/fundamental));
 };
 double lowDelta=harmonic(.015625f,true)-harmonic(.015625f,false);
 double highDelta=harmonic(.25f,true)-harmonic(.25f,false);
 assert(lowDelta< -3&&std::abs(highDelta)<1);
 // Check the LIVE crossfade length, bypass independence and no step on input lock.
 Patch a=defaults,b=defaults;b[InputLock]=0;
 classic.reset(sr,a);amp.reset(sr,b);
 for(int j=0;j<sr/24;j++){
  float l,r,u,v;
  if(j==10){a[LiveMode]=b[LiveMode]=0;classic.prepare(a,64);amp.prepare(b,64);}
  classic.tick(.2f,-.1f,l,r);amp.tick(.2f,-.1f,u,v);
  assert(l==u&&r==v);
  if(j==10+int(.012*sr))assert(std::abs(.5-amp.live)<.005);
 }
 assert(amp.live==0);
 printf("%d Hz, quiet and loud THD changes %+.2f / %+.2f dB, peak after 250 ms %.2g\n",sr,lowDelta,highDelta,tail);
}
// Steady-state measurements isolate the preamp/power path from WIDTH and
// short room reflections. Use an exact integer number of cycles.
void checkVoicing(){
 constexpr int sr=48000;
 auto sweep=[&](int m,float peak,int frequency,float sparkle){
  Patch p=patches[m].values;
  p[Room]=p[Width]=0;p[Sparkle]=sparkle;
  Amp dsp;dsp.reset(sr,p,{},m);
  double power=0,cosine=0,sine=0;
  for(int i=0;i<sr;i++){
   double phase=tt::tau*frequency*i/sr;
   float x=float(peak*std::sin(phase)),a,b;
   dsp.tick(x,x,a,b);
   if(i<sr/2)continue;
   power+=a*a;cosine+=a*std::cos(phase);sine+=a*std::sin(phase);
  }
  double fundamental=2*(cosine*cosine+sine*sine)/(sr/2);
  return std::array<double,2>{100*std::sqrt(std::max(0.,power/fundamental-1)),10*std::log10(fundamental/(sr/2))};
 };
 auto clean=sweep(tt::USClean,.25f,196,72);
 auto cleanLow=sweep(tt::USClean,.025f,196,72);
 auto edge=sweep(tt::USEdge,.25f,196,60);
 auto edgeLow=sweep(tt::USEdge,.025f,196,60);
 auto d=[&](int hz){return sweep(0,.025f,hz,72)[1]-sweep(0,.025f,hz,0)[1];};
 printf("196 Hz THD+N 0.025 / 0.25 peak, clean %.3f / %.3f%%, edge %.3f / %.3f%%; SPARKLE 0->72 at 196 Hz %+.2f and 4 kHz %+.2f dB\n",
  cleanLow[0],clean[0],edgeLow[0],edge[0],d(196),d(4000));
 assert(cleanLow[0]<.5&&clean[0]<1.5&&edgeLow[0]<1.3&&edge[0]>4&&edge[0]<12);
 assert(edge[0]>6*edgeLow[0]&&d(4000)-d(196)>4&&d(196)<1);
 for(int i=0;i<NP;i++){
  for(int k=0;k<N;k++)assert(patches[i].values[k]>=lo[k]&&patches[i].values[k]<=hi[k]);
 }
 // Switching without moving any knobs must crossfade the circuit, too.
 Amp moved; moved.reset(sr,defaults);moved.model(tt::EndTone);
 assert(moved.circuit.moving);
 for(int i=0;i<sr/64;i++){
  moved.prepare(defaults,64);
  if(i==0)assert(moved.circuit.current[EndTonePath]>0&&moved.circuit.current[EndTonePath]<.2);
  for(int j=0;j<64;j++){
   float l,r;moved.tick(0,0,l,r);
   assert(std::isfinite(l+r)&&fabs(l)<1e-6&&fabs(r)<1e-6);
  }
 }
 assert(!moved.circuit.moving&&moved.circuit.current==circuits[tt::EndTone]);
}
int main(){
 checkVoicing();
 std::mt19937 gen(885);
 std::uniform_real_distribution<float> sample(-.5f,.5f);
 for(int sr:{32000,44100,48000,88200,96000,192000}){
  checkLive(sr);
  Amp dsp; double peak=0;
  for(int p=0;p<NP;p++){
   dsp.reset(sr,patches[p].values,{},p);
   double e=0;
   float l=0,r=0;
   for(int j=0;j<sr;j++){
    if(j%64==0)dsp.prepare(patches[p].values,64);
    float a=.095*sin(518.*j/sr)+.032*sin(1848.*j/sr);
    if(j>sr/2)a=0;
    dsp.tick(a,a,l,r);
    assert(std::isfinite(l)&&std::isfinite(r)&&fabs(l)<1&&fabs(r)<1);
    peak=std::max(peak,std::max(fabs(l),fabs(r)));e+=l*l+r*r;
   }
   assert(e>.1&&fabs(l)<.00001&&fabs(r)<.00001);
  }
  for(int i=0;i<250;i++){
   Patch patch{};
   for(int j=0;j<N;j++)patch[j]=(gen()&1)?hi[j]:lo[j];
   int count=1+gen()%64;
   dsp.model(gen()%NP);dsp.prepare(patch,count);
   for(int j=0;j<count;j++){
    float l,r;
    dsp.tick(sample(gen),sample(gen),l,r);
    assert(std::isfinite(l)&&std::isfinite(r)&&fabs(l)<1&&fabs(r)<1);
   }
  }
  Patch off=defaults;off[Bypass]=1;
  dsp.reset(sr,off);
  float l=.257f,r=-.39f;
  dsp.tick(l,r,l,r);assert(l==.257f&&r==-.39f);
  dsp.reset(sr,defaults);
  dsp.tick(std::numeric_limits<float>::quiet_NaN(),INFINITY,l,r);
  assert(std::isfinite(l+r));
  printf("%d Hz OK, test peak %.3f\n",sr,peak);
 }
 // Output ceiling: unchanged below the knee, continuous, monotonic and bounded.
 for(double v=0;v<=Amp::knee;v+=.001)assert(Amp::limit(v)==v&&Amp::limit(-v)==-v);
 for(double v=Amp::knee,prev=Amp::knee;v<100;v*=1.001){
  double y=Amp::limit(v);assert(y>=prev&&y<=Amp::ceiling&&Amp::limit(-v)==-y);prev=y;
 }
 {
  // Worst case gain staging on every circuit stays under the ceiling.
  for(int m=0;m<NP;m++){
   Patch p=patches[m].values;p[Input]=24;p[Drive]=48;p[Output]=6;p[Room]=100;p[Width]=100;
   Amp d;d.reset(48000,p,{},m);
   for(int i=0;i<24000;i++){
    if(i%64==0)d.prepare(p,64);
    float x=float(sin(.0144*i)),l,r;d.tick(x,-x,l,r);
    assert(std::abs(l)<=Amp::ceiling&&std::abs(r)<=Amp::ceiling);
   }
  }
 }
 // A second reset must restore every delay line exactly (cleared in place).
 {
  Patch wide=defaults;wide[Width]=100;wide[Room]=100;
  Amp d;std::vector<float> first;
  for(int pass=0;pass<2;pass++){
   d.reset(48000,wide);
   for(int i=0;i<9600;i++){
    if(i%64==0)d.prepare(wide,64);
    float x=i<2400?float(.2*sin(.031*i)):0.f,l,r;d.tick(x,x,l,r);
    if(!pass){first.push_back(l);first.push_back(r);}
    else assert(first[2*i]==l&&first[2*i+1]==r);
   }
  }
 }
 double seconds[2]{};
 for(int mode=0;mode<=1;mode++){
  Amp d;d.reset(48000,defaults);
  double check=0;float l,r;
  auto t=std::chrono::steady_clock::now();
  for(int i=0;i<480000;i++){
   if(i%64==0)d.prepare(defaults,64);
   float x=(!mode||i<100)?sample(gen):0;
   d.tick(x,x,l,r);check+=l*r;
  }
  double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count();
  printf("%s 10 s render CPU %.3f s checksum %.6f\n",mode?"tail":"signal",elapsed,check);
  seconds[mode]=elapsed;
  if(mode){
   // A silent tail must not leave denormal filter states (slow on x86).
   auto normal=[](double x){return std::fpclassify(x)!=FP_SUBNORMAL;};
   for(auto& c:d.ch){
    for(const Filter* f:{&c.clarity,&c.thump,&c.lowmid,&c.air,&c.shelf,&c.notch,&c.low,&c.focus,&c.edge,&c.cut,
                         &c.extra,&c.hp,&c.bite,&c.inter,&c.bright,&c.mid,&c.body,&c.pres,&c.dc,&c.lp,&c.lp2,
                         &c.res,&c.box,&c.cone,&c.smooth})assert(normal(f->x)&&normal(f->y));
    assert(normal(c.touch.cabinet.z1)&&normal(c.touch.cabinet.z2));
   }
  }
 }
 // Generous bound against timing noise. Denormals made the tail over 10x slower.
 assert(seconds[1]<2*seconds[0]+.05);
}
