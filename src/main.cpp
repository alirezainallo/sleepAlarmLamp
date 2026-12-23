#define ARDUINOJSON_USE_LONG_LONG 1
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>
#include <sys/time.h>
#include <coredecls.h>
#include <lwip/dns.h>
#include <lwip/ip_addr.h>
#include "panel.h"
#include <Updater.h>
#include "ota_secret.h"
constexpr uint8_t PIN=2;
constexpr char VERSION[]="0.4.2";
ESP8266WebServer server(80);
DynamicJsonDocument cfg(4608);
bool fsReady=false, running=false;
uint32_t started=0;
int active=-1;
uint32_t retryAt=0;
String apName;
constexpr bool DEFAULT_ACTIVE_HIGH=true;
bool activeHigh(){return cfg["activeHigh"] | DEFAULT_ACTIVE_HIGH;}
bool manualOn=false, alarmWasOn=false;
int lastDuty=-1, lightPercent=0;
void light(int p){
  p=constrain(p,0,100); lightPercent=p;
  int duty=p*1023/100; if(!activeHigh())duty=1023-duty;
  if(duty==lastDuty)return;
  if(duty==0||duty==1023){analogWrite(PIN,0);digitalWrite(PIN,duty?HIGH:LOW);}
  else analogWrite(PIN,duty);
  lastDuty=duty;
}
bool validTime(){return time(nullptr)>1700000000;}
bool save(){if(!fsReady)return false; File f=LittleFS.open("/config.tmp","w"); if(!f)return false; size_t n=serializeJson(cfg,f); f.close(); if(!n)return false; return LittleFS.rename("/config.tmp","/config.json");}
void reply(int code,const String &s){server.send(code,"application/json",s);}
void error(int code,const char* msg){DynamicJsonDocument d(256);d["error"]=msg;String s;serializeJson(d,s);reply(code,s);}
void sendDoc(JsonDocument &d){String s;serializeJson(d,s);reply(200,s);}
bool body(JsonDocument &d){if(deserializeJson(d,server.arg("plain"))||!d.is<JsonObject>()){error(400,"Invalid JSON");return false;}return true;}
// SDK SNTP runs asynchronously; no waiting for DNS or time in loop.
constexpr uint32_t NTP_RETRY_MS=60000UL;
uint32_t ntpAttempt=0, ntpSuccessMs=0;
int64_t lastNtpSync=0;
bool ntpPending=false, ntpRequested=true, wasConnected=false;
volatile bool ntpReceived=false;
uint32_t syncMinutes(){return cfg["ntpIntervalMinutes"]|30U;}
void ntp(){ntpRequested=true;}
bool manualDns(){return cfg["dnsMode"].as<String>()=="manual";}
bool validDns(const String& text){IPAddress ip;return ip.fromString(text)&&ip!=IPAddress(0,0,0,0)&&ip!=IPAddress(255,255,255,255);}
// Apply after DHCP has supplied the station address. Reapply on lease changes.
void serviceDns(){
  if(WiFi.status()!=WL_CONNECTED||!manualDns())return;
  for(uint8_t i=0;i<2;i++){
    ip_addr_t address;
    String text=cfg[i==0?"dns1":"dns2"].as<String>();
    if(ipaddr_aton(text.c_str(),&address)&&!ip_addr_cmp(dns_getserver(i),&address)){
      dns_setserver(i,&address);ntpRequested=true;
    }
  }
}
bool wifiRestart=false;
void serviceNtp(){
  const uint32_t now=millis();
  const bool connected=WiFi.status()==WL_CONNECTED;
  if(ntpReceived){ntpReceived=false;lastNtpSync=(int64_t)time(nullptr);ntpSuccessMs=now;ntpPending=false;}
  if(!connected){wasConnected=false;ntpPending=false;return;}
  if(!wasConnected){wasConnected=true;ntpRequested=true;}
  const bool due=ntpPending ? now-ntpAttempt>=NTP_RETRY_MS :
      (!lastNtpSync || now-ntpSuccessMs>=syncMinutes()*60000UL);
  if(ntpRequested||due){
    ntpRequested=false;ntpPending=true;ntpAttempt=now;
    configTime(0,0,cfg["ntp"].as<const char*>());
  }
}
void connectWifi(){wasConnected=false;ntpPending=false;ntpRequested=true;WiFi.disconnect(false);WiFi.mode(WIFI_AP_STA);WiFi.softAP(apName.c_str(),"sleepalarm123");String ssid=cfg["ssid"].as<String>();if(ssid.length())WiFi.begin(ssid.c_str(),cfg["password"].as<const char*>());retryAt=millis();}
void stop(){if(!running)return;running=false;active=-1;manualOn=alarmWasOn;light(manualOn?100:0);}

// Firmware only: never write the LittleFS partition.
static bool otaWriting=false, otaReady=false, otaReboot=false;
static size_t otaExpected=0, otaWritten=0;
static uint32_t otaRebootAt=0;
static String otaError;
uint32_t otaSpace(){uint32_t n=ESP.getFreeSketchSpace();return n>4096 ? (n-4096)&0xFFFFF000UL : 0;}
bool otaAuthorized(){return server.header("X-OTA-Key")==OTA_KEY;}
void otaCancel(){if(otaWriting){Update.end(false);otaWriting=false;}otaReady=false;}
void otaUpload(){
  HTTPUpload& u=server.upload();
  if(u.status==UPLOAD_FILE_START){
    otaCancel();otaError="";otaWritten=0;
    if(!otaAuthorized()){otaError="Invalid update key";return;}
    if(running||otaReboot){otaError="Stop alarm before updating";return;}
    String size=server.header("X-OTA-Size");otaExpected=size.toInt();
    if(String(otaExpected)!=size||otaExpected<1024||otaExpected>=otaSpace()){otaError="Firmware does not fit OTA space";return;}
    if(!u.filename.endsWith(".bin")){otaError="Select firmware.bin";return;}
    // Reserve available space, but commit only after exact upload length is verified.
    if(!Update.begin(otaSpace(),U_FLASH)){otaError="Cannot start updater";return;}
    otaWriting=true;
  }else if(u.status==UPLOAD_FILE_WRITE && otaWriting){
    if(otaWritten+u.currentSize>otaExpected||Update.write(u.buf,u.currentSize)!=u.currentSize){otaError="Flash write or size error";otaCancel();return;}
    otaWritten+=u.currentSize;
  }else if(u.status==UPLOAD_FILE_END && otaWriting){
    if(otaWritten!=otaExpected){otaError="Incomplete firmware";otaCancel();return;}
    otaReady=true;
  }else if(u.status==UPLOAD_FILE_ABORTED){otaError="Upload aborted";otaCancel();}
}
void otaFinish(){
  if(!otaAuthorized()){otaCancel();error(403,"Invalid update key");return;}
  if(!otaWriting||!otaReady||otaError.length()){otaCancel();error(400,otaError.length()?otaError.c_str():"No complete firmware");return;}
  bool ok=Update.end(true);otaWriting=false;otaReady=false;
  if(!ok){error(500,"Firmware verification failed");return;}
  otaReboot=true;otaRebootAt=millis();reply(200,"{\"ok\":true}");
}

void state(){DynamicJsonDocument d(4608);d["version"]=VERSION;d["otaSpace"]=otaSpace();d["flashBytes"]=ESP.getFlashChipRealSize();d["activeHigh"]=activeHigh();timeval tv;gettimeofday(&tv,nullptr);d["epoch"]=(int64_t)tv.tv_sec;d["epochMs"]=(int64_t)tv.tv_sec*1000+tv.tv_usec/1000;d["valid"]=validTime();d["running"]=running;d["manualOn"]=manualOn;d["lightPercent"]=lightPercent;d["alarmWasOn"]=alarmWasOn;d["active"]=active;d["ip"]=WiFi.localIP().toString();d["apIp"]=WiFi.softAPIP().toString();d["connected"]=WiFi.status()==WL_CONNECTED;d["storage"]=fsReady;d["ntp"]=cfg["ntp"];d["ntpIntervalMinutes"]=syncMinutes();d["lastNtpSync"]=lastNtpSync;d["ntpPending"]=ntpPending;d["offsetMinutes"]=cfg["offsetMinutes"];d["ssid"]=cfg["ssid"];d["dnsMode"]=cfg["dnsMode"];d["dns1"]=cfg["dns1"];d["dns2"]=cfg["dns2"];d["activeDns1"]=WiFi.dnsIP(0).toString();d["activeDns2"]=WiFi.dnsIP(1).toString();d["alarms"]=cfg["alarms"];sendDoc(d);}
void setup(){Serial.begin(115200);cfg["ntp"]="pool.ntp.org";cfg["ntpIntervalMinutes"]=30;cfg["offsetMinutes"]=0;cfg["ssid"]="";cfg["password"]="";cfg.createNestedArray("alarms");fsReady=LittleFS.begin();if(fsReady){File f=LittleFS.open("/config.json","r");if(f){DynamicJsonDocument loaded(4608);if(!deserializeJson(loaded,f)&&loaded["alarms"].is<JsonArray>())cfg.set(loaded);f.close();}}if(!cfg["activeHigh"].is<bool>())cfg["activeHigh"]=DEFAULT_ACTIVE_HIGH;digitalWrite(PIN,activeHigh()?LOW:HIGH);pinMode(PIN,OUTPUT);analogWriteRange(1023);analogWriteFreq(500);light(0);if(!manualDns())cfg["dnsMode"]="auto";if(!validDns(cfg["dns1"].as<String>()))cfg["dns1"]="8.8.8.8";if(!validDns(cfg["dns2"].as<String>()))cfg["dns2"]="8.8.4.4";if(syncMinutes()<1||syncMinutes()>1440)cfg["ntpIntervalMinutes"]=30;else cfg["ntpIntervalMinutes"]=syncMinutes();settimeofday_cb([](bool from_sntp){if(from_sntp)ntpReceived=true;});apName="sleepAlarm-"+String(ESP.getChipId(),HEX);WiFi.persistent(false);connectWifi();ntp();
server.collectHeaders("X-OTA-Key", "X-OTA-Size");
server.on("/api/ota",HTTP_POST,otaFinish,otaUpload);
server.on("/",HTTP_GET,[]{server.sendHeader("Content-Encoding","gzip");server.sendHeader("Cache-Control","no-store");server.send_P(200,PSTR("text/html; charset=utf-8"),reinterpret_cast<PGM_P>(PANEL_GZIP),sizeof(PANEL_GZIP));});
server.on("/api/state",HTTP_GET,state);
server.on("/api/time",HTTP_POST,[]{DynamicJsonDocument d(256);if(!body(d))return;int64_t t=d["epoch"]|0LL;if(t<1700000000LL||t>2147483647LL){error(400,"Epoch out of range");return;}timeval tv={(time_t)t,0};settimeofday(&tv,nullptr);reply(200,"{\"ok\":true}");});
server.on("/api/settings",HTTP_POST,[]{DynamicJsonDocument d(512);if(!body(d))return;String host=d["ntp"]|"";int off=d["offsetMinutes"]|0;int sync=d["ntpIntervalMinutes"]|int(syncMinutes());if(sync<1||sync>1440||!host.length()||host.length()>100||off<-720||off>840){error(400,"Invalid settings");return;}cfg["ntp"]=host;cfg["offsetMinutes"]=off;cfg["ntpIntervalMinutes"]=sync;if(!save()){error(500,"Storage failed");return;}ntp();reply(200,"{\"ok\":true}");});
server.on("/api/output",HTTP_POST,[]{DynamicJsonDocument d(256);if(!body(d))return;if(!d["activeHigh"].is<bool>()){error(400,"activeHigh must be boolean");return;}if(running){error(409,"Stop active alarm first");return;}bool old=activeHigh();cfg["activeHigh"]=d["activeHigh"].as<bool>();if(!save()){cfg["activeHigh"]=old;error(500,"Storage failed");return;}lastDuty=-1;light(manualOn?100:0);reply(200,"{\"ok\":true}");});
server.on("/api/time/sync",HTTP_POST,[]{ntp();reply(202,"{\"ok\":true}");});
server.on("/api/wifi",HTTP_POST,[]{
  DynamicJsonDocument d(768);if(!body(d))return;
  String s=d["ssid"]|cfg["ssid"].as<String>(),p=d["password"]|cfg["password"].as<String>();
  String mode=d["dnsMode"]|cfg["dnsMode"].as<String>(),a=d["dns1"]|cfg["dns1"].as<String>(),b=d["dns2"]|cfg["dns2"].as<String>();
  if(s.length()>32||p.length()>63||(mode!="auto"&&mode!="manual")||!validDns(a)||!validDns(b)){error(400,"Invalid WiFi or DNS settings");return;}
  cfg["ssid"]=s;cfg["password"]=p;cfg["dnsMode"]=mode;cfg["dns1"]=a;cfg["dns2"]=b;
  if(!save()){error(500,"Storage failed");return;}reply(200,"{\"ok\":true}");wifiRestart=true;
});
server.on("/api/alarms",HTTP_POST,[]{DynamicJsonDocument d(768);if(!body(d))return;if(!validTime()){error(409,"Set clock first");return;}JsonArray a=cfg["alarms"].as<JsonArray>();if(a.size()>=8){error(409,"Maximum 8 alarms");return;}int64_t at=d["at"]|0LL;int delaySec=d["delaySeconds"]|0;if(delaySec>0&&delaySec<=604800)at=(int64_t)time(nullptr)+delaySec;String mode=d["mode"]|"fade";int intensity=d["intensity"]|100,duration=d["duration"]|300,interval=d["intervalMs"]|1000,count=d["count"]|0;bool hold=d["hold"]|false;if(at<=time(nullptr)||at>2147483647LL||(mode!="fade"&&mode!="blink"&&mode!="steady")||intensity<1||intensity>100||duration<1||duration>86400||interval<500||interval>60000||count<0||count>10000){error(400,"Invalid alarm");return;}JsonObject o=a.createNestedObject();o["at"]=at;o["mode"]=mode;o["intensity"]=intensity;o["duration"]=duration;o["intervalMs"]=interval;o["count"]=count;o["hold"]=hold;o["done"]=false;if(!save()){a.remove(a.size()-1);error(500,"Storage failed");return;}reply(201,"{\"ok\":true}");});
server.on("/api/alarms",HTTP_DELETE,[]{if(running){error(409,"Stop active alarm first");return;}String id=server.arg("index");if(!id.length()||id.length()>2||id.toInt()<0||String(id.toInt())!=id){error(400,"Invalid index");return;}JsonArray a=cfg["alarms"].as<JsonArray>();unsigned i=id.toInt();if(i>=a.size()){error(404,"Alarm not found");return;}a.remove(i);if(!save()){error(500,"Storage failed");return;}reply(200,"{\"ok\":true}");});
server.on("/api/light",HTTP_POST,[]{DynamicJsonDocument d(256);if(!body(d))return;if(!d["on"].is<bool>()){error(400,"on must be boolean");return;}if(running){error(409,"Stop active alarm first");return;}manualOn=d["on"].as<bool>();light(manualOn?100:0);reply(200,"{\"ok\":true}");});
server.on("/api/stop",HTTP_POST,[]{stop();reply(200,"{\"ok\":true}");});
server.onNotFound([]{error(404,"Not found");});server.begin();}
void loop(){if(otaReboot){if(millis()-otaRebootAt>=1500)ESP.restart();delay(2);return;}server.handleClient();if(otaReboot||otaWriting){delay(2);return;}if(wifiRestart){wifiRestart=false;connectWifi();}serviceDns();serviceNtp();if(WiFi.status()!=WL_CONNECTED&&millis()-retryAt>60000){retryAt=millis();if(cfg["ssid"].as<String>().length())WiFi.reconnect();}JsonArray a=cfg["alarms"].as<JsonArray>();if(!running&&validTime()){for(unsigned i=0;i<a.size();i++){JsonObject o=a[i];if(!(o["done"]|false)&&time(nullptr)>=(int64_t)(o["at"]|0LL)){o["done"]=true;save();if(time(nullptr)-(int64_t)(o["at"]|0LL)>300)continue;active=i;alarmWasOn=manualOn;running=true;started=millis();break;}}}if(running){JsonObject o=a[active];uint32_t elapsed=millis()-started,duration=(uint32_t)(o["duration"]|300)*1000UL,interval=o["intervalMs"]|1000;int intensity=o["intensity"]|100,count=o["count"]|0;bool hold=o["hold"]|false;String mode=alarmWasOn?String("blink"):o["mode"].as<String>();if(alarmWasOn)intensity=100;if((!hold&&elapsed>=duration)||(mode=="blink"&&count>0&&elapsed/interval>=(uint32_t)count*2)){stop();}else if(mode=="fade"){light((int)((uint64_t)intensity*min(elapsed,duration)/duration));}else if(mode=="blink"){light((elapsed/interval)%2?0:intensity);}else light(intensity);}delay(2);}
