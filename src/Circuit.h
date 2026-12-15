#pragma once
#include "Params.h"

// Each row defines the non-linear stages and the passive voicing around
// them. Blend physical parameters instead of sliding a discrete model id
// through unrelated amps or switching an active filter abruptly.
enum Property {
 PreGain, Asymmetry, Knee, Cascade, PowerGain, SoftSupply, BiasShift,
 BrightCap, PreMid, StackFreq, StackLoss, CabLow, CabRes, CabHi, CabEdge,
 ConeGain, EndTonePath, DiodePath, SplitPath, FuzzPath, Count
};
using Circuit=std::array<double,Count>;
constexpr Circuit circuits[NP]={
 // pre   asym  knee  casc   power sag  grid   cap  bite   stack    cab tuning      cone   old
 { .56,  .33,   .10,  .00,  1.10, .68, .23,  1.1,   .2, 473,-4.6, 117,2.1,7980,1.3, 1.2, 0}, // US clean
 { .81,  .79,   .23,  .18,  1.32,1.31, .78,   .9,   .7, 485,-4.1, 123,2.5,7440,1.6, 1.0, 0}, // US edge
 { .69,  .04,   .03,  .00,  1.03, .29, .04,  .52,  .05, 648, -.4, 104, .9,8660, .5,  .5, 0}, // solid state
 { .83, 1.05,   .25,  .28,  1.41,1.12, .83,  1.2,  1.7, 598,-1.3, 135,1.6,7150,2.3, 2.7, 0}, // chime
 { .91, 1.41,   .46,  .26,  1.62,1.84,1.27,  .56,  1.1, 386, 1.4, 156,2.2,5320,1.0,  .9, 0}, // small combo
 { .84,  .96,   .47,  .62,  1.63,1.16,1.11,  .93,  3.0, 535,-1.2, 113,3.1,6460,2.0, 3.2, 0}, // stack
 { .93,  .53,   .79,  .91,  1.33, .94, .91,  .59,  5.0, 430,-3.3, 102,3.9,6250,3.0, 4.0, 0}, // high gain
 {1.00, 1.00,   .00,  .00,  1.12,1.35,1.00,  .78,  5.0, 410,-2.2, 121,3.2,6400,3.0, 4.5, 1}, // EndTone
 {1.33, 1.90,   .00,  .00,  1.19,1.44,1.25, 1.08,  2.6, 570,-4.7, 192, .6,8120,4.6, 8.3, 0,1,0,0}, // Prism OD
 {1.65,  .12,   .00,  .00,  1.56, .53, .36,  .56,  3.5, 475,-2.4, 137,4.3,5240,4.1, 3.8, 0,0,1,0}, // Iron Pulse
 {3.30,  .00,   .00,  .00,  1.18,1.03, .12,  .82,   .8, 260, 2.4, 104,1.7,5980, .3,  .4, 0,0,0,1}  // Fuzz Bloom
};
struct Morph {
 Circuit current=circuits[0];
 int destination=0;
 bool moving=false;
 void reset(int id){
  destination=std::clamp(id,0,NP-1);
  current=circuits[destination];moving=false;
 }
 void target(int id){
  id=std::clamp(id,0,NP-1);
  if(id!=destination){destination=id;moving=true;}
 }
 void advance(double k){
  if(!moving)return;
  moving=false;
  for(int i=0;i<Count;i++){
   double goal=circuits[destination][i],delta=goal-current[i];
   if(std::abs(delta)<1e-6*std::max(1.,std::abs(goal)))current[i]=goal;
   else{current[i]+=k*delta;moving=true;}
  }
 }
};
