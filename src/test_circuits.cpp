#include "MatchCore.h"
#ifdef TEST_WITH_NETWORK
#include "Matching.h"
#endif
// Real-time and analyzer invariants. Test signals only, never audition audio.
#include "Engine.h"
#include "Voice.h"
#include <cassert>
#include <cstdlib>
#include <new>
#include <cstdio>
#include <random>

static bool checking=false;
static size_t allocations=0;
void* operator new(std::size_t n){
 if(checking)++allocations;
 if(auto p=std::malloc(n?n:1))return p;
 throw std::bad_alloc();
}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{std::free(p);}
void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}
void operator delete[](void* p,std::size_t)noexcept{std::free(p);}

static void transitions(int rate){
 Amp a;
 std::mt19937 gen(9872);
 std::uniform_real_distribution<float> r(-1,1);
 int blocks[]={1,17,32,64,97,256,512};
 a.reset(rate,defaults);
 checking=true;
 for(int from=0;from<NP;from++)for(int to=0;to<NP;to++){
  Patch p=patches[from].values;
  a.reset(rate,p,{},from);
  a.model(to);
  p=patches[to].values;
  if((to+from)%3==0)p[Drive]=48;
  if((to+from)%3==1)p[Drive]=0;
  if(to%2)p[LiveMode]=0;
  // Move all paths while processing a stereo signal. No silence needed.
  for(int k=0;k<22;k++){
   int n=blocks[k%7];a.prepare(p,n);
   for(int i=0;i<n;i++){
    float l,r0;
    a.tick(r(gen)*.29f,r(gen)*.22f,l,r0);
    assert(std::isfinite(l+r0)&&fabs(l)<=1&&fabs(r0)<=1);
   }
  }
 }
 for(int m=0;m<NP;m++){
  Patch p=patches[m].values;
  a.reset(rate,p,{},m);
  assert(a.ch[0].path.active==(m>=tt::Prism));
  for(int k=0;k<rate/4;k++){
   float l,r0;a.tick(0,0,l,r0);
   assert(std::isfinite(l+r0)&&fabs(l)<1e-6&&fabs(r0)<1e-6);
  }
 }
 checking=false;
 assert(allocations==0);
 printf("%d Hz, %d directed switches, stereo, silence and no new/new[] allocations OK\n",
        rate,NP*NP);
}
static void stereo(){
 using namespace tt;
 constexpr int rate=48000,n=3*rate;
 std::mt19937 random(572);
 std::uniform_real_distribution<float> samples(-.2f,.2f);
 std::vector<float> a(n),b(n),ab(n*2),ba(n*2),opposite(n*2);
 for(int i=0;i<n;i++){
  a[i]=samples(random);
  b[i]=.24f*std::sin(tau*200*i/rate)+.03f*samples(random);
  ab[2*i]=ba[2*i+1]=opposite[2*i]=a[i];
  ab[2*i+1]=ba[2*i]=b[i];opposite[2*i+1]=-a[i];
 }
 auto measure=[](const std::vector<float>& input,int channels){
  Analyzer analyzer(rate);Fingerprint f;
  for(size_t i=0;i<n;i+=125){
   analyzer.push(input.data()+channels*i,std::min(size_t(n)-i,size_t(125)),channels);
  }
  assert(analyzer.finish(f)==Error::Ok);return f;
 };
 auto left=measure(a,1),right=measure(b,1),pair=measure(ab,2),swapped=measure(ba,2);
 auto inverted=measure(opposite,2);
 assert(pair.decorrelation>.95&&inverted.decorrelation<.001);
 for(int i=0;i<features;i++){
  assert(std::abs(pair.x[i]-swapped.x[i])<.001);
  if(i<bands)assert(std::abs(left.x[i]-inverted.x[i])<.001);
  else{
   double l=std::min(left.x[i],right.x[i]),h=std::max(left.x[i],right.x[i]);
   assert(pair.x[i]>=l-.001&&pair.x[i]<=h+.001);
  }
 }
 puts("stereo separation, channel permutation and polarity OK");
#ifdef TEST_WITH_NETWORK
 ai::Scores scores{};
 auto estimate=ai::estimate(pair,&scores);
 assert(estimate.family==ai::estimate(swapped).family);
 assert(std::abs(std::accumulate(scores.begin(),scores.end(),0.)-1)<1e-8);
 puts("classifier scores OK");
#endif
}
int main(){
 static_assert(tt::USClean==0&&tt::Modern==6&&tt::EndTone==7&&tt::Prism==8&&tt::Iron==9&&tt::Fuzz==10);
 for(int rate:{32000,44100,48000,88200,96000,192000})transitions(rate);
 stereo();
}
