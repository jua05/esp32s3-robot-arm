#pragma once
#include <Arduino.h>
#include "usb/usb_host.h"
#include "usb/uvc_host.h"
#include "esp_intr_alloc.h"
#include "esp_heap_caps.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
// Camera implementation adapted from the user-verified ConveyorS3 v8.1 USBfix.
// USB UVC MJPEG; no DVP camera driver initialized.
constexpr size_t PREVIEW_CAP=256*1024;
constexpr unsigned CAMERA_REQUEST_WIDTH=0,CAMERA_REQUEST_HEIGHT=0;
constexpr unsigned CAMERA_MAX_WIDTH=1280,CAMERA_MAX_HEIGHT=720,CAMERA_FPS=15,CAMERA_TIMEOUT_MS=3000;
uint8_t *preview=nullptr,*previewTx=nullptr;
SemaphoreHandle_t frameMutex=nullptr;
size_t previewLen=0;
uint32_t previewAt=0;
uint16_t previewWidth=0,previewHeight=0;
volatile bool usbConnected=false;
volatile uint32_t usbFrames=0,usbRejectedFrames=0;

struct UsbCameraEvent {int type;uint8_t address,index;size_t modeCount;uvc_host_stream_hdl_t disconnectedHandle;};
QueueHandle_t usbEventQueue=nullptr;
uvc_host_stream_hdl_t uvcStream=nullptr;
volatile esp_err_t usbLastError=ESP_OK;
volatile bool usbPresent=false;
volatile uint32_t usbQueueDrops=0;
volatile uint32_t usbDescriptorReads=0;
volatile uint16_t usbLastVid=0,usbLastPid=0;
bool usbHostReady=false;
uint32_t usbInitAt=0,usbLastDescriptorLog=0;

constexpr size_t USB_BUFFER_BYTES=PREVIEW_CAP;
bool jpegDimensionsMatch(const uint8_t *data,size_t length,uint16_t expectedW,uint16_t expectedH){
 if(length<4||data[0]!=0xff||data[1]!=0xd8)return false;
 size_t p=2;
 while(p+3<length){
  if(data[p++]!=0xff)return false;while(p<length&&data[p]==0xff)p++;
  if(p>=length)return false;uint8_t marker=data[p++];
  if(marker==0xd9||marker==0xda)return false;
  if(marker==0x01||(marker>=0xd0&&marker<=0xd7))continue;
  if(p+2>length)return false;size_t n=(size_t(data[p])<<8)|data[p+1];
  if(n<2||n>length-p)return false;
  if(marker==0xc0||marker==0xc1||marker==0xc2){if(n<8)return false;unsigned h=(unsigned(data[p+3])<<8)|data[p+4],w=(unsigned(data[p+5])<<8)|data[p+6];return w==expectedW&&h==expectedH&&w>0&&h>0&&w<=CAMERA_MAX_WIDTH&&h<=CAMERA_MAX_HEIGHT;}
  p+=n;
 }
 return false;
}
uint32_t chooseFrameInterval(const uvc_host_frame_info_t &mode){
 const uint32_t target=10000000UL/CAMERA_FPS;
 if(mode.interval_type){
  uint32_t chosen=0,slowest=0;
  unsigned count=mode.interval_type<CONFIG_UVC_INTERVAL_ARRAY_SIZE?mode.interval_type:CONFIG_UVC_INTERVAL_ARRAY_SIZE;
  for(unsigned i=0;i<count;i++){uint32_t v=mode.interval[i];if(v>slowest)slowest=v;if(v>=target&&(!chosen||v<chosen))chosen=v;}
  return chosen?chosen:slowest;
 }
 if(mode.interval_min&&mode.interval_max>=mode.interval_min){
  uint32_t value=target;if(value<mode.interval_min)value=mode.interval_min;if(value>mode.interval_max)value=mode.interval_max;
  if(mode.interval_step){uint32_t offset=value-mode.interval_min;value=mode.interval_min+((offset+mode.interval_step-1)/mode.interval_step)*mode.interval_step;if(value>mode.interval_max)value=mode.interval_max;}
  return value;
 }
 return mode.default_interval;
}
bool logUsbDescriptor(const usb_device_desc_t *desc,uint8_t *configuration){
 // Non-blocking: no printing or USB transfers from the enumeration callback.
 if(configuration)*configuration=1; // Same first-configuration policy as the host default.
 if(desc){usbLastVid=desc->idVendor;usbLastPid=desc->idProduct;usbDescriptorReads++;}
 return true;
}
void usbHostEvents(void*){
 for(;;){uint32_t flags=0;esp_err_t e=usb_host_lib_handle_events(portMAX_DELAY,&flags);if(e!=ESP_OK&&e!=ESP_ERR_TIMEOUT)Serial.printf("USB daemon: %s\n",esp_err_to_name(e));if(flags&USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS)usb_host_device_free_all();}
}
void uvcDriverEvent(const uvc_host_driver_event_data_t *event,void*){
 if(!event||event->type!=UVC_HOST_DRIVER_EVENT_DEVICE_CONNECTED)return;
 UsbCameraEvent e={};e.type=1;e.address=event->device_connected.dev_addr;e.index=event->device_connected.uvc_stream_index;e.modeCount=event->device_connected.frame_info_num;
 if(xQueueSend(usbEventQueue,&e,0)!=pdTRUE)usbQueueDrops++;
}
void uvcStreamEvent(const uvc_host_stream_event_data_t *event,void*){
 if(!event)return;
 if(event->type==UVC_HOST_DEVICE_DISCONNECTED){usbConnected=false;usbPresent=false;UsbCameraEvent e={};e.type=2;e.disconnectedHandle=event->device_disconnected.stream_hdl;if(xQueueSend(usbEventQueue,&e,0)!=pdTRUE)usbQueueDrops++;}
 else if(event->type==UVC_HOST_TRANSFER_ERROR){usbLastError=event->transfer_error.error;usbRejectedFrames++;}
 else if(event->type==UVC_HOST_FRAME_BUFFER_OVERFLOW||event->type==UVC_HOST_FRAME_BUFFER_UNDERFLOW)usbRejectedFrames++;
}
bool usbCameraFrame(const uvc_host_frame_t *frame,void*){
 if(!frame||frame->vs_format.format!=UVC_VS_FORMAT_MJPEG||!frame->vs_format.h_res||!frame->vs_format.v_res||frame->vs_format.h_res>CAMERA_MAX_WIDTH||frame->vs_format.v_res>CAMERA_MAX_HEIGHT||frame->data_len>PREVIEW_CAP||!jpegDimensionsMatch(frame->data,frame->data_len,frame->vs_format.h_res,frame->vs_format.v_res)){usbRejectedFrames++;return true;}
 if(xSemaphoreTake(frameMutex,0)!=pdTRUE)return true;
 memcpy(preview,frame->data,frame->data_len);previewLen=frame->data_len;previewWidth=frame->vs_format.h_res;previewHeight=frame->vs_format.v_res;previewAt=millis();usbFrames++;
 xSemaphoreGive(frameMutex);return true; // driver can reuse frame immediately
}
void usbCameraWorker(void*){
 UsbCameraEvent event;
 for(;;){
  if(xQueueReceive(usbEventQueue,&event,portMAX_DELAY)!=pdTRUE)continue;
  if(event.type==2){if(uvcStream==event.disconnectedHandle){esp_err_t closed=uvc_host_stream_close(uvcStream);if(closed==ESP_OK)uvcStream=nullptr;else usbLastError=closed;}continue;}
  if(uvcStream)continue;
  usbPresent=true;usbLastError=ESP_OK;
  if(!event.modeCount||event.modeCount>256){usbLastError=ESP_ERR_NOT_SUPPORTED;continue;}
  size_t count=event.modeCount;uvc_host_frame_info_t *modes=(uvc_host_frame_info_t*)calloc(count,sizeof(uvc_host_frame_info_t));
  if(!modes){usbLastError=ESP_ERR_NO_MEM;continue;}
  esp_err_t e=uvc_host_get_frame_list(event.address,event.index,(uvc_host_frame_info_t (*)[])modes,&count);
  int selected=-1;uint32_t area=UINT32_MAX,interval=0;
  if(e==ESP_OK){for(size_t i=0;i<count;i++){
   Serial.printf("UVC mode %u format=%d %ux%u defaultInterval=%u\n",unsigned(i),int(modes[i].format),modes[i].h_res,modes[i].v_res,unsigned(modes[i].default_interval));
   auto &m=modes[i];if(m.format!=UVC_VS_FORMAT_MJPEG||!m.h_res||!m.v_res||m.h_res>CAMERA_MAX_WIDTH||m.v_res>CAMERA_MAX_HEIGHT)continue;
   if(CAMERA_REQUEST_WIDTH&&(m.h_res!=CAMERA_REQUEST_WIDTH||m.v_res!=CAMERA_REQUEST_HEIGHT))continue;
   uint32_t pixels=m.h_res*m.v_res;if(pixels<area){selected=int(i);area=pixels;interval=chooseFrameInterval(m);}
  }}
  if(e!=ESP_OK||selected<0){free(modes);usbLastError=e==ESP_OK?ESP_ERR_NOT_SUPPORTED:e;Serial.println("No supported MJPEG mode");continue;}
  uvc_host_stream_config_t c={};c.event_cb=uvcStreamEvent;c.frame_cb=usbCameraFrame;c.usb.dev_addr=event.address;c.usb.uvc_stream_index=event.index;
  c.vs_format.h_res=modes[selected].h_res;c.vs_format.v_res=modes[selected].v_res;c.vs_format.format=UVC_VS_FORMAT_MJPEG;c.vs_format.fps=interval?10000000.0f/interval:0;
  c.advanced.number_of_frame_buffers=3;c.advanced.frame_size=PREVIEW_CAP;c.advanced.frame_heap_caps=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;c.advanced.number_of_urbs=3;
  free(modes);
  Serial.printf("UVC select %ux%u %.2f fps\n",c.vs_format.h_res,c.vs_format.v_res,c.vs_format.fps);
  e=uvc_host_stream_open(&c,pdMS_TO_TICKS(5000),&uvcStream);
  if(e==ESP_OK)e=uvc_host_stream_start(uvcStream);
  if(e!=ESP_OK){usbLastError=e;usbConnected=false;if(uvcStream){uvc_host_stream_close(uvcStream);uvcStream=nullptr;}Serial.printf("UVC start error: %s\n",esp_err_to_name(e));continue;}
  usbConnected=true;usbLastError=ESP_OK;Serial.println("UVC STREAM RUNNING");
 }
}
bool initUsbHost(){
 if(!psramFound()||!preview||!previewTx||!frameMutex){usbLastError=ESP_ERR_NO_MEM;return false;}
 usbEventQueue=xQueueCreate(6,sizeof(UsbCameraEvent));if(!usbEventQueue){usbLastError=ESP_ERR_NO_MEM;return false;}
 usb_host_config_t host={};host.intr_flags=ESP_INTR_FLAG_LEVEL1;
 // SDK 3.3.12 defaults to PERIODIC_OUT (only 128-byte IN MPS).
 // Use the S3 IN-biased layout: 200 FIFO words total, IN MPS up to 600 bytes.
 host.fifo_settings_custom.rx_fifo_lines=152;host.fifo_settings_custom.nptx_fifo_lines=16;host.fifo_settings_custom.ptx_fifo_lines=32;
 host.enum_filter_cb=logUsbDescriptor;
 Serial.println("USB FIFO: RX=152 NPTX=16 PTX=32 words; IN MPS limit=600 bytes");
 esp_err_t e=usb_host_install(&host);Serial.printf("USB HOST install: %s\n",esp_err_to_name(e));if(e!=ESP_OK){usbLastError=e;return false;}usbHostReady=true;usbInitAt=millis();
 if(xTaskCreatePinnedToCore(usbHostEvents,"usb-daemon",4096,nullptr,5,nullptr,0)!=pdPASS){usbLastError=ESP_ERR_NO_MEM;return false;}
 if(xTaskCreatePinnedToCore(usbCameraWorker,"usb-camera",6144,nullptr,3,nullptr,1)!=pdPASS){usbLastError=ESP_ERR_NO_MEM;return false;}
 uvc_host_driver_config_t driver={};driver.driver_task_stack_size=6144;driver.driver_task_priority=5;driver.xCoreID=0;driver.create_background_task=true;driver.event_cb=uvcDriverEvent;
 e=uvc_host_install(&driver);usbLastError=e;Serial.printf("Official UVC driver: %s\n",esp_err_to_name(e));return e==ESP_OK;
}

volatile bool usbInitDone=false,usbInitSuccess=false;
bool cameraAttempted=false;
void cameraStartWorker(void*){
 preview=(uint8_t*)heap_caps_malloc(PREVIEW_CAP,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 previewTx=(uint8_t*)heap_caps_malloc(PREVIEW_CAP,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 frameMutex=xSemaphoreCreateMutex();
 bool ok=initUsbHost();
 usbInitSuccess=ok;usbInitDone=true;
 Serial.printf("USB camera initialization: %s / %s\n",ok?"OK":"FAILED",esp_err_to_name(usbLastError));
 vTaskDelete(nullptr);
}
bool requestUsbCamera(){
 if(cameraAttempted)return !usbInitDone||usbInitSuccess;
 cameraAttempted=true;
 if(xTaskCreatePinnedToCore(cameraStartWorker,"camera-start",6144,nullptr,2,nullptr,1)!=pdPASS){
  usbLastError=ESP_ERR_NO_MEM;usbInitDone=true;usbInitSuccess=false;return false;
 }
 return true;
}
bool usbFrameReady(){
 if(!usbConnected||!frameMutex)return false;
 bool ready=false;
 if(xSemaphoreTake(frameMutex,pdMS_TO_TICKS(15))==pdTRUE){ready=previewLen>0&&(uint32_t)(millis()-previewAt)<CAMERA_TIMEOUT_MS;xSemaphoreGive(frameMutex);}
 return ready;
}
String usbCameraMessage(){
 if(!cameraAttempted)return "USB 카메라 시작 버튼을 누르세요";
 if(!usbInitDone)return "USB 카메라 초기화 중";
 if(!usbInitSuccess)return "USB 초기화 실패: "+String(esp_err_to_name(usbLastError))+" · 재부팅 후 다시 시도";
 if(usbLastError!=ESP_OK)return "USB 카메라 오류: "+String(esp_err_to_name(usbLastError));
 if(!usbDescriptorReads)return "USB 장치 대기 · OTG 데이터 연결과 모듈 정격 전원 확인";
 if(!usbPresent)return "USB 장치 인식됨 · UVC 카메라 확인 중";
 if(!usbConnected)return "UVC 카메라 영상 시작 대기";
 if(!usbFrameReady())return "UVC 연결됨 · 영상 프레임 대기";
 return "USB 카메라 영상 수신 중";
}
size_t copyUsbFrame(uint32_t &frameId,uint32_t &captured){
 if(!usbConnected||!frameMutex||!previewTx)return 0;
 size_t n=0;
 if(xSemaphoreTake(frameMutex,pdMS_TO_TICKS(20))==pdTRUE){
  if(previewLen&&(uint32_t)(millis()-previewAt)<CAMERA_TIMEOUT_MS){frameId=usbFrames;captured=previewAt;n=previewLen;memcpy(previewTx,preview,n);}
  xSemaphoreGive(frameMutex);
 }
 return n;
}
