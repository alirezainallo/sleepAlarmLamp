#define ARDUINOJSON_USE_LONG_LONG 1
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>
#include <sys/time.h>
#include <coredecls.h>
#include "panel.h"
constexpr uint8_t PIN=2;
constexpr char VERSION[]="0.2.1";
ESP8266WebServer server(80);
DynamicJsonDocument cfg(4096);
bool fsReady=false, running=false;
uint32_t started=0;
int active=-1;
uint32_t retryAt=0;
String apName;
void light(int p){ analogWrite(PIN,1023-(constrain(p,0,100)*1023/100)); }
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
void connectWifi(){WiFi.mode(WIFI_AP_STA);WiFi.softAP(apName.c_str(),"sleepalarm123");String ssid=cfg["ssid"].as<String>();if(ssid.length())WiFi.begin(ssid.c_str(),cfg["password"].as<const char*>());retryAt=millis();}
void stop(){running=false;active=-1;light(0);}
void state(){DynamicJsonDocument d(4096);d["version"]=VERSION;d["epoch"]=(int64_t)time(nullptr);d["valid"]=validTime();d["running"]=running;d["active"]=active;d["ip"]=WiFi.localIP().toString();d["apIp"]=WiFi.softAPIP().toString();d["connected"]=WiFi.status()==WL_CONNECTED;d["storage"]=fsReady;d["ntp"]=cfg["ntp"];d["ntpIntervalMinutes"]=syncMinutes();d["lastNtpSync"]=lastNtpSync;d["ntpPending"]=ntpPending;d["offsetMinutes"]=cfg["offsetMinutes"];d["ssid"]=cfg["ssid"];d["alarms"]=cfg["alarms"];sendDoc(d);}
void setup(){digitalWrite(PIN,HIGH);pinMode(PIN,OUTPUT);analogWriteRange(1023);analogWriteFreq(500);light(0);Serial.begin(115200);cfg["ntp"]="pool.ntp.org";cfg["ntpIntervalMinutes"]=30;cfg["offsetMinutes"]=0;cfg["ssid"]="";cfg["password"]="";cfg.createNestedArray("alarms");fsReady=LittleFS.begin();if(fsReady){File f=LittleFS.open("/config.json","r");if(f){DynamicJsonDocument loaded(4096);if(!deserializeJson(loaded,f)&&loaded["alarms"].is<JsonArray>())cfg.set(loaded);f.close();}}if(syncMinutes()<1||syncMinutes()>1440)cfg["ntpIntervalMinutes"]=30;else cfg["ntpIntervalMinutes"]=syncMinutes();settimeofday_cb([](bool from_sntp){if(from_sntp)ntpReceived=true;});apName="sleepAlarm-"+String(ESP.getChipId(),HEX);WiFi.persistent(false);connectWifi();ntp();
server.on("/",HTTP_GET,[]{server.send_P(200,"text/html",PANEL);});
server.on("/api/state",HTTP_GET,state);
server.on("/api/time",HTTP_POST,[]{DynamicJsonDocument d(256);if(!body(d))return;int64_t t=d["epoch"]|0LL;if(t<1700000000LL||t>2147483647LL){error(400,"Epoch out of range");return;}timeval tv={(time_t)t,0};settimeofday(&tv,nullptr);reply(200,"{\"ok\":true}");});
server.on("/api/settings",HTTP_POST,[]{DynamicJsonDocument d(512);if(!body(d))return;String host=d["ntp"]|"";int off=d["offsetMinutes"]|0;int sync=d["ntpIntervalMinutes"]|int(syncMinutes());if(sync<1||sync>1440||!host.length()||host.length()>100||off<-720||off>840){error(400,"Invalid settings");return;}cfg["ntp"]=host;cfg["offsetMinutes"]=off;cfg["ntpIntervalMinutes"]=sync;if(!save()){error(500,"Storage failed");return;}ntp();reply(200,"{\"ok\":true}");});
server.on("/api/time/sync",HTTP_POST,[]{ntp();reply(202,"{\"ok\":true}");});
server.on("/api/wifi",HTTP_POST,[]{DynamicJsonDocument d(512);if(!body(d))return;String s=d["ssid"]|"",p=d["password"]|"";if(s.length()>32||p.length()>63){error(400,"Invalid WiFi credentials");return;}cfg["ssid"]=s;cfg["password"]=p;if(!save()){error(500,"Storage failed");return;}reply(200,"{\"ok\":true}");connectWifi();});
server.on("/api/alarms",HTTP_POST,[]{DynamicJsonDocument d(768);if(!body(d))return;if(!validTime()){error(409,"Set clock first");return;}JsonArray a=cfg["alarms"].as<JsonArray>();if(a.size()>=8){error(409,"Maximum 8 alarms");return;}int64_t at=d["at"]|0LL;int delaySec=d["delaySeconds"]|0;if(delaySec>0&&delaySec<=604800)at=(int64_t)time(nullptr)+delaySec;String mode=d["mode"]|"fade";int intensity=d["intensity"]|100,duration=d["duration"]|300,interval=d["intervalMs"]|1000,count=d["count"]|0;bool hold=d["hold"]|false;if(at<=time(nullptr)||at>2147483647LL||(mode!="fade"&&mode!="blink"&&mode!="steady")||intensity<1||intensity>100||duration<1||duration>86400||interval<500||interval>60000||count<0||count>10000){error(400,"Invalid alarm");return;}JsonObject o=a.createNestedObject();o["at"]=at;o["mode"]=mode;o["intensity"]=intensity;o["duration"]=duration;o["intervalMs"]=interval;o["count"]=count;o["hold"]=hold;o["done"]=false;if(!save()){a.remove(a.size()-1);error(500,"Storage failed");return;}reply(201,"{\"ok\":true}");});
server.on("/api/alarms",HTTP_DELETE,[]{if(running){error(409,"Stop active alarm first");return;}String id=server.arg("index");if(!id.length()||id.length()>2||id.toInt()<0||String(id.toInt())!=id){error(400,"Invalid index");return;}JsonArray a=cfg["alarms"].as<JsonArray>();unsigned i=id.toInt();if(i>=a.size()){error(404,"Alarm not found");return;}a.remove(i);if(!save()){error(500,"Storage failed");return;}reply(200,"{\"ok\":true}");});
server.on("/api/stop",HTTP_POST,[]{stop();reply(200,"{\"ok\":true}");});
server.onNotFound([]{error(404,"Not found");});server.begin();}
void loop(){server.handleClient();serviceNtp();if(WiFi.status()!=WL_CONNECTED&&millis()-retryAt>60000){retryAt=millis();if(cfg["ssid"].as<String>().length())WiFi.reconnect();}JsonArray a=cfg["alarms"].as<JsonArray>();if(!running&&validTime()){for(unsigned i=0;i<a.size();i++){JsonObject o=a[i];if(!(o["done"]|false)&&time(nullptr)>=(int64_t)(o["at"]|0LL)){o["done"]=true;save();if(time(nullptr)-(int64_t)(o["at"]|0LL)>300)continue;active=i;running=true;started=millis();break;}}}if(running){JsonObject o=a[active];uint32_t elapsed=millis()-started,duration=(uint32_t)(o["duration"]|300)*1000UL,interval=o["intervalMs"]|1000;int intensity=o["intensity"]|100,count=o["count"]|0;bool hold=o["hold"]|false;String mode=o["mode"].as<String>();if((!hold&&elapsed>=duration)||(mode=="blink"&&count>0&&elapsed/interval>=(uint32_t)count*2)){stop();}else if(mode=="fade"){light((int)((uint64_t)intensity*min(elapsed,duration)/duration));}else if(mode=="blink"){light((elapsed/interval)%2?0:intensity);}else light(intensity);}delay(2);}
