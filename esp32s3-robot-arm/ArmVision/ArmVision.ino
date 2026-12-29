// 2학년 ESP32-S3 N16R8 + UVC 카메라 휴대폰 Wi-Fi 미리보기
// 정상 동작 확인된 robotarm-s3-usb-gripper-90-120의 usb_camera.h를 그대로 사용합니다.
// esp32 by Espressif Systems 4.0.0 / Flash 16MB / OPI PSRAM.
// 카메라: native USB D-=GPIO19, D+=GPIO20 / 업로드·시리얼: 별도 USB-UART.
#include <Arduino.h>
#include <esp_arduino_version.h>
#if ESP_ARDUINO_VERSION != ESP_ARDUINO_VERSION_VAL(4, 0, 0)
#error "Use esp32 by Espressif Systems 4.0.0. Use the ESP32-S3 START environment."
#endif
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "Select ESP32S3 Dev Module."
#endif
#if ARDUINO_USB_CDC_ON_BOOT
#error "Set USB CDC On Boot to Disabled; use USB-UART for upload and serial."
#endif
#ifndef BOARD_HAS_PSRAM
#error "ESP32-S3 N16R8 requires PSRAM: OPI PSRAM."
#endif
#include <WiFi.h>
#include <WebServer.h>
#include "usb_camera.h"

const char* AP_PASSWORD="CHANGE_ME_123";
#include "Panel.h"
#include "Bundle.h"
#include "Detection.h"
Detection gate;
bool automatic=false;
uint32_t servedFrame=0,capturedAt=0,seenFrame=0,lastInference=0;
int speedMs=22;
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
  automatic=false;gate.reset();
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
  if(((mode || automatic) && millis()-lastContact>4000) || (automatic && millis()-lastInference>4000)){hold();return;}
  if (millis() - lastTick < (mode>=2 ? speedMs : PERIOD_MS)) return;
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
  json+="],\"auto\":"+String(automatic?1:0)+",\"empty\":"+String(gate.needEmpty?1:0);
  json+=",\"candidate\":"+String(gate.candidate)+",\"elapsed\":"+String(gate.elapsed());
  json+=",\"speed\":"+String(speedMs)+",\"limit\":"+String(gate.limit)+",\"dwell\":"+String(gate.dwell);
  web.sendHeader("Cache-Control","no-store");
  web.send(200,"application/json",json + "}");
}

int numberArg(const char *key) {
  String s = web.arg(key);
  if (!s.length() || s.length() > 4) return -1;
  for (char c : s) if (c < '0' || c > '9') return -1;
  return s.toInt();
}

void command() {
  if(mode || automatic)return web.send(409,"text/plain","busy");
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

void beginPlan(int choice){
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
  gate.clear();
  mode=choice;
  ++epoch;
  lastContact=millis();
  if(!startPose()){hold();return web.send(500,"text/plain","PWM");}
  statusJson();
}

void runPlan(){
  int choice=numberArg("mode");
  if(choice<1 || choice>3)return web.send(400,"text/plain","mode");
  if(automatic || mode || web.arg("id")!=String(epoch))return web.send(409,"text/plain","busy");
  for(auto &j:arm){
    if(j.current!=j.target)return web.send(409,"text/plain","moving");
    if(j.current<0 && web.arg("start")!="1")return web.send(409,"text/plain","start");
  }
  beginPlan(choice);
}
// Send directly from mapped flash in bounded writes, no multi-MB RAM buffer.
void asset(const char *mime, const unsigned char *data, size_t length) {
  web.sendHeader("Content-Encoding","gzip");
  web.sendHeader("Cache-Control","no-store");
  web.setContentLength(length);
  web.send(200,mime,"");
  NetworkClient socket=web.client();
  size_t sent=0;
  uint32_t last=millis();
  while(sent<length && socket.connected() && millis()-last<7000){
    size_t n=socket.write(data+sent,min((size_t)4096,length-sent));
    if(n){sent+=n;last=millis();}
    else delay(1);
  }
  if(sent!=length)socket.stop();
}

void sendJpeg() {
 const size_t length=copyUsbFrame(servedFrame,capturedAt);
 if(!length) {
  web.send(503,"text/plain; charset=utf-8",usbCameraMessage());
  return;
 }
 web.sendHeader("Cache-Control","no-store");
 web.sendHeader("X-Frame",String(servedFrame));
 web.setContentLength(length);
 web.send(200,"image/jpeg","");
 // previewTx is used only by this synchronous WebServer handler.
 // The USB callback can continue updating preview while the response is sent.
 NetworkClient client=web.client();
 size_t sent=0;
 uint32_t lastProgress=millis();
 while(sent<length&&client.connected()&&(uint32_t)(millis()-lastProgress)<2000) {
  const size_t chunk=(length-sent>1460)?1460:length-sent;
  const size_t n=client.write(previewTx+sent,chunk);
  tick();
  if(n){sent+=n;lastProgress=millis();}else delay(1);
 }
 if(sent!=length)client.stop();
}
#include "Controls.h"
void setup() {
 Serial.begin(115200); delay(300);
 Serial.printf("ArmVision / TensorFlow.js / ESP32 core %s\n",ESP_ARDUINO_VERSION_STR);
 Serial.printf("Flash=%lu bytes, PSRAM=%lu bytes\n",(unsigned long)ESP.getFlashChipSize(),(unsigned long)ESP.getPsramSize());
 WiFi.mode(WIFI_AP);
 WiFi.setSleep(false);
 if(!WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0))){Serial.println("Wi-Fi AP IP configuration failed");return;}
 char name[40];
 snprintf(name,sizeof(name),"ESP32S3-SORT-%06lX",(unsigned long)((ESP.getEfuseMac()>>24)&0xFFFFFF));
 epoch=esp_random(); String ssid=name;
 if(!WiFi.softAP(ssid.c_str(),AP_PASSWORD,1,false,1)){Serial.println("Wi-Fi AP start failed");return;}
 web.on("/",HTTP_GET,[]{hold();web.sendHeader("Cache-Control","no-store");web.send_P(200,"text/html; charset=utf-8",PANEL);});
 web.on("/tf.min.js",HTTP_GET,[]{asset("application/javascript",tfjsData,sizeof(tfjsData)-1);});
 web.on("/model.json",HTTP_GET,[]{asset("application/json",topologyData,sizeof(topologyData)-1);});
 web.on("/weights.bin",HTTP_GET,[]{asset("application/octet-stream",paramsData,sizeof(paramsData)-1);});
 web.on("/jpg",HTTP_GET,sendJpeg); web.on("/prediction",HTTP_POST,reportPrediction);
  web.on("/state",HTTP_GET,[]{lastContact=millis();statusJson();});
  web.on("/run",HTTP_POST,runPlan);
  web.on("/move",HTTP_POST,command);
  web.on("/hold",HTTP_POST,[]{hold(); statusJson();});
  web.on("/auto",HTTP_POST,armAuto);
  web.on("/settings",HTTP_POST,settings);
 web.onNotFound([]{web.send(404,"text/plain","Not found");});
 web.begin();
 Serial.printf("Wi-Fi: %s\nPassword: %s\nOpen http://192.168.4.1\n",ssid.c_str(),AP_PASSWORD);
 if(!requestUsbCamera())Serial.println("USB camera initialization task could not start.");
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
