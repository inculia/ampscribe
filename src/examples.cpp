// Native offline data generator for train.py. The exact deployed DSP and
// analyzer, with randomized gain staging, recording EQ and mic coloration.
#include "Engine.h"
#include "Spectrum.h"
#include <cstdio>
#include <vector>
#include <random>
#include <cstring>

int main(int argc,char** argv){
 if(argc!=3)return 2;
 const int start=atoi(argv[1]),end=atoi(argv[2]);
 if((start!=0&&start!=1&&start!=924&&start!=925)||(end!=(start<2?924:1068)))return 2;
 const unsigned rate=48000,n=rate*3/2;
 std::vector<float> x(n),y(n);
 for(int group=start;group<end;group+=2){
  if(fread(x.data(),sizeof(float),n,stdin)!=n)return 4;
  // Each training part has another pass with a different pickup resonance,
  // input trim and speaker-mic chain. Test groups receive only one render.
  for(int alt=0;alt<=(group<780);alt++){
  std::mt19937 rng(45239+group+alt*1500);
  auto rand=[&](){return (rng()/4294967296.)*2-1;};
  double input=std::pow(10.,rand()*3.5/20.);
  std::vector<float> pickup=x;
  if(alt){
   Filter peak,coil,cut;
   peak.set(rate,3050+rand()*1570,3+rand()*7);
   coil.set(rate,580+rand()*290,rand()*4);
   cut.set(rate,6400+rand()*3000,0,1);
   double high=0,top=0,coupling=.96+rand()*.42,tilt=rand()*1.14;
   for(float& v:pickup){
    high+=(v-high)*.196;
    v=float(cut.tick(peak.tick(coil.tick(v+tilt*(v-high)))));
    top=std::max(top,double(std::abs(v)));
   }
   for(float& v:pickup)v*=float(.251/top);
   input*=coupling;
  }
  for(int m=0;m<NP;m++){
   rng.seed(324979+group+alt*2000+m*4000);
   Patch p=patches[m].values;
   bool base=!alt&&group%7==0;
   auto vary=[&](int param,double span){
    double v=base?0:rand()*span;
    p[param]=std::clamp(float(std::round((p[param]+v)/step[param])*step[param]),lo[param],hi[param]);
   };
   vary(Drive,5);vary(Sag,23);vary(Touch,23);vary(Sparkle,27);vary(Cab,1050);
   vary(Body,2.0);vary(Mid,2.0);vary(Presence,2.0);vary(Tight,15);
   p[Gate]=-90;
   Channel channel;channel.setup(rate,p,circuits[m]);
   Filter mic,low,upper;
   mic.set(rate,1400+rand()*650,base?0:rand()*2.5);
   low.set(rate,245+rand()*65,base?0:rand()*3);
   upper.set(rate,3800+rand()*1400,base?0:rand()*3.5);
   double envelope=0,compression=base?0:std::max(0.,rand())*2.6;
   double dry=base?1:input,room=base?0:rand()*.16;
   unsigned lag=unsigned(640+rand()*400);
   for(unsigned i=0;i<n;i++){
    double v=channel.tick(pickup[i]*dry,1)*channel.level;
    v=upper.tick(low.tick(mic.tick(v)));
    envelope+=((std::abs(v)>envelope)?.009:.00042)*(std::abs(v)-envelope);
    v=Amp::protect(v/(1+envelope*compression));
    y[i]=float(v+(i>=lag?room*y[i-lag]:0));
   }
   tt::Analyzer a(rate);
   tt::Fingerprint fp;
   a.push(y.data(),n,1);
   if(a.finish(fp)!=tt::Error::Ok){
    fprintf(stderr,"Invalid audio in group %d variant %d model %d\n",group,alt,m);
    return 3;
   }
   printf("%d %d %d %.1f %.0f %.0f %.0f %.0f",group,m,base,p[Drive],p[Sag],p[Touch],p[Sparkle],p[Cab]);
   for(auto z:fp.x)printf(" %.7g",z);
   puts("");
  }
  }
 }
 return fgetc(stdin)!=EOF||ferror(stdin)||fflush(stdout)||ferror(stdout)?4:0;
}
