#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "Panel.h"
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "Select ESP32S3 Dev Module"
#endif

// 메인, 숄더, 그리퍼, 하단. 실제 링크에 맞춰 각도 범위를 좁힐 수 있습니다.
struct Joint {
  uint8_t pin;
  int low, high, home;
  int current = -1, target = -1; // -1 = 아직 PWM을 시작하지 않음
};
// GPIO, 최소, 최대, 기준각. 기준각은 부팅 시 화면에만 표시합니다.
Joint arm[] = {
  { 1,90, 165, 135}, // 메인
  { 2, 10, 165, 110}, // 숄더: 각도를 낮추면 앞으로 뻗음
  {41, 50, 100,  74}, // 그리퍼: 닫기, 열기, 조립 중앙
  {42,  5, 175,  78}  // 하단
};
constexpr int BITS = 14;
constexpr int PERIOD_MS = 30;
constexpr int SORT_PERIOD_MS = 27;
constexpr int SORT_GRIP = 55; // 파랑·빨강 분류 시 닫힘 유지 각도
WebServer web(80);
uint32_t epoch;
uint32_t lastTick;
// 1 초기, 2 파랑, 3 빨강. 위치 피드백 없이 PWM 명령 완료 후 잠시 기다린다.
struct Pose { int angle[4]; int phase; };
constexpr int MAX_STEPS=12; // 사전 복귀 2 + 초기 1 + 분류 6 + 자동 복귀 3
Pose plan[MAX_STEPS];
bool planOverflow=false;
int mode=0, stepIndex=0, countSteps=0, origin[4], distanceMax=0, progress=0;
uint32_t lastContact, arrived;
bool waiting=false;

void addPose(int mainDeg,int shoulder,int grip,int base,int phase) {
  if(countSteps>=MAX_STEPS){planOverflow=true;return;}
  plan[countSteps++]={{mainDeg,shoulder,grip,base},phase};
}

bool pulse(Joint &j, int deg) {
  // 강의 예제와 동일한 50 Hz, 1000~2000 us
  uint32_t us = 1000 + (deg * 1000 + 90) / 180;
  if (!ledcWrite(j.pin, (us * (1UL << BITS) + 10000) / 20000)) return false;
  j.current = deg;
  return true;
}

void hold() {
  mode=0;
  for (auto &j : arm) j.target = j.current;
  ++epoch; // 이전 화면에서 늦게 도착한 명령 무효화
}

bool startPose() {
  distanceMax=progress=0;
  waiting=false;
  for (int i=0;i<4;i++) {
    Joint &j=arm[i];
    int a=plan[stepIndex].angle[i];
    if (a<j.low || a>j.high) return false;
    if (j.current<0) {
      if (!ledcAttach(j.pin,50,BITS)) return false;
      if (!pulse(j,a)) { ledcDetach(j.pin); return false; }
    }
    origin[i]=j.current;
    j.target=a;
    if (abs(a-j.current)>distanceMax) distanceMax=abs(a-j.current);
  }
  return true;
}

void advancePlan() {
  // 같은 구간에서 움직이는 메인과 숄더가 동시에 목표에 도달하도록 보간
  if (progress<distanceMax) {
    ++progress;
    for(int i=0;i<4;i++){
      Joint &j=arm[i];
      int a=origin[i]+(j.target-origin[i])*progress/distanceMax;
      if(a!=j.current && !pulse(j,a)){hold();return;}
    }
    return;
  }
  if(!waiting){waiting=true;arrived=millis();return;}
  int phase=plan[stepIndex].phase;
  if(millis()-arrived < ((phase==5 || phase==9) ? 550U : 350U))return;
  if(++stepIndex>=countSteps){mode=0;++epoch;return;}
  if(!startPose())hold();
}

void tick() {
  if(mode && millis()-lastContact>4000){hold();return;}
  if (millis() - lastTick < (mode>=2 ? SORT_PERIOD_MS : PERIOD_MS)) return;
  lastTick = millis();
  if(mode){advancePlan();return;}
  for (auto &j : arm) {
    if (j.current == j.target) continue;
    if (!pulse(j, j.current + (j.target > j.current ? 1 : -1))) {
      hold();
      Serial.println("PWM write failed");
      return;
    }
  }
}

void statusJson() {
  String json = "{\"id\":" + String(epoch) + ",\"mode\":" + String(mode) +
    ",\"phase\":" + String(mode ? plan[stepIndex].phase : 0) + ",\"axes\":[";
  for (auto &j : arm) {
    if (&j != arm) json += ',';
    json += "[" + String(j.current) + "," + String(j.target) + "," +
            String(j.low) + "," + String(j.high) + "," + String(j.pin) + "," +
            String(j.home) + "]";
  }
  web.sendHeader("Cache-Control","no-store");
  web.send(200,"application/json",json + "]}");
}

int numberArg(const char *key) {
  String s = web.arg(key);
  if (!s.length() || s.length() > 3) return -1;
  for (char c : s) if (c < '0' || c > '9') return -1;
  return s.toInt();
}

void command() {
  if(mode)return web.send(409,"text/plain","busy");
  int index = numberArg("axis"), angle = numberArg("angle");
  if (web.arg("id") != String(epoch)) return web.send(409,"text/plain","refresh");
  if (index < 0 || index >= 4) return web.send(400,"text/plain","axis");
  Joint &j = arm[index];
  if (angle < j.low || angle > j.high) return web.send(400,"text/plain","range");
  if (j.current < 0) {
    // 피드백이 없으므로 첫 명령만큼은 사용자가 지정한 위치로 바로 이동
    if (web.arg("start") != "1") return web.send(409,"text/plain","start");
    if (!ledcAttach(j.pin,50,BITS)) return web.send(500,"text/plain","attach");
    if (!pulse(j,angle)) {
      ledcDetach(j.pin);
      return web.send(500,"text/plain","PWM");
    }
  }
  j.target = angle;
  statusJson();
}

void runPlan(){
  int choice=numberArg("mode");
  if(choice<1 || choice>3)return web.send(400,"text/plain","mode");
  if(mode || web.arg("id")!=String(epoch))return web.send(409,"text/plain","busy");
  for(auto &j:arm){
    if(j.current!=j.target)return web.send(409,"text/plain","moving");
    if(j.current<0 && web.arg("start")!="1")return web.send(409,"text/plain","start");
  }
  countSteps=stepIndex=0;
  planOverflow=false;
  int base=arm[3].current;
  if(base>=0 && base!=78){
    int grip=arm[2].current<0?100:arm[2].current;
    addPose(90,110,grip,base,1); // 올리고
    addPose(90,110,grip,78,2);   // 중앙으로 회전
  }
  addPose(135,110,100,78,3);
  if(choice!=1){
    int dest=choice==2?175:5;
    addPose(160,10,100,78,4);
    addPose(160,10,SORT_GRIP,78,5); // 내린 뒤 닫기
    addPose(90,110,SORT_GRIP,78,6);
    addPose(90,110,SORT_GRIP,dest,7);
    addPose(165,10,SORT_GRIP,dest,8);
    addPose(165,10,100,dest,9); // 내린 뒤 열기
    addPose(90,110,100,dest,1); // 하단 고정, 빈 그리퍼 들어 올리기
    addPose(90,110,100,78,2);   // 중앙 회전
    addPose(135,110,100,78,3);  // 초기 자세
  }
  if(planOverflow)return web.send(500,"text/plain","plan overflow");
  mode=choice;
  ++epoch;
  lastContact=millis();
  if(!startPose()){hold();return web.send(500,"text/plain","PWM");}
  statusJson();
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);
  epoch = esp_random();
  char name[32];
  uint64_t mac = ESP.getEfuseMac();
  snprintf(name,sizeof(name),"ESP32S3-ARM-%04X%08lX",unsigned(mac >> 32),(unsigned long)mac);
  IPAddress ip(192,168,4,1);
  if (!WiFi.softAPConfig(ip,ip,IPAddress(255,255,255,0)) ||
      !WiFi.softAP(name,"CHANGE_ME_123",1+5*(mac%3),false,1)) {
    Serial.println("AP failed");
    return;
  }
  web.on("/",HTTP_GET,[]{
    web.sendHeader("Cache-Control","no-store");
    web.send_P(200,"text/html; charset=utf-8",PANEL);
  });
  web.on("/state",HTTP_GET,[]{lastContact=millis();statusJson();});
  web.on("/run",HTTP_POST,runPlan);
  web.on("/move",HTTP_POST,command);
  web.on("/hold",HTTP_POST,[]{hold(); statusJson();});
  web.begin();
  Serial.printf("Wi-Fi: %s\nOpen http://192.168.4.1\n",name);
}

void loop() {
  static bool connected = false;
  bool now = WiFi.softAPgetStationNum() > 0;
  if (connected && !now) hold();
  connected = now;
  web.handleClient();
  tick();
  delay(1);
}
