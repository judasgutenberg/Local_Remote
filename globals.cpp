#include "globals.h"
#include "config.h"
#include <map>


nonVolatileStruct eepromData;

void ICACHE_RAM_ATTR buttonPushed();
StaticJsonDocument<1000> jsonBuffer;
StaticJsonDocument<2000> deviceJsonBuffer;  //this has to be big for some reason
StaticJsonDocument<1000> energyJsonBuffer;
String deviceName = "Your Device";
String specialUrl = "";
String ourIpAddress;

String controlIpAddress; //stored in LittleFS
String weatherIpAddress; //stored in LittleFS
String solarReaderIpAddress; //stored in LittleFS
 
 
byte buttonMode = 13;
byte buttonUp = 15;
byte buttonDown = 12;
byte buttonChange = 14;
byte buttonPins[buttonNumber] = {buttonChange, buttonDown, buttonMode, buttonUp}; //connect to the column pinouts of the keypad left to right: 13, 15, 12, 14
String localCopyOfJson;
long connectionFailureTime = 0;
bool connectionFailureMode = false;
bool allowInterrupts = false;
long timeOutForServerDataUpdates = 0;
long lastTimeButtonPushed = 0;
long oldWeatherRecordingTime = 0;
long backlightOnTime = 0;
byte menuCursor = 0;
byte menuBegin = 0;
byte currentMode = 0;
byte modeCursor = 0;

byte modeDeviceSwitcher = 0;
byte modeWeather = 1;
byte modePower = 2;
byte modeControlPoll = 3;
extern byte modes[modeCount] = {modeDeviceSwitcher, modeWeather, modePower, modeControlPoll};
extern long updateTimes[modeCount] = {0,0,0,0};
extern long connectTimes[modeCount] = {0,0,0,0};
long lastScreenInit = 0;
signed char totalMenuItems = 1;
char totalScreenLines = 4;
String deviceJson = "";

double temperatureValue = -100;
double humidityValue;
double pressureValue;

double oldTemperatureValue = -100;
double oldHumidityValue;
double oldPressureValue;

int pvPower;
int batPower;
int batPercent = -1000;
int loadPower;
int loopCount = 0;
int currentWifiIndex = 0;
bool offlineMode = false;
bool haveReconnected = true;
String ipAddress;
String ipAddressAffectingChange;
bool localSource;
uint8_t outputMode = 0;
String responseBuffer = "";
String fastResponseBuffer = "";
uint8_t oldOutputMode = 0;
uint32_t lastTimeOutputModeChanged = 0;
uint32_t lastTimeSentFastModeCommand = 0;
uint32_t lastTimeCommandRan = 0;
uint32_t lastCommandLogId = 0;
String lastGoodKey = "";
String fileToUpload;
uint32_t fileUploadPosition = 0;
char * deferredCommand = nullptr;
uint32_t lastDidSomething = 0;

WebSocketsClient webSocket;
WiFiUDP ntpUDP; //i guess i need this for time lookup
NTPClient timeClient(ntpUDP, "pool.ntp.org");

 LiquidCrystal_I2C lcd(0x27, 20, totalScreenLines); 

int consecutiveCommandOuts = 0;
int8_t serialSwapped = 0;
std::map<String, int> pinMap;
std::map<String, int> sensorObjectCursor;
String pinList[12]; //just a list of pins
String pinName[12]; //for friendly names

uint32_t millisAtPossibleReboot = 0;
String architecture = "";
WiFiClient clientGet;

String possibleEndingMessage;
String additionalUrlParams;

bool slaveUnpetted = true;
uint8_t lastSlavePowerMode = 0;
uint32_t lastSlaveMillis = 0;
bool resendSlavePinInfo = false;
unsigned long lastPet = 0;
RTCBootInfo rtc;
int pinTotal = 12;
uint32_t serialByteCount = 0;

unsigned long lastDataLogTime = 0;
unsigned long localChangeTime = 0;
unsigned long lastPoll = 0;
////////////////////////////
volatile uint32_t aliveCount = 0; // Incremented by loop after successful work
volatile uint32_t ticksWithoutProgress = 0;
volatile bool stalled = false;
uint32_t TICKS_BEFORE_STALL = 450; // 450 × 100 ms = 45 seconds
///////////////////////////
String messageOnDisplay = "";

WiFiUDP arpKeepAliveUdp;
unsigned long lastArpKeepAlive = 0;

ESP8266WebServer server(80); //Server on port 80

Adafruit_ADT7410 adt7410[2];
DHT* dht[2];
Adafruit_AHTX0 AHT[2];
SFE_BMP180 BMP180[2];
Adafruit_BME680 BME680[2];
Adafruit_BMP085 BMP085d[2];
Generic_LM75 LM75[2];
Adafruit_BMP280 BMP280[2];
#include <IRremoteESP8266.h>
IRsend irsend(ci[IR_PIN]); 
Adafruit_INA219* ina219;
Adafruit_VL53L0X lox[2];
Adafruit_FRAM_I2C fram;
Adafruit_TMAG5273 tmag[1];
