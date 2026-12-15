#pragma once
#include "Spectrum.h"
#include "Params.h"
#include "build/Network.h"

// All network inference happens in the import worker. No runtime or model
// files are needed. The audio callback only sees controls and a fixed EQ.
namespace tt { namespace ai {
template<size_t In,size_t Out>
inline std::array<double,Out> layer(const std::array<double,In>& x,
 const double (&matrix)[Out][In],const double (&bias)[Out],bool relu=true){
 std::array<double,Out> y{};
 for(size_t i=0;i<Out;i++){
  double sum=bias[i];
  for(size_t j=0;j<In;j++)sum+=matrix[i][j]*x[j];
  y[i]=relu?std::max(0.,sum):sum;
 }
 return y;
}
using Scores=std::array<double,NP>;
using Knobs=std::array<double,5>;
static_assert(sizeof(typeB2)/sizeof(double)==NP);
static_assert(sizeof(shapeB2)/sizeof(double)==NP);
static_assert(sizeof(spectra)/sizeof(spectra[0])==NP);
static_assert(sizeof(slopes)/sizeof(slopes[0])==5*NP);
inline Features normalized(const Features& input){
 Features x{};
 for(size_t j=0;j<features;j++)x[j]=std::clamp((input[j]-mean[j])/scale[j],-3.,3.);
 return x;
}
struct Prediction {
 Scores scores{};
 void add(const Features& input,double weight){
  auto x=normalized(input);
  auto z=layer(layer(layer(x,typeW0,typeB0),typeW1,typeB1),typeW2,typeB2,false);
  double sum=0,peak=*std::max_element(z.begin(),z.end());
  for(auto& p:z){p=std::exp(p-peak);sum+=p;}
  // A second opinion which cannot see the fourteen absolute band levels.
  // Both classifiers reuse the same FFT, even on double-tracked stems.
  std::array<double,features-bands> dynamic{};
  std::copy(x.begin()+bands,x.end(),dynamic.begin());
  auto y=layer(layer(layer(dynamic,shapeW0,shapeB0),shapeW1,shapeB1),shapeW2,shapeB2,false);
  double den=0,top=*std::max_element(y.begin(),y.end());
  for(auto& p:y){p=std::exp(p-top);den+=p;}
  for(int i=0;i<NP;i++)scores[i]+=weight*(.58*z[i]/sum+.42*y[i]/den);
 }
};
inline Knobs predictKnobs(const Fingerprint& f,int family){
 const auto& p=patches[family].values;
 Knobs result{p[Drive],p[Sag],p[Touch],p[Sparkle],p[Cab]};
 auto add=[&](const Features& input,double weight){
  std::array<double,features+NP> x{};
  auto z=normalized(input);
  std::copy(z.begin(),z.end(),x.begin());
  x[features+family]=1.5;
  auto q=layer(layer(layer(x,knobW0,knobB0),knobW1,knobB1),knobW2,knobB2,false);
  for(size_t i=0;i<q.size();i++)result[i]+=weight*(center[i]+spread[i]*q[i]);
 };
 add(f.x,f.segments.empty()?1.:.34);
 for(auto& input:f.segments)add(input,.66/f.segments.size());
 return result;
}
inline double unit(double v){return std::clamp(v,0.,1.);}
inline Estimate estimate(const Fingerprint& f,Scores* ranking=nullptr){
 Prediction vote;
 vote.add(f.x,f.segments.empty()?1.:.34);
 for(auto& input:f.segments)vote.add(input,.66/f.segments.size());
 const Features& x=f.x;
 auto& score=vote.scores;
 // Very bright bridge pickups and short staccato notes can look like high
 // gain in a stationary spectrum. Strong transient contrast or narrow
 // harmonics with ample crest are independent evidence for a clean sound.
 double transient=unit((x[25]-.72)/1.1)*unit((x[21]-2.3)/.78);
 double pitched=unit((3.11-x[20])/.55)*unit((.52-x[15])/.06)*unit((x[21]-1.5)/.85);
 double clean=unit((f.crest-7.9)/1.4)*std::max(transient,pitched);
 double sparkle=unit((x[10]-x[8]+4.)/6.);
 // A treble-dominated or very dense upper spectrum can also be a
 // distorted amp through a sharply voiced cab. Do not let crest alone
 // override both classifiers in that case.
 double sparse=unit((-1.-x[22])/4.)*unit((.55-x[19])/.10);
 double prefer=sparse*clean*(.2+.8*sparkle)*(1-unit((f.decorrelation-.15)*2));
 for(int i=0;i<NP;i++)score[i]*=1-.87*prefer;
 score[USClean]+=.79*prefer;
 score[USEdge]+=.08*prefer;
 // When the playing is strongly saturated, use the closer measured cab
 // response to disambiguate the two high-gain circuits.
 if(score[Modern]+score[EndTone]>.5){
  auto distance=[&](int m){
   double error=0;
   for(int j=2;j<12;j++)error+=std::pow(x[j]-spectra[m][j],2);
   return std::sqrt(.1*error);
  };
  double a=distance(Modern),b=distance(EndTone);
  double evidence=unit((2.35-std::min(a,b))/1.8)*unit(std::abs(a-b)/2);
  double gain=score[Modern]+score[EndTone];
  score[Modern]=score[Modern]*(1-evidence)+(a<b?gain*evidence:0);
  score[EndTone]=gain-score[Modern];
 }
 if(ranking)*ranking=score;
 int family=int(std::max_element(score.begin(),score.end())-score.begin());
 auto& p=patches[family].values;
 auto k=predictKnobs(f,family);
 // Pull uncertain parameter guesses toward useful gain staging for the
 // chosen circuit. Compression and recovery are especially ambiguous.
 auto bounded=[&](int i,double value,double span,double strength){
  return std::clamp(p[i]+strength*std::clamp(value-p[i],-span,span),double(lo[i]),double(hi[i]));
 };
 if(family==USClean){
  k[0]+=(p[Drive]-k[0])*clean;
  k[3]+=(std::min(98.,p[Sparkle]+12*unit((x[22]+17)/11))-k[3])*clean;
 }
 Estimate out;out.family=family;
 out.drive10=int(std::round(10*bounded(Drive,k[0],7,.67)));
 out.sag=int(std::round(bounded(Sag,k[1]+std::clamp(3.-x[21],-1.,1.)*8,20,.57)));
 out.touch=int(std::round(bounded(Touch,k[2]+std::clamp(x[25]-.9,-.8,1.)*10,23,.58)));
 out.sparkle=int(std::round(bounded(Sparkle,k[3],26,.67)));
 out.cutoff10=int(std::round(bounded(Cab,k[4],1300,.74)*.1));
 return out;
}
}}
