#pragma once
// Class 1 = 파랑, 2 = 빨강, 3 = 빈거. 타이밍은 카메라의 프레임 수신 시각 기준.
struct Detection {
  int limit=85, dwell=2000, candidate=0, samples=0;
  bool needEmpty=false;
  uint32_t first=0, last=0;
  void clear(){ candidate=0; samples=0; first=last=0; }
  void reset(){ clear(); needEmpty=false; }
  uint32_t elapsed() const { return last-first; }
  int observe(int cls,int score,uint32_t at){
    if((needEmpty && (cls!=3 || score<750)) ||
       (!needEmpty && (cls==3 || score<limit*10))){
      clear();return 0;
    }
    if(candidate!=cls || at-last>1100){
      clear();candidate=cls;first=at;
    }
    last=at; ++samples;
    if(needEmpty){
      if(elapsed()>=1200 && samples>=3)reset();
      return 0;
    }
    if(elapsed()<(uint32_t)dwell || samples<4)return 0;
    clear();needEmpty=true;
    return cls==1?2:3; // 기존 분류 계획 번호
  }
};
