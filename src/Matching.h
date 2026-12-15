#pragma once
#include "MatchCore.h"
#include "Inference.h"

namespace tt {
inline Curve baseline(const Profile& p){
 Curve c{};
 const auto& stock=patches[p.preset].values;
 auto v=settings(p);
 const int idx[]={Drive,Sag,Touch,Sparkle,Cab};
 for(int i=0;i<bands;i++){
  double db=ai::spectra[p.preset][i];
  for(int j=0;j<5;j++)db+=ai::slopes[5*p.preset+j][i]*(v[idx[j]]-stock[idx[j]]);
  c[i]=float(db);
 }
 return c;
}
inline Profile analyzeProfile(const Fingerprint& result,const std::string& name){
 auto p=referenceProfile(result,name);
 p.estimate=ai::estimate(result);p.preset=p.estimate.family;
 p.eq=fit(p.target,baseline(p));
 return p;
}
inline void switchModel(Profile& p,int preset){
 selectModel(p,preset);
 if(p.loaded)p.eq=fit(p.target,baseline(p));
}
}
