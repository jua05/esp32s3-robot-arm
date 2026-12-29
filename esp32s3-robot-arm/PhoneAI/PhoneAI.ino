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
WebServer server(80);
String ssid;

#include "Viewer.h"
#include "Bundle.h"

// Send directly from mapped flash in bounded writes, no multi-MB RAM buffer.
void asset(const char *mime, const unsigned char *data, size_t length) {
  server.sendHeader("Content-Encoding","gzip");
  server.sendHeader("Cache-Control","no-store");
  server.setContentLength(length);
  server.send(200,mime,"");
  NetworkClient socket=server.client();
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
 const size_t length=copyUsbFrame();
 if(!length) {
  server.send(503,"text/plain; charset=utf-8",usbCameraMessage());
  return;
 }
 server.sendHeader("Cache-Control","no-store");
 server.setContentLength(length);
 server.send(200,"image/jpeg","");
 // previewTx is used only by this synchronous WebServer handler.
 // The USB callback can continue updating preview while the response is sent.
 NetworkClient client=server.client();
 size_t sent=0;
 uint32_t lastProgress=millis();
 while(sent<length&&client.connected()&&(uint32_t)(millis()-lastProgress)<2000) {
  const size_t chunk=(length-sent>1460)?1460:length-sent;
  const size_t n=client.write(previewTx+sent,chunk);
  if(n){sent+=n;lastProgress=millis();}else delay(1);
 }
 if(sent!=length)client.stop();
}
void reportPrediction(){
  const char *classes[]={"파랑","빨강","빈거"};
  String c=server.arg("class"), p=server.arg("score");
  if(c.length()!=1 || c[0]<'1'||c[0]>'3'|| !p.length() || p.length()>4)
    return server.send(400,"text/plain","invalid");
  for(char ch:p) if(ch<'0'||ch>'9') return server.send(400,"text/plain","invalid");
  int score=p.toInt();
  if(score>1000 || !usbFrameReady()) return server.send(409,"text/plain","frame");
  Serial.printf("[AI] Class %c | %s | %.1f%%\n",c[0],classes[c[0]-'1'],score/10.0);
  server.send(200,"text/plain","ok");
}
void setup() {
 Serial.begin(115200); delay(300);
 Serial.printf("PhoneAI / TensorFlow.js / ESP32 core %s\n",ESP_ARDUINO_VERSION_STR);
 Serial.printf("Flash=%lu bytes, PSRAM=%lu bytes\n",(unsigned long)ESP.getFlashChipSize(),(unsigned long)ESP.getPsramSize());
 WiFi.mode(WIFI_AP);
 WiFi.setSleep(false);
 if(!WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0))){Serial.println("Wi-Fi AP IP configuration failed");return;}
 char name[40];
 snprintf(name,sizeof(name),"ESP32S3-AI-%06lX",(unsigned long)((ESP.getEfuseMac()>>24)&0xFFFFFF));
 ssid=name;
 if(!WiFi.softAP(ssid.c_str(),AP_PASSWORD,1,false,2)){Serial.println("Wi-Fi AP start failed");return;}
 server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",PAGE);});
 server.on("/tf.min.js",HTTP_GET,[]{asset("application/javascript",tfjsData,sizeof(tfjsData)-1);});
 server.on("/model.json",HTTP_GET,[]{asset("application/json",topologyData,sizeof(topologyData)-1);});
 server.on("/weights.bin",HTTP_GET,[]{asset("application/octet-stream",paramsData,sizeof(paramsData)-1);});
 server.on("/jpg",HTTP_GET,sendJpeg); server.on("/prediction",HTTP_POST,reportPrediction);
 server.onNotFound([]{server.send(404,"text/plain","Not found");});
 server.begin();
 Serial.printf("Wi-Fi: %s\nPassword: %s\nOpen http://192.168.4.1\n",ssid.c_str(),AP_PASSWORD);
 if(!requestUsbCamera())Serial.println("USB camera initialization task could not start.");
}
void loop() {
 server.handleClient();
 static uint32_t last=0;
 if(!usbFrameReady() && millis()-last>=3000){
  last=millis();
  Serial.printf("USB descriptors=%lu connected=%d JPEG=%lu rejected=%lu: %s\n",(unsigned long)usbDescriptorReads,(int)usbConnected,(unsigned long)usbFrames,(unsigned long)usbRejectedFrames,usbCameraMessage().c_str());
 }
 delay(1);
}
