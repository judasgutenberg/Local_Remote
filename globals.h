#ifndef GLOBALS_H
#define GLOBALS_H

#define VERSION 1091
#define RTC_MAGIC 0xDEADCA75


#include <Adafruit_ADT7410.h>
#include <DHT.h>
#include <Adafruit_AHTX0.h>
#include <SFE_BMP180.h>
#include <Adafruit_BMP085.h>
#include <Temperature_LM75_Derived.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BME680.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <Adafruit_INA219.h>
#include <Adafruit_VL53L0X.h>
#include <Adafruit_FRAM_I2C.h>
#include <map>
#include <WebSocketsClient.h>
#include <Adafruit_TMAG5273.h>


#include <Arduino.h>  
#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ESP8266WebServer.h>
#include <WebSocketsClient.h>
#include <WiFiUdp.h>
#include <NTPClient.h>

#include <LiquidCrystal_I2C.h>
#include <ESP_EEPROM.h>
#include "config.h"
#include <map>
 

const byte modeCount = 4;
const byte buttonNumber = 4; 

struct nonVolatileStruct {
  char  controlIpAddress[30];
  char  weatherIpAddress[30];
};

extern nonVolatileStruct eepromData;

extern void ICACHE_RAM_ATTR buttonPushed();
extern StaticJsonDocument<1000> jsonBuffer;
extern StaticJsonDocument<2000> deviceJsonBuffer;  //this has to be big for some reason
extern StaticJsonDocument<1000> energyJsonBuffer;
extern String deviceName;
extern String specialUrl;
extern String ourIpAddress;

extern String controlIpAddress; //stored in LittleFS
extern String weatherIpAddress; //stored in LittleFS
extern String solarReaderIpAddress; //stored in LittleFS;
 
extern const byte buttonNumber;
extern byte buttonMode;
extern byte buttonUp;
extern byte buttonDown;
extern byte buttonChange;
extern byte buttonPins[buttonNumber]; //connect to the column pinouts of the keypad left to right: 13, 15, 12, 14
extern String localCopyOfJson;
extern long connectionFailureTime;
extern bool connectionFailureMode;
extern bool allowInterrupts;
extern long timeOutForServerDataUpdates;
extern long lastTimeButtonPushed;
extern long oldWeatherRecordingTime;
extern long backlightOnTime;
extern byte menuCursor;
extern byte menuBegin;
extern byte currentMode;
extern byte modeCursor;
extern const byte modeCount;
extern byte modeDeviceSwitcher;
extern byte modeWeather;
extern byte modePower;
extern byte modeControlPoll;


extern byte modes[modeCount];
extern long updateTimes[modeCount];
extern long connectTimes[modeCount];
extern long lastScreenInit;
extern signed char totalMenuItems;
extern char totalScreenLines;
extern String deviceJson;

extern double temperatureValue;
extern double humidityValue;
extern double pressureValue;

extern double oldTemperatureValue;
extern double oldHumidityValue;
extern double oldPressureValue;

extern int pvPower;
extern int batPower;
extern int batPercent;
extern int loadPower;
extern int loopCount;
extern int currentWifiIndex;
extern bool offlineMode;
extern bool haveReconnected;
extern String ipAddress;
extern String ipAddressAffectingChange;
extern bool localSource;
extern uint8_t outputMode;
extern String responseBuffer;
extern String fastResponseBuffer;
extern uint8_t oldOutputMode;
extern uint32_t lastTimeOutputModeChanged;
extern uint32_t lastTimeSentFastModeCommand;
extern uint32_t lastTimeCommandRan;
extern uint32_t lastCommandLogId;
extern String lastGoodKey;
extern String fileToUpload;
extern uint32_t fileUploadPosition;
extern char * deferredCommand;
extern uint32_t lastDidSomething;

extern WebSocketsClient webSocket;
extern WiFiUDP ntpUDP;
extern NTPClient timeClient;

extern LiquidCrystal_I2C lcd; 

extern int consecutiveCommandOuts;
extern int8_t serialSwapped;

extern  std::map<String, int> pinMap;
extern std::map<String, int> sensorObjectCursor;
extern String pinList[12];
extern String pinName[12];

extern uint32_t millisAtPossibleReboot;
extern String architecture;

extern WiFiClient clientGet;
extern String possibleEndingMessage;
 
extern uint32_t fileUploadPosition;
extern String additionalUrlParams;

extern bool slaveUnpetted;
extern uint8_t lastSlavePowerMode;
extern uint32_t lastSlaveMillis;
extern bool resendSlavePinInfo;
extern unsigned long lastPet;

struct RTCBootInfo {
  uint32_t magic;
  uint32_t lastMillis;
  uint32_t rebootCount;
  uint32_t lastCommandLogId;
  uint32_t lastVersion;
  int32_t lastCommandId;
  int32_t lastCommandType;
  uint32_t checksum;
  uint32_t useHardcodedConfig;
  uint32_t flagValue;
};

extern RTCBootInfo rtc;
extern int pinTotal;
extern uint32_t serialByteCount;

extern unsigned long lastDataLogTime;
extern unsigned long localChangeTime;
extern unsigned long lastPoll;
////////////////////////////
extern volatile uint32_t aliveCount; // Incremented by loop after successful work
extern volatile uint32_t ticksWithoutProgress;
extern volatile bool stalled;
extern uint32_t TICKS_BEFORE_STALL; // 50 × 100 ms = 5 seconds
///////////////////////////
extern String messageOnDisplay;

extern WiFiUDP arpKeepAliveUdp;
extern unsigned long lastArpKeepAlive;

extern ESP8266WebServer server;  

extern Adafruit_ADT7410 adt7410[2];
extern DHT* dht[2];
extern Adafruit_AHTX0 AHT[2];
extern SFE_BMP180 BMP180[2];
extern Adafruit_BME680 BME680[2];
extern Adafruit_BMP085 BMP085d[2];
extern Generic_LM75 LM75[2];
extern Adafruit_BMP280 BMP280[2];
extern IRsend irsend; // note: IRsend requires a pin in constructor, can handle in cpp
extern Adafruit_INA219* ina219;
extern Adafruit_VL53L0X lox[2];
extern Adafruit_FRAM_I2C fram;
extern Adafruit_TMAG5273 tmag[1];
#endif
