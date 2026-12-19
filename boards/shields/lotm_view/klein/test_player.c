#include <assert.h>
#include <stdio.h>
#include "player.h"
int main(void){
    struct player p={0};
    int count[6]={0};
    for(int r=0;r<100;r++) count[idle_scene(r)]++;
    int expected[]=K_IDLE_WEIGHTS;
    for(int i=0;i<5;i++)assert(count[i+1]==expected[i]);
    uint32_t t=UINT32_MAX-1000;
    for(int i=0;i<6;i++){
        assert(play(&p,t,K_HOST,1,0,0)==clips[0].ids[i]);
        assert(play(&p,t+10,K_HOST,1,0,0)==-1);
        t=p.due;
    }
    play(&p,t,K_HOST,1,0,99);assert(p.scene==TOILET);
    play(&p,++t,K_HOST|K_TYPING,1,0,0);assert(p.scene==KL_TYPE);
    play(&p,++t,K_HOST|K_TYPING|(65<<9),1,0,0);assert(p.scene==KL_FAST);
    for(unsigned i=1;i<=4;i++){play(&p,++t,K_HOST|i,1,0,0);assert(p.scene==POET+i-1);}
    play(&p,++t,K_HOST,0,0,0);assert(p.scene==KL_LOST);
    for(int i=0;i<7;i++){play(&p,t,K_HOST|K_USB,1,0,0);assert(p.scene==PARTY);t=p.due;}
    play(&p,t,K_HOST|K_USB|K_ASLEEP,1,0,0);assert(p.scene==KL_SLEEPING);
    assert(play(&p,++t,K_EMBLEM,1,0,0)==-2);
    assert(play(&p,++t,K_EMBLEM,1,0,0)==-1);
    play(&p,++t,K_HOST|K_TYPING,1,1,0);assert(p.due-t>=1500);
    for(int i=0;i<15;i++)for(int j=0;j<clips[i].count;j++){
      assert(clips[i].ids[j]<sizeof(frames)/1224);assert(clips[i].ms[j]>0);
    }
    for(unsigned i=0;i<100000;i++){
        t+=50;
        int f=play(&p,t,(i/17)*917u,i%800!=0,i%10==0,i);
        assert(f>=-2 && f<58);
    }
    puts("PASS");
}
