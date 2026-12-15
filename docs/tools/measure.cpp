// Offline release measurements. Compile with -O3 and leave assertions enabled.
// Sine projections at 48 kHz. See docs/04-dsp.md for interpretation.
#include "../../src/Engine.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <memory>
namespace {
struct Result { double db, residual; };
Result point(int voice, float sparkle, int hz, float peak) {
    constexpr int rate=48000, kept=rate/2;
    auto amp=std::make_unique<Amp>();
    auto p=patches[voice].values;
    p[Width]=p[Room]=0;
    p[Sparkle]=sparkle;
    amp->reset(rate,p,{},voice);
    double energy=0,s=0,c=0;
    for(int j=0;j<rate;++j) {
        double angle=tt::tau*hz*j/rate;
        float x=float(peak*std::sin(angle)),l,r;
        amp->tick(x,x,l,r);
        assert(std::isfinite(l) && l==r);
        if(j<kept)continue;
        s+=l*std::sin(angle);c+=l*std::cos(angle);energy+=l*l;
    }
    double fund=2*(s*s+c*c)/kept;
    assert(fund>0);
    return {10*std::log10(fund/kept),100*std::sqrt(std::max(0.,energy/fund-1))};
}
}
int main(){
    puts("sweep,frequency_hz,input_peak,curve_a,curve_b");
    for(int hz:{80,100,120,150,196,250,316,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000}) {
        double off=point(0,0,hz,.025f).db;
        printf("sparkle_db,%d,0.025,%.5f,%.5f\n",hz,point(0,36,hz,.025f).db-off,point(0,72,hz,.025f).db-off);
    }
    for(int i=1;i<=20;++i){
        float x=i*.025f;
        printf("residual_pct,196,%.3f,%.5f,%.5f\n",x,point(0,72,196,x).residual,point(1,60,196,x).residual);
    }
}
