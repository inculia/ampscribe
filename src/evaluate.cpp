#include "Matching.h"
#include <fstream>
#include <cstdio>
#include <cstring>

struct CountResults {
 int n=0,good=0,top2=0;
 double errors[5]{};
 void add(int m,const tt::Estimate& a,const double (&actual)[5],int runner){
  n++;good+=m==a.family;top2+=m==a.family||m==runner;
  double out[]={.1*a.drive10,double(a.sag),double(a.touch),double(a.sparkle),10.*a.cutoff10};
  for(int i=0;i<5;i++)errors[i]+=std::abs(out[i]-actual[i]);
 }
 void print(const char* desc)const{
  if(!n)return;
  printf("%-14s %4d/%4d (%5.1f%%)",desc,good,n,100.*good/n);
  printf(" top2 %5.1f%%",100.*top2/n);
  printf(" MAE");
  for(double err:errors)printf(" %.2f",err/n);
  puts("");
 }
};
int main(int argc,char** argv){
 bool test=argc==2&&!strcmp(argv[1],"--test");
 if(argc>1&&!test)return 2;
 std::ifstream src(test?"build/holdout.txt":"build/parts.txt");
 if(!src)return 2;
 int begin=test?924:780,group,family,base;
 bool seen[144][NP]{};
 CountResults total,stock,original,per[NP];
 while(src>>group>>family>>base){
  tt::Fingerprint f;
  double y[5];
  for(auto& z:y)if(!(src>>z))return 2;
  for(auto& z:f.x)if(!(src>>z))return 3;
  if(!test&&group<780)continue;
  if(group<begin||group>=begin+144||family<0)return 4;
  if(family>=NP||seen[group-begin][family])return 5;
  seen[group-begin][family]=true;
  for(int i=0;i<tt::bands;i++)f.db[i]=float(f.x[i]);
  f.crest=f.x[14];f.flatness=f.x[15];f.seconds=1.5;
  int second=-1;
  tt::ai::Scores rank{};
  auto estimate=tt::ai::estimate(f,&rank);
  rank[estimate.family]=-1;
  second=int(std::max_element(rank.begin(),rank.end())-rank.begin());
  total.add(family,estimate,y,second);
  if(base)stock.add(family,estimate,y,second);
  if(family<8)original.add(family,estimate,y,second);
  per[family].add(family,estimate,y,second);
 }
 if(!src.eof()||total.n!=144*NP)return 6;
 puts(test?"Test. MAE order is Drive, Sag, Touch, Sparkle and Cab.":
           "Development. MAE order is Drive, Sag, Touch, Sparkle and Cab.");
 total.print("All");stock.print("Stock");original.print("Original 8");
 for(int i=0;i<NP;i++)per[i].print(patches[i].title);
 return 0;
}
