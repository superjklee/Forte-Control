#pragma once
typedef struct {
 int key,choice;
 double start;
 int open;
} PanelMenu;

static int menuGesture(PanelMenu *m,int key,int delta,int press,double time){
 if(key&&key!=m->key){
  *m=(PanelMenu){.key=key,.start=time};
 }
 if(!key&&!m->open){m->key=0;return 0;}
 if(!m->open&&time-m->start>=0.65&&
    (key==8||key==4||key==16||key==2)){
  m->open=1;
 }
 if(!m->open)return 0;
 int count=m->key==16?5:m->key==2?3:4;
 if(delta)m->choice=(m->choice+count+(delta>0?1:-1))%count;
 if(!press)return 1;
 m->open=0;
 m->key=0;
 return 2;
}

static const char *menuTitle(int key,int choice){
 static const char *inputs[]={"CLEAR","HPF","PHASE","PAD","LINK"};
 static const char *outputs[]={"CLEAR","MUTE","DIM","MONO"};
 static const char *daw[]={"EXIT","TURN","PRESS"};
 return key==16?inputs[choice]:key==2?daw[choice]:outputs[choice];
}
