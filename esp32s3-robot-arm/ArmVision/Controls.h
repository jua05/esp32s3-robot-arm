#pragma once
bool idleControl(){
  if(mode || automatic || web.arg("id")!=String(epoch))return false;
  for(auto &j:arm)if(j.current!=j.target)return false;
  return true;
}
void settings(){
  if(!idleControl())return web.send(409,"text/plain","busy");
  int speed=numberArg("speed"),limit=numberArg("limit"),dwell=numberArg("dwell");
  if((speed!=27 && speed!=22 && speed!=20) || limit<70 || limit>99 ||
     dwell<1000 || dwell>5000)return web.send(400,"text/plain","invalid settings");
  speedMs=speed;gate.limit=limit;gate.dwell=dwell;
  statusJson();
}
void armAuto(){
  if(!idleControl() || !usbFrameReady() || !seenFrame || millis()-lastInference>1800)
    return web.send(409,"text/plain","no live prediction");
  gate.reset();
  automatic=true;
  ++epoch;
  lastContact=millis();
  statusJson();
}
void reportPrediction(){
  const int cls=numberArg("class"),score=numberArg("score");
  if(cls<1 || cls>3 || score<0 || score>1000)return web.send(400,"text/plain","invalid");
  if(web.arg("id")!=String(epoch) || web.arg("frame")!=String(servedFrame) ||
     servedFrame==seenFrame || millis()-capturedAt>1200 || !usbFrameReady())
    return web.send(409,"text/plain","stale");
  seenFrame=servedFrame;
  lastInference=millis();
  const char *labels[]={"파랑","빨강","빈거"};
  Serial.printf("[AI] %s %.1f%%\n",labels[cls-1],score/10.0);
  if(automatic && !mode){
    const int choice=gate.observe(cls,score,capturedAt);
    if(choice){beginPlan(choice);return;}
  }
  statusJson();
}
