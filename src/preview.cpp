#include "Panel.h"
#include "Matching.h"
int main(){
 et::Panel panel; et::View v;
 v.db[0]=-13;v.hold[0]=-10.3;v.db[1]=-9;v.hold[1]=-4.8;
 for(int i=0;i<5;i++){
  if(i==4){
   v.profile.loaded=true;v.profile.name="Guitar.wav";v.profile.tenths=150;
   v.profile.target=tt::baseline({});
  }
  v.list=i==1; v.help=i==2; v.hover=i==3?Drive:-1;
  panel.draw(i==3?1440:960,i==3?945:630,v);
  char path[64];snprintf(path,sizeof path,"build/preview%d.png",i);
  plutovg_surface_write_to_png(panel.buffer,path);
 }
}
