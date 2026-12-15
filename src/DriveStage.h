#pragma once
#include "Circuit.h"
#include "Live.h"

// Extra preamp and power paths. The three weights also work while morphing.
// Audio state lives in the channel. All nonlinear stages run at 4x.
struct DriveStage {
 double diode=0,split=0,fuzz=0,weight=0;
 double pole=0,low=0,charge=0,memory=0,returnPole=0,feedback=0;
 bool active=false;

 void setup(double os,const Circuit& c){
  diode=c[DiodePath];split=c[SplitPath];fuzz=c[FuzzPath];
  weight=diode+split+fuzz;
  active=weight>0;
  if(!active){low=memory=feedback=0;return;}
  pole=feel::pole(340+210*diode,os);
  charge=feel::relax(.004+.024*fuzz,os);
  returnPole=feel::pole(156,os);
 }
 static double knee(double v){
  return v/std::sqrt(1+v*v);
 }
 double preamp(double z,double bias,double hit){
  double bass=feel::follow(low,z,pole),treble=z-bass,wet=0;
  if(diode>0){
   // Parallel clean path around unequal diode thresholds. The lower strings
   // stay clearer while the upper mids reach the knee earlier.
   double v=treble*1.70+.17*bass;
   double a=v+bias;
   double rail=a<0?.54:1.23;
   double b=bias<0?.54:1.23;
   wet+=diode*(.80*(rail*knee(a/rail)-b*knee(bias/b))+.20*knee(.74*z));
  }
  if(split>0){
   // Keep bass from modulating the first high-band clipper. A low band
   // with a quieter threshold feeds a second biased gain stage.
   double attack=1+.28*hit;
   double a=.46*knee(.68*bass)+.96*knee(1.06*attack*treble);
   wet+=split*(knee(1.77*a+.23)-knee(.23));
  }
  if(fuzz>0){
   // Two opposing limiters with a slowly moving bias. The second stage
   // flattens the envelope down to a much lower input than the stack.
   double a=knee(1.28*z-.19*memory);
   double q=feel::follow(memory,a,charge);
   wet+=fuzz*knee(3.72*(a-.71*q));
  }
  return wet;
 }
 double output(double v,double sagLoad){
  // Frequency-dependent local feedback in the tight power stage.
  v-=split*.63*feedback;
  double a=std::tanh(v/(1+sagLoad));
  if(split>0)feel::follow(feedback,a,returnPole);
  return a;
 }
};
