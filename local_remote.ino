/* 
Local Remote, Gus Mueller, April 22 2024
Provides a local control-panel for the remote-control system here:
https://github.com/judasgutenberg/Esp8266_RemoteControl
*/

#include <Arduino.h>    
#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ESP8266WebServer.h>
#include <uri/UriBraces.h>
#include <WebSocketsClient.h>
#include <WiFiUdp.h>
#include <NTPClient.h>
#include <netif/etharp.h>
#include <lwip/ip_addr.h>
#include <ping.h>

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


#include <LiquidCrystal_I2C.h>
#include <LittleFS.h>
#include <NTPClient.h>

#include "config.h"
#include "commandhandlers.h"
#include "commandregistry.h"
#include "filefunctions.h"
#include "rtcfunctions.h"
#include "slaveupdate.h"

#include "index.h" //Our HTML webpage contents with javascriptrons

#include "globals.h"
#include "utilities.h"

int microDelay = 20;

/////////////////////////////
//for some reason this code must be above setup()
void IRAM_ATTR onTimer() { //a watchdog using a timer and an interrupt
  static uint32_t lastAliveCount = 0;
  const uint32_t current = aliveCount;
  if (current != lastAliveCount) {
    lastAliveCount = current;
    ticksWithoutProgress = 0;
  } else if (ticksWithoutProgress < TICKS_BEFORE_STALL) {
    ++ticksWithoutProgress;
    if (ticksWithoutProgress >= TICKS_BEFORE_STALL) {
      stalled = true;  // Detection only; loop may never read this.
      rebootEsp();
    }
  }
  timer1_write(500000); // Re-arm: DIV16 is 5 MHz, so 100 ms
}
 

void setup(){
  initMasterDefaults();
  bool useHardcodedConfig = false;
  //for watchdog
  timer1_isr_init();
  timer1_attachInterrupt(onTimer);
  timer1_enable(TIM_DIV16, TIM_EDGE, TIM_SINGLE);
  timer1_write(500000);
  //randomizeLocalTcpPort();
  //Serial.begin(115200);
  setSerialRate((byte)ci[BAUD_RATE_LEVEL]); 
  lcd.begin(ci[DISPLAY_ADDRESS], 20, totalScreenLines);
  if(ci[DEBUG] > 0) {
    Serial.println(F("\nStarting up Local Remote"));
  }
  timeClient.begin();
  // Set offset time in seconds to adjust for your timezone, for example:
  // GMT +1 = 3600
  // GMT +8 = 28800
  // GMT -1 = -3600
  // GMT 0 = 0
  timeClient.setTimeOffset(0);
  backlightOn();
  lcd.init();
  lcd.setCursor(0,0);
  lcd.print(F("Starting..."));
  wiFiConnect();
  enableInterrupts();
  bool hadStoredIpInfo = iPInfoFromFile();
  if(hadStoredIpInfo) {
    if(ci[DEBUG] > 0) {
      textOut(F("File system has IP info from a previous run\n"));
    }
  } else {
    if(ci[DEBUG] > 0) {
      textOut("File system has no IP info\n");    
    }
  }

  rtcUpdateHeartbeat();
  yield();
  int loadResult = -1;
  if(!useHardcodedConfig) {
    loadResult = loadAllConfig(0, 0);
  }
  if(loadResult < 0) {
    if(ci[DEBUG] > 0) {
      if(useHardcodedConfig) {
        textOut(F("In safe mode; using defaults\n"));
      } else{
        textOut(F("No config found anywhere\n"));
      }
      
    }
    initMasterDefaults();
  } else {
    if(ci[DEBUG] > 0) {
      textOut(F("Configuration retrieved from "));
      if(loadResult == CONFIG_PERSIST_METHOD_I2C_SLAVE) {
        textOut(F("slave EEPROM\n"));
      } else if(loadResult == CONFIG_PERSIST_METHOD_FRAM) {
        textOut(F("FRAM\n"));
      } else {
        textOut(F("local flash\n"));
      }
    }
  }
  textOut("Just started up...\n");
  //set specified pins to start low immediately, keeping devices from turning on
  int pinsToStartLow[10];
  int numToStartLow = splitAndParseInts(cs[PINS_TO_START_LOW], pinsToStartLow, 10);
  for(int i=0; i<numToStartLow; i++) {
    if((int)pinsToStartLow[i] == -1) {
      break;
    }
    pinMode((int)pinsToStartLow[i], OUTPUT);
    digitalWrite(pinsToStartLow[i], LOW);
  }
  yield();
  
 
  server.on("/", handleRoot);      //Displays a form where devices can be turned on and off and the outputs of sensors
  server.on("/readLocalData", localShowData);
  server.on("/weatherdata", handleWeatherData);
  server.on("/writeLocalData", localSetData);
  server.on("/diagnostics", webDiagnostics);
  server.on("/reboot", rebootEsp); //handy reboot 
  server.on(UriBraces("/get/{}"), handleGetConfig);
  server.on(UriBraces("/set/{}/{}"), handleSetConfig);
  server.onNotFound(handleFileRequest);
  server.begin(); 
  if(ci[SENSOR_ID] > 0) {
    startWeatherSensors(ci[SENSOR_ID], ci[SENSOR_SUB_TYPE], ci[SENSOR_I2C], ci[SENSOR_DATA_PIN], ci[SENSOR_POWER_PIN]);
  }
}

void handleRoot(){
 String s = MAIN_page; //Read HTML contents
 server.send(200, "text/html", s); //Send web page
}

void handleWeatherData() {
  String transmissionString = weatherDataString(ci[SENSOR_ID], ci[SENSOR_SUB_TYPE], ci[SENSOR_DATA_PIN], ci[SENSOR_POWER_PIN], ci[SENSOR_I2C], NULL, 0, deviceName, nullptr, 0);
  server.send(200, "text/plain", transmissionString); //Send values only to client ajax request
}

void webDiagnostics() {
    String response = "";
    response += "Free heap: ";
    response += ESP.getFreeHeap();
    response += "\nLargest block: ";
    response += ESP.getMaxFreeBlockSize();
    response += "\nHeap fragmentation: ";
    response += ESP.getHeapFragmentation();
    response += "\nWiFi status: ";
    response += WiFi.status();
    server.send(200, "text/plain", response);
}

//this is the easiest way I could find to read querystring parameters on an ESP8266. ChatGPT was suprisingly unhelpful
void localSetData() {
  localChangeTime = millis();
  String id = "";
  int onValue = 0;
  for (int i = 0; i < server.args(); i++) {
    if(server.argName(i) == "id") {
      id = server.arg(i);
      textOut(id);
      textOut( " : ");
    } else if (server.argName(i) == "on") {
      onValue = (int)(server.arg(i) == "1");  
    } else if (server.argName(i) == "ipaddress") {
      ipAddressAffectingChange = (String)server.arg(i);  
    }
    textOut(String(onValue));
    textOut("\n");
  } 
  for (int i = 0; i < pinMap.size(); i++) {
    String key = pinList[i];
    textOut(key);
    textOut(" ?= ");
    textOut(String(id) + "\n");
    if(key == id) {
      pinMap.erase(key);
      pinMap[key] = onValue;
      if(ci[DEBUG] > 1) {
        textOut(F("LOCAL SOURCE TRUE :"));
        textOut(String(onValue));
      }
      localSource = true; //sets the NodeMCU into a mode it cannot get out of until the server sends back confirmation it got the data
    }
  }
  server.send(200, "text/plain", "{\"result\":\"okay\"}");
}


void localShowData() {
  if(millis() - localChangeTime < 1000) {
    return;
  }
  String out = "{\"device\":\"" + deviceName + "\", \"pins\": [";
  for (int i = 0; i < pinMap.size(); i++) {
    out = out + "{\"id\": \"" + pinList[i] +  "\",\"name\": \"" + pinName[i] +  "\", \"value\": \"" + (String)pinMap[pinList[i]] + "\"}";
    if(i < pinMap.size()-1) {
      out = out + ", ";
    }
  }
  out += "]}";
  server.send(200, "text/plain", out); 
}

void handleGetConfig() {
    String val = server.pathArg(0); // Gets value after slash
    int num = val.toInt();  
    String value = "";
    if(num >= CONFIG_STRING_COUNT) {
      value = String(ci[num]);
    } else {
      value = String(cs[num]);
    }
    server.send(200, "text/plain", "Value: " + value);
 }

void handleSetConfig() {
  String loc = server.pathArg(0); // Gets value after slash
  int location = loc.toInt();  
  String val = server.pathArg(1); // Gets value after slash
  if(location >= CONFIG_STRING_COUNT) {
    ci[location] = val.toInt();  
  } else {
    char buffer[50];    
    val.toCharArray(buffer, sizeof(buffer));
    cs[location] = strdup(buffer); 
  }
  server.send(200, "text/plain", "Config " + loc + " set to " + String(val));
}



/////////////////////////////////////////////
//config routines
/////////////////////////////////////////////
//returns -1 if config not found or invalid, otherwise returns persist method (which might be 0 and valid if Flash)
int loadAllConfig(int mode, uint16_t param){
  if(ci[CONFIG_PERSIST_METHOD] == CONFIG_PERSIST_METHOD_I2C_SLAVE) {
    return loadAllConfigFromEEPROM(mode, param);
  } else if (ci[CONFIG_PERSIST_METHOD] == CONFIG_PERSIST_METHOD_FLASH) {
    return loadAllConfigFromFlash(mode, param);
  } else if (ci[CONFIG_PERSIST_METHOD] == CONFIG_PERSIST_METHOD_FRAM) {
    //local remote does not support fram
    //return loadAllConfigFromFRAM(mode, param);
  } else {
    return -1;
  }
  return -1;
}

//takes "12,14,1,2,6" and returns an array of those ints
int splitAndParseInts(const char* input, int* outputArray, int maxCount) {
  int count = 0;
  char buffer[128]; // adjust to max expected string length
  strncpy(buffer, input, sizeof(buffer) - 1);
  buffer[sizeof(buffer) - 1] = '\0'; // ensure null termination

  char* token = strtok(buffer, ",");
  while (token != nullptr && count < maxCount) {
    outputArray[count++] = atoi(token);
    token = strtok(nullptr, ",");
  }

  return count;
}

////////////////////////////////

void startWeatherSensors(int sensorIdLocal, int sensorSubTypeLocal, int i2c, int pinNumber, int powerPin) {
  //i've made all these inputs generic across different sensors, though for now some apply and others do not on some sensors
  //for example, you can set the i2c address of a BME680 or a BMP280 but not a BMP180.  you can specify any GPIO as a data pin for a DHT
  int objectCursor = 0;
 
  auto it = sensorObjectCursor.find(String(sensorIdLocal));
  if (it != sensorObjectCursor.end()) {
      objectCursor = it->second;
  }
  int attemptCount = 0;
  if(sensorIdLocal == 5273) {
    if (!tmag[objectCursor].begin()) {
      textOut(F("Failed to find TMAG5273 sensor!"));
      while (attemptCount < 20) {
        delay(10 * attemptCount/5);
      }
    }
  }
  if(sensorIdLocal == 1) { //simple analog input
    //all we need to do is turn on power to whatever the analog device is
    if(powerPin > -1) {
      pinMode(powerPin, OUTPUT);
      digitalWrite(powerPin, LOW);
    }
  /*
  //if i implemented an IR transmitter as a weather device:
  } else if(sensorIdLocal == 2) { //IR sender LED, not weather equipment, but a device certainly
    //we don't need the objectCursor system because there will only ever be one ir sender diode
    if(pinNumber > -1) { 
      irsend.begin();
    }
  */
  } else if(sensorIdLocal == 53) {
    if(!lox[objectCursor].begin(i2c)) {
      if(ci[DEBUG] > 1) {
        textOut(F("Failed to boot VL53L0X\n"));
      }
    } else {
      if(ci[DEBUG] > 1) {
        textOut(F("VL53L0X at "));
        textOut(String(i2c));
        textOut("\n");
      }
    }
  } else if(sensorIdLocal == 680) {
    if (ci[DEBUG] > 1) {
      textOut(F("Initializing BME680 sensor...\n"));
    }
    
    if (!BME680[objectCursor].begin(i2c)) {
      if (ci[DEBUG] > 1) {
        textOut(F(" - Unable to find BME680.\n"));
      }
    } else {
      //consult this page: https://github.com/pchwalek/STM32_BME680/blob/master/bme68x_defs.h
      //to get the actual integers you might want to use for the ci[SENSOR_PARAM_X] values
      if (ci[DEBUG] > 1) {
        textOut(F("- Setting oversampling for all sensors: "));
        //textOut(String(ci[SENSOR_PARAM_1]) + ", " + String(ci[SENSOR_PARAM_2]) + ", " + String(ci[SENSOR_PARAM_3]) + ", " + String(ci[SENSOR_PARAM_4]) + ", " + String(ci[SENSOR_PARAM_5]) + ", " + String(ci[SENSOR_PARAM_6]));
        textOut("\n");
      }
      //in a conventional ESP8266 Remote Controller, these values below are also in the config.
      BME680[objectCursor].setTemperatureOversampling(5);
      BME680[objectCursor].setHumidityOversampling(5);
      BME680[objectCursor].setPressureOversampling(5);
      if (ci[DEBUG] > 1) {
        textOut(F("- Setting IIR filter to ") + String(5) + F(" samples\n"));
      }
      BME680[objectCursor].setIIRFilterSize(5);
      if (ci[DEBUG] > 1) {
        //textOut(F("- Setting gas measurement to ") + String(5) + F("°C at ") + String(ci[SENSOR_PARAM_6]) + F(" milliseconds\n"));
      }
      BME680[objectCursor].setGasHeater(5, 5);
    }
  } else if (sensorIdLocal == 2301) {
    if(ci[DEBUG] > 1) {
      textOut(F("Initializing DHT AM2301 sensor at pin: "));
      textOut(String(pinNumber));
      textOut("\n");
    }
      
    if(powerPin > -1) {
      pinMode(powerPin, OUTPUT);
      digitalWrite(powerPin, LOW);
    }
    dht[objectCursor] = new DHT(pinNumber, sensorSubTypeLocal);
    dht[objectCursor]->begin();
  } else if (sensorIdLocal == 2320) { //AHT20
    if (AHT[objectCursor].begin()) {
      if(ci[DEBUG] > 1) {
        textOut(F("Found AHT20\n"));
      }
    } else {
      if(ci[DEBUG] > 1) {
        textOut(F("Didn't find AHT20\n"));
      }
    }  
  } else if (sensorIdLocal == 7410) { //adt7410
    adt7410[objectCursor].begin(i2c);
    adt7410[objectCursor].setResolution(ADT7410_16BIT);
  } else if (sensorIdLocal == 180) { //BMP180
    BMP180[objectCursor].begin();
  } else if (sensorIdLocal == 85) { //BMP085
    if(ci[DEBUG] > 1) {
      textOut(F("Initializing BMP085...\n"));
    }
    BMP085d[objectCursor].begin();
  } else if (sensorIdLocal == 280) {
    if(ci[DEBUG] > 1) {
      textOut(F("Initializing BMP280 at i2c: "));
      textOut(String(i2c));
      textOut(F(" objectcursor:"));
      textOut(String(objectCursor));
      textOut("\n");
    }
    if(!BMP280[objectCursor].begin(i2c)){
      if(ci[DEBUG] > 1) {
        textOut(F("Couldn't find BMX280!\n"));
      }
    }
  }
  sensorObjectCursor[String(sensorIdLocal)] = objectCursor + 1;//we keep track of how many of a particular ci[SENSOR_ID] we use
}

String weatherDataString(int sensorId, int sensorSubtype, int dataPin, int powerPin, int i2c, int deviceFeatureId, char objectCursor, String sensorName,  int* ordinalOfOverwrite, int consolidateAllSensorsToOneRecord) {
  if(ci[POLLING_SKIP_LEVEL] < 10) {
    return "";
  }
  // --- locals ---
  double humidityFromSensor = NAN;
  double temperatureFromSensor = NAN;
  double pressureFromSensor = NAN;
  double gasFromSensor = NAN;
  double xFromSensor = NAN;
  double yFromSensor = NAN;
  double zFromSensor = NAN;
  double angleFromSensor = NAN;
  double magnitudeFromSensor = NAN;
  String sensorValueStr[4];
  for(int i=0; i<4; i++) {
    sensorValueStr[i] = "NAN";
  }
  if (deviceFeatureId == 0) {
    objectCursor = 0;
  }
  // sensor-reading branches (unchanged)
  if (sensorId == 1) {
    if (powerPin > -1) {
      digitalWrite(powerPin, HIGH);
    }
    delay(10);
    if (i2c) {
      sensorValueStr[0] = String(getPinValueOnSlave((char)i2c, (char)dataPin));
    } else {
      sensorValueStr[0] = String(analogRead(dataPin));
    }
    //Serial.println("+++++++++++++++++++++");
    //Serial.println(sensorValueStr);
    
    if (powerPin > -1) {
      digitalWrite(powerPin, LOW);
    }
  } else if(sensorId == 5273) {
    xFromSensor = tmag[objectCursor].readMagneticX();
    yFromSensor = tmag[objectCursor].readMagneticY();
    zFromSensor = tmag[objectCursor].readMagneticZ();
    tmag[objectCursor].setAngleCalculation(TMAG5273_ANGLE_XY);
    temperatureFromSensor = (double)tmag[objectCursor].getTemperature();
    angleFromSensor = (double)tmag[objectCursor].readAngle();
    magnitudeFromSensor = (double)tmag[objectCursor].readMagnitudeMT();
    //Serial.print(angleFromSensor);
    //Serial.print("; ");
    //Serial.println(magnitudeFromSensor);
    //temperature already handled
    sensorValueStr[1] = String(angleFromSensor);
    sensorValueStr[2] = String(magnitudeFromSensor);
  } else if (sensorId == 53) {
    VL53L0X_RangingMeasurementData_t measure;
    lox[objectCursor].rangingTest(&measure, false);
    if (measure.RangeStatus != 4) {
      sensorValueStr[0] = String(measure.RangeMilliMeter);
    } else {
      sensorValueStr[0] = "-1";
    }
  } else if (sensorId == 680) {
    int32_t humidityRaw = 0, temperatureRaw = 0, pressureRaw = 0, gasRaw = 0;
    if (!BME680[objectCursor].performReading()) {
      if(ci[DEBUG] > 1) {
        textOut("BME680 read failed\n");
      }
    }
 
    humidityFromSensor = (double)BME680[objectCursor].humidity;
    temperatureFromSensor = (double)BME680[objectCursor].temperature;
    pressureFromSensor = (double)BME680[objectCursor].pressure/100;
    gasFromSensor = (double)BME680[objectCursor].gas_resistance;
  } else if (sensorId == 2301) {
    if (powerPin > -1) {
      digitalWrite(powerPin, HIGH);
    }
    delay(10);
    humidityFromSensor = (double)dht[objectCursor]->readHumidity();
    temperatureFromSensor = (double)dht[objectCursor]->readTemperature();
    if (powerPin > -1) digitalWrite(powerPin, LOW);
  } else if (sensorId == 280) {
    temperatureFromSensor = BMP280[objectCursor].readTemperature();
    pressureFromSensor = BMP280[objectCursor].readPressure() / 100.0;
  } else if (sensorId == 2320) {
    sensors_event_t humidityEvent, tempEvent;
    AHT[objectCursor].getEvent(&humidityEvent, &tempEvent);
    humidityFromSensor = humidityEvent.relative_humidity;
    temperatureFromSensor = tempEvent.temperature;
  } else if (sensorId == 7410) {
    temperatureFromSensor = adt7410[objectCursor].readTempC();
  } else if (sensorId == 180) {
    char status = BMP180[objectCursor].startTemperature();
    if (status != 0) {
      delay(status);
      if (BMP180[objectCursor].getTemperature(temperatureFromSensor) != 0) {
        if (BMP180[objectCursor].startPressure(3) != 0) {
          delay(status);
          BMP180[objectCursor].getPressure(pressureFromSensor, temperatureFromSensor);
        }
      }
    }
  } else if (sensorId == 85) {
    temperatureFromSensor = BMP085d[objectCursor].readTemperature();
    pressureFromSensor = BMP085d[objectCursor].readPressure() / 100.0;
  } else if (sensorId == 75) {
    temperatureFromSensor = LM75[objectCursor].readTemperatureC();
  } else {
    // no sensor
  }
  if (!isnan(temperatureFromSensor)) { 
    sensorValueStr[0] = temperatureFromSensor;
  }
  if (!isnan(pressureFromSensor)) { 
    sensorValueStr[1] = pressureFromSensor;
  }
  if (!isnan(humidityFromSensor)) { 
    sensorValueStr[2] = humidityFromSensor;
  }
  if (!isnan(gasFromSensor)) { 
    sensorValueStr[3] = gasFromSensor;
  }
  uint32_t freeHeap = ESP.getFreeHeap();
  uint32_t maxBlock = ESP.getMaxFreeBlockSize();
  uint32_t fragPct = 100 - (maxBlock * 100 / freeHeap);

  String out="";
  for(int fieldCounter = 0; fieldCounter<16; fieldCounter++) {
    bool wasSpecifiedInSensorString = false;
    if (ordinalOfOverwrite != nullptr) {
      for(int i=0; i<4; i++) {
        if(ordinalOfOverwrite[i] == fieldCounter) {
          if(ordinalOfOverwrite[i] > -1) {
            out +=  sensorValueStr[i];
            wasSpecifiedInSensorString = true;
            continue;
          }
        } 
      }
    }
    if(!wasSpecifiedInSensorString) {
      if (ci[SEND_TELEMETRY_TYPE_IN_RESERVED] == TELEMETRY_TYPE_MEMORY) {
        if (fieldCounter == 12) {
          out += String(freeHeap);
  
        } else if (fieldCounter == 13) {
          out += String(maxBlock);
  
        } else if (fieldCounter == 14) {
          out += String(fragPct);
        }
      } else if (ci[SEND_TELEMETRY_TYPE_IN_RESERVED] == TELEMETRY_TYPE_TIMING) {
        if (fieldCounter == 12 && loopCount > 0) {
          out += String(millis()/loopCount);
  
        } else if (fieldCounter == 13 && loopCount > 0) {
          //out += String(serialByteCount/loopCount);
  
        //} else if (fieldCounter == 14  && connectionCount > 0) {
          //out += String(millisecondsConnecting/connectionCount);
        } else if (fieldCounter == 15) {
          //out += String(serialByteCount);
        } 
      }
      if(fieldCounter == 0) {
        out += nullifyOrNumber(temperatureFromSensor);
      } else if (fieldCounter == 1){
        out += nullifyOrNumber(pressureFromSensor);
      } else if (fieldCounter == 2) {
        out += nullifyOrNumber(humidityFromSensor);
      } else if (fieldCounter == 3) {
        out += nullifyOrNumber(gasFromSensor);
      } else if (fieldCounter == 4) {
        out += nullifyOrNumber(angleFromSensor);
      } else if (fieldCounter == 5) {
        out += nullifyOrNumber(magnitudeFromSensor);
      }
    }
    out += "*";
  }
 
  // offline FRAM logging  
  //not supported
  out += String(sensorId) + "*" + deviceFeatureId +  "*" + sensorName + "*" + String(consolidateAllSensorsToOneRecord); 
  return out;
}

void loop(){
  ++aliveCount; 
  timeClient.update();
  //Serial.println(responseBuffer);
  if(millis() - (long)backlightOnTime > ci[BACKLIGHT_TIMEOUT] * 1000 && millis()/1000 - (long)backlightOnTime /1000  != 0) {
    /*
    Serial.print(millis());
    Serial.print(" | ");
    Serial.print(backlightOnTime);
    Serial.print(" | ");
    Serial.print(ci[BACKLIGHT_TIMEOUT]);
    Serial.print(" | ");
    Serial.print((millis() - backlightOnTime)/1000 );
    Serial.println();
   */
    backlightOff(); //power down the backlight if no buttons have been pushed in awhile (configured as backlight_timeout in config.c)
  }
  if(true || updateTimes[modeWeather] == 0 || updateTimes[modePower] == 0 || updateTimes[modeDeviceSwitcher] == 0 || deviceJson == "" || totalMenuItems == 0 || specialUrl != "" || (millis() - lastDidSomething > ci[POLLING_GRANULARITY] * 1000 && ( millis() - timeOutForServerDataUpdates > ci[UI_HIATUS] * 1000 || timeOutForServerDataUpdates == 0))) {
    //Serial.println(millis());
    if(millis() - lastDidSomething > ci[REBOOT_POLLING_TIMEOUT] * 1000 && millis() > ci[ALLOWANCE_FOR_BOOT] * 1000) {
      if(ci[DEBUG] > 0) {
        textOut(F("Too long to poll! Seconds:"));
        textOut((String)((millis() - connectTimes[modeDeviceSwitcher]) / 1000));
        textOut("\n");
      }
      rebootEsp();
    }
    if(millis() - timeOutForServerDataUpdates > ci[UI_HIATUS] * 1000) {  //every ci[UI_HIATUS] seconds of idle, reset screen
      if(messageOnDisplay == "") {
        lcd.init();
        backlightOff();
        menuCursor = 0;
        menuBegin = 0;
        currentMode = 0;
        modeCursor = 0;
        lastScreenInit = millis();
      }
    }
    if(deviceJson == "") { //good, this makes sure we get deviceJson even if the connection fails or we get a rare permission error
      //Serial.println("before get device info");
      getDeviceInfo();
      //Serial.println("before set cursor");
      lcd.setCursor(0,1);
      //Serial.println("after set cursor");
      lcd.print("Getting device data");
    } else {
      //Serial.println(lastCommandLogId);
      if(lastCommandLogId == 0  && responseBuffer == "") {

        if(updateTimes[modeControlPoll] == 0 || millis() - updateTimes[modeControlPoll] > ci[POLLING_GRANULARITY] * 1000) {
          /*
          Serial.print( millis() - updateTimes[modeControlPoll]);
          Serial.print(" : ");
          Serial.print(updateTimes[modeControlPoll]);
          Serial.print(" : ");
          Serial.println(ci[POLLING_GRANULARITY] * 1000);
          */
          controlPoll();
        }
        if(updateTimes[modeWeather] == 0 || temperatureValue == -100 || millis() - updateTimes[modeWeather] > ci[WEATHER_UPDATE_INTERVAL] * 1000) { //get temperatures every ci[WEATHER_UPDATE_INTERVAL] seconds
          if(temperatureValue == -100) {
            lcd.setCursor(0,2);
            lcd.print("Getting weather data");
          }
          /*
          Serial.print( millis() - updateTimes[modeWeather]);
          Serial.print(" : ");
          Serial.print(updateTimes[modeWeather]);
          Serial.print(" : ");
          Serial.println(ci[WEATHER_UPDATE_INTERVAL] * 1000);
          */
          getWeatherData();
        }
        if (updateTimes[modePower] == 0 ||  batPercent == -1000 || millis() - updateTimes[modePower] >  ci[ENERGY_UPDATE_INTERVAL] * 1000) { //get values every energy_update_interval (maybe 69) seconds, alright!
          if(batPercent == -1000) {
            lcd.setCursor(0,3);
            lcd.print("Getting energy data");
          }
          /*
          Serial.print( millis() - updateTimes[modePower]);
          Serial.print(" : ");
          Serial.print(updateTimes[modePower]);
          Serial.print(" : ");
          Serial.println(ci[modePower] * 1000);
          */
          getEnergyInfo();
        } 
        if(updateTimes[modeDeviceSwitcher] == 0  || specialUrl != ""  || millis() - updateTimes[modeDeviceSwitcher] > ci[POLLING_GRANULARITY] * 1000) {
          //Serial.println("get form data");
          if(lastCommandLogId == 0) {
            /*
            Serial.print( millis() - updateTimes[modeDeviceSwitcher]);
            Serial.print(" : ");
            Serial.print(updateTimes[modeDeviceSwitcher]);
            Serial.print(" : ");
            Serial.println(ci[POLLING_GRANULARITY] * 1000);
            */
            getControlFormData();
          }
        }
        
      }
    }
    
  }

  if(lastCommandLogId > 0 || responseBuffer != "" || fastResponseBuffer != "") {
    if(outputMode == 3) { //the websocket output mode
      if(webSocket.isConnected() && fastResponseBuffer != "") {
        String outgoing = fastResponseBuffer;
        fastResponseBuffer = "";
        webSocket.sendTXT(outgoing);
        //have to handle websocket deferred command here
        if (deferredCommand && deferredCommand[0] != '\0') {
          yield();
          runCommand(deferredCommand, true);
          //normally i would think we should also delete deferredCommand, but in this case it always produces a restart
        }
        //lastCommandLogId = 0;//if we had a lastCommandLogId, zero it out. might need to revisit --we revisited and decided not to
      }
    } else {
      if(lastCommandLogId > 0) {
        String stringToSend = responseBuffer + "\n" + lastCommandLogId;
        if(consecutiveCommandOuts > 10) { //too many commandout; something bad happened with current command
          stringToSend = F("Command auto-aborted\n") +  String(lastCommandLogId);
          //Serial.println("....................");
          //Serial.println(stringToSend);
          consecutiveCommandOuts = 0;
        }
        String commandResponse = sendCommandOutput(stringToSend, "commandout");
        //Serial.print("COMMAND RESPONSE: ");
        //Serial.println(commandResponse);
        if(commandResponse != ""){
          responseBuffer = "";
          lastCommandLogId = 0;
          outputMode = oldOutputMode;
        }
      } else {
        responseBuffer = "";
      }
    }
  }
  doSerialCommands();
  server.handleClient(); 
  /*
  IPAddress weatherIp;
  IPAddress controlIp;
  maintainServerArp(weatherIp.fromString(weatherIpAddress));
  maintainServerArp(controlIp.fromString(controlIpAddress));  
  */
}

/////////////////////////////////////////////////////
void wiFiConnect() {
  if(WiFi.status() == WL_CONNECTED) {
    if(ci[DEBUG] > 1) {
      textOut(F("CONNECTED\n"));
    }
    return;
  }
  const int NUM_WIFI_CREDENTIALS = 3;
  unsigned long lastDotTime = 0;
  unsigned long lastOfflineReconnectAttemptTime = millis();
  bool connected = false;
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(false);
  WiFi.persistent(false);
  uint8_t validWiFiAttempts = 0;
  for (int attempt = 0; attempt < NUM_WIFI_CREDENTIALS; attempt++) {
    int ssidIndex = (currentWifiIndex + attempt) % NUM_WIFI_CREDENTIALS;
    const char* wifiSsid = cs[WIFI_SSID + ssidIndex * 2];
    const char* wifiPassword = cs[WIFI_PASSWORD + ssidIndex * 2];
    if (wifiSsid && wifiSsid[0] != '\0') {
      validWiFiAttempts++;
      if(ci[DEBUG] > 1) {
        textOut(F("\nAttempting WiFi connection to: ") +   String(wifiSsid) + "\n");
      }
      WiFi.disconnect(true);
      unsigned long disconnectTime = millis();
      // short wait for disconnect to take effect (non-blocking)
      while (millis() - disconnectTime < 250) {
        yield();
      }
      WiFi.begin(wifiSsid, wifiPassword);
      int wiFiSeconds = 0;
      bool initialAttemptPhase = true;
      lastOfflineReconnectAttemptTime = millis();
      while (WiFi.status() != WL_CONNECTED) {
        delay(5);
        unsigned long now = millis();
        // print dot every second
        if (now - lastDotTime >= 1000) {
          if(ci[DEBUG] > 1) {
            Serial.print(".");
          }
          lastDotTime = now;
          wiFiSeconds++;
        }
        // print asterisk and retry every 10 seconds
        if (now - lastOfflineReconnectAttemptTime > 10000) {
          WiFi.disconnect();
          WiFi.begin(wifiSsid, wifiPassword);
          lastOfflineReconnectAttemptTime = now;
          if(ci[DEBUG] > 1) {
            Serial.print("*");
          }
        }
        if (WiFi.status() == WL_NO_SSID_AVAIL) {
          if(ci[DEBUG] > 1) {
            Serial.printf("\nSSID not found: %s\n", wifiSsid);
          }
          break; // try next SSID
        }
        // timeout handling
        uint32_t wifiTimeoutToUse = ci[WIFI_TIMEOUT];
 
        if (wiFiSeconds > wifiTimeoutToUse) {
          if(ci[DEBUG] > 1) {
            textOut("");
            textOut(F("WiFi taking too long\n"));
          }
 
          if(ci[DEBUG] > 1) {
            textOut(F("trying another\n"));
          }
          wiFiSeconds = 1;
          initialAttemptPhase = false;
          break; // move to next SSID
        }
      }
      if (!initialAttemptPhase && wiFiSeconds > (ci[WIFI_TIMEOUT] / 2)) {
        offlineMode = true;
        haveReconnected = false;
        return;
      }
      yield(); // keep Wi-Fi background tasks alive
    }
    if (WiFi.status() == WL_CONNECTED) {
      connected = true;
      currentWifiIndex = (ssidIndex + 1) % NUM_WIFI_CREDENTIALS; // next SSID next time
      if(ci[DEBUG] > 1) {
        textOut(F("\nConnected to ") + (String)wifiSsid    + F(", IP: ") +  WiFi.localIP().toString());
        textOut("\n");
      }
      ipAddress = WiFi.localIP().toString();
      ourIpAddress = ipAddress;
      break;
    }
  }
  if (!connected) {
    if(validWiFiAttempts > 0) {
      if(ci[DEBUG] > 1) {
        textOut(F("\nAll WiFi attempts failed.\n"));
      }
    }
 
    //had required a FRAM_ADDRESS but perhaps not
    offlineMode = true;
    haveReconnected = false;
  } else {
    offlineMode = false;
    haveReconnected = true;
  }
}


///////////////////////////////////
//Functions that hit web endpoints
//////////////////////////////////

void getWeatherData() {
  const int httpGetPort = 80;
  String url;
  url = "/weatherdata";
  String retLine = endpointRequest("weather info", modeWeather, weatherIpAddress, url);
  String lineArray[1];
  String dataArray[3];
  splitString(retLine, '|', lineArray, 1);
  String firstLine = lineArray[0];
  splitString(firstLine, '*', dataArray, 3);
  //Serial.println(firstLine);
  oldTemperatureValue = temperatureValue;
  oldHumidityValue = humidityValue;
  oldPressureValue = pressureValue;
  temperatureValue = dataArray[0].toDouble();
  pressureValue = dataArray[1].toDouble();
  humidityValue = dataArray[2].toDouble();
}

void getDeviceInfo() { //goes on the internet to get the latest ip addresses of the various things to connect to. otherwise get them from like EEPROM
  String url;
  String remoteDatastring =  (String)ci[DEVICE_ID] + "*" + (String)ci[WEATHER_DEVICE] + "*" + (String)ci[CONTROL_DEVICE] + "*" + ci[SOLAR_READER_DEVICE];
  String encryptedStoragePassword = encryptStoragePassword(remoteDatastring);
  //url = String(cs[URL_GET]) + "?k2=" + encryptedStoragePassword + "&device_id=" + ci[DEVICE_ID] + "&mode=getdevicesnotimestamp&data=" +  remoteDatastring;
  url.reserve(256);
  url = cs[URL_GET];
  url += "?k2=";
  url += encryptedStoragePassword;
  url += "&device_id=";
  url += ci[DEVICE_ID];
  url += "&mode=getdevicesnotimestamp&data=";
  url += remoteDatastring;
  //we lost some lines in some sort of IDE screwup
  String retLine = endpointRequest("device info", -1, cs[HOST_GET], url);
  String storedDeviceJson = getStoredDeviceJson();
  retLine.trim();
  storedDeviceJson.trim();
  //Serial.println("----------------");
  //Serial.println(storedDeviceJson);
  //Serial.println(retLine);
  //Serial.println("----------------");
  if(retLine != "") {
    deviceJson = retLine;
  } else {
    deviceJson = storedDeviceJson;
  }
  //store retLine if it is different from stored.  Otherwise, use stored value
  if(retLine != storedDeviceJson && retLine != "") {
    if(ci[DEBUG] > 3) {
      textOut("Saving JSON to file\n");
    }
    saveStoredDeviceJson(retLine);
  } else {
    if(ci[DEBUG] > 3) {
      textOut("JSON on file matches server\n");
    }
  }
  //end of lost lines
  DeserializationError error = deserializeJson(deviceJsonBuffer, retLine);
  String ipAddress;
  String thisDeviceName;
  int thisDeviceId;
  bool ipFileUpdateNeeded = false;
  for(int i=0; i<deviceJsonBuffer["devices"].size(); i++) {
      ipAddress = (String)deviceJsonBuffer["devices"][i]["ip_address"];
      thisDeviceId = (int)deviceJsonBuffer["devices"][i]["device_id"];
      thisDeviceName = (String)deviceJsonBuffer["devices"][i]["name"];
      if(ci[DEBUG] > 6){
          textOut(ipAddress);
          textOut(": ");
          textOut(String(thisDeviceId));
          textOut("\n");
      }
      if(thisDeviceId == (int)ci[DEVICE_ID]){
        deviceName = thisDeviceName; //set the global deviceName -- allows us to show that info elsewhere
      }
      if(thisDeviceId == (int)ci[WEATHER_DEVICE]){
        if(weatherIpAddress != ipAddress){
          weatherIpAddress = ipAddress; 
          ipFileUpdateNeeded = true;
        }            
      } 
      if(thisDeviceId == (int)ci[CONTROL_DEVICE]){
        if(controlIpAddress != ipAddress){
          controlIpAddress = ipAddress; 
          ipFileUpdateNeeded = true;
        }
      }
      if(thisDeviceId == (int)ci[SOLAR_READER_DEVICE]){
        if(solarReaderIpAddress != ipAddress){
          solarReaderIpAddress = ipAddress; 
          ipFileUpdateNeeded = true;
        }
      }
  }
  if(ipFileUpdateNeeded) {
    saveIpInfo();
    textOut(F("IP file update succeeded\n"));
  } else {
    textOut(F("IP file unchanged\n"));
  }
}

void getControlFormData() {
  //Serial.print("control ip address:");
  //Serial.println(controlIpAddress);
  WiFiClient clientGet;
  bool actuallyJustADeviceStateToggle = false;
  String url;
  //Serial.print("SPECIAL URL: ");
  //Serial.println(specialUrl);
  if(specialUrl != "") {
    url =  (String)specialUrl;
    //specialUrl = "";
    actuallyJustADeviceStateToggle = true;
  } else {
    url =  (String)"/readLocalData";
  }
  String retLine = endpointRequest("get device_feature status", modeDeviceSwitcher, controlIpAddress, url);
  //if(!actuallyJustADeviceStateToggle) {
    updateScreen(retLine, menuBegin, false);   
  //}
}

void getEnergyInfo() { //goes on the internet to get the latest solar energy data for display.  but this can also hit a local endpoint instead
  String url;
  String remoteDatastring = (String)millis();
  String encryptedStoragePassword = encryptStoragePassword(remoteDatastring);
  if(ci[SOLAR_READER_DEVICE] < 1) { //if we don't have a local place to look up solar info, get it from the internet if possible
    url = String(cs[URL_GET]) + "?k2=" + (String)encryptedStoragePassword + "&device_id=" + ci[DEVICE_ID] + "&mode=getenergyinfo&data=" + remoteDatastring;
    String retLine = endpointRequest("power", modePower, cs[HOST_GET], url);
    String energyJson = (String)retLine.c_str();
    DeserializationError error = deserializeJson(energyJsonBuffer, energyJson);
    pvPower = (int)energyJsonBuffer["energy_info"]["pv_power"];
    batPower = (int)energyJsonBuffer["energy_info"]["bat_power"];
    batPercent = (int)energyJsonBuffer["energy_info"]["bat_percent"];
    loadPower = (int)energyJsonBuffer["energy_info"]["load_power"]; 
  } else {
    String retLine = endpointRequest("power", modePower, solarReaderIpAddress, "/readparsedserial");
    String parsedSerialItems[12];
    splitString(retLine, '*', parsedSerialItems, 16);
    //we will hardcode the locations in the array here, but ideally this would be coming from parsed data disposition
    batPercent = parsedSerialItems[0].toInt();
    loadPower = parsedSerialItems[1].toInt();
    pvPower = parsedSerialItems[2].toInt() + parsedSerialItems[3].toInt();
    batPercent = parsedSerialItems[4].toInt() / 100;
  }
}

void controlPoll() {
  String url;
  String remoteDatastring = weatherDataString(ci[SENSOR_ID], ci[SENSOR_SUB_TYPE], ci[SENSOR_DATA_PIN], ci[SENSOR_POWER_PIN], ci[SENSOR_I2C], NULL, 0, deviceName, nullptr, 0);;
  remoteDatastring += "||||||0*-1*0*" + ourIpAddress + "*1*1*0*0|" + joinPinMapValsOnDelimiter("*");
  String encryptedStoragePassword = encryptStoragePassword(remoteDatastring);
  String pollingMode = "getDeviceData";
  if(millis() - lastDataLogTime > ci[DATA_LOGGING_GRANULARITY] * 1000) {
     pollingMode = "savedata";
  } 
  url = String(cs[URL_GET]) + "?k2=" + (String)encryptedStoragePassword + "&device_id=" + ci[DEVICE_ID] + "&mode=" + pollingMode + "&data=" + urlEncode(remoteDatastring, true);
  
  String retLine = endpointRequest("control poll", modeControlPoll, cs[HOST_GET], url);
  if(retLine != "") {
    if(pollingMode == "savedata") {
      lastDataLogTime = millis(); //update the global
    }
    char buffer[128];
    strncpy(buffer, retLine.c_str(), sizeof(buffer) - 1);
    //Serial.println("^^^^^^^^^^^^^^^^^^");
    //Serial.println(retLine);
    setLocalHardwareToServerStateFromNonJson(buffer);
    char bangPieces[3][60];
    splitStringToCharArrays(buffer, '!', bangPieces, 3);
    lastCommandLogId = atoi(bangPieces[2]);
    runCommand(bangPieces[1], false);
  }
}


String  sendCommandOutput(String stringToSend, String modeType){
  String returnValue;
  String url; 
  url.reserve(256);
  String encryptedStoragePassword = encryptStoragePassword(stringToSend);
  url = cs[URL_GET];
  url += "?k2=";
  url += encryptedStoragePassword;
  url += "&device_id=";
  url += ci[DEVICE_ID];
  url += "&mode=" + modeType + "&data=";
  url += urlEncode(stringToSend, true);
  returnValue = endpointRequest("command out", -1, cs[HOST_GET], url);
  if(returnValue != "") {
    if(returnValue.indexOf("\"error\"") < 0) {
      return returnValue;
    }
  }
  return "";
}

String endpointRequest(String returnedType, int requestMode, String host, String url) {
  if (lastCommandLogId > 0 ) { 
    if (requestMode > -1){
      return "";
    }
  }
  lastDidSomething = millis();
  if(ci[DEBUG] > 3) {
     textOut(F("------Attempting ") + returnedType + " at " + host + "...\n");
     if(specialUrl != "") {
      textOut(F("---------Special URL: ") + specialUrl + "...\n");
     }
  }
  if(host == "") { //we have a fundamental problem, so just say we did the thing and quit so we don't keep retrying
    updateTimes[requestMode] = millis();
    if(ci[DEBUG] > 1) {
     textOut(F("Server for ") + returnedType + F(" not found!\n"));
    }
    return "";
  }
    
  
  WiFiClient clientGet;
  /*
  Serial.print(returnedType);
  Serial.print(": ");
  Serial.print(lastCommandLogId);
  Serial.print(": ");
  Serial.println(outputMode);
  */
  bool success = false;
  int attempts = 0;
  clientGet.setTimeout(1500);
  String retLine = "";
  IPAddress targetIP;
  bool isIp = targetIP.fromString(host);
  //refreshArp(targetIP); //had unreliability using an ESP8266 locally as a server
  while(attempts < ci[CONNECTION_RETRY_NUMBER]) {
    attempts++;
    bool connected = isIp ? clientGet.connect(targetIP, 80) : clientGet.connect(host.c_str(), 80);
    if (connected) {
        break;
    }
    clientGet.stop();
    yield();
    delay(attempts * 30);
  }
  if (attempts >= ci[CONNECTION_RETRY_NUMBER]) {
    if(ci[DEBUG] > 3) {
      /*
      Serial.println("before diag");
      // --- DIAGNOSTIC PING TEST ---
      bool okTarget = nativePing(targetIP);
      bool okGateway = nativePing(WiFi.gatewayIP());
      Serial.printf("DIAG -> Ping %s: %s | Ping Gateway (%s): %s\n",
      host.c_str(), okTarget ? "OK" : "FAIL",
      WiFi.gatewayIP().toString().c_str(), okGateway ? "OK" : "FAIL");
      Serial.println("after diag");
      */
      textOut(returnedType + F(" connection failed\n"));
      
    }
    clientGet.stop();
    return "";
  } else {
      if(ci[DEBUG] > 2) {
        textOut(url);
        textOut("\n");
        
        textOut("Connection tries: ");
        textOut(String(attempts));
        textOut("\n");
      }
      clientGet.println("GET " + url + " HTTP/1.1");
      clientGet.print("Host: ");
      clientGet.println(host.c_str());
      clientGet.println("User-Agent: ESP8266/1.0");
      clientGet.println("Accept-Encoding: identity");
      clientGet.println("Connection: close");
      clientGet.println();
     unsigned long timeoutP = millis();
     while (clientGet.available() == 0) {
       yield();
       /*
       if (millis() - timeoutP > 10000) {
        if(clientGet.connect(cs[HOST_GET], 80)){
         clientGet.println("GET / HTTP/1.1");
         clientGet.print("Host: ");
         clientGet.println(host.c_str());
         clientGet.println("User-Agent: ESP8266/1.0");
         clientGet.println("Accept-Encoding: identity");
         clientGet.println("Connection: close\r\n\r\n");
        }//if (clientGet.connect(
        //clientGet.stop();
        break;
       } //if( millis() -
       */  
     }
 
    delay(microDelay); //see if this improved data reception. OMG IT TOTALLY WORKED!!!
    while(clientGet.available()){
      retLine = clientGet.readStringUntil('\r');//when i was reading string until '\n' i didn't get any JSON most of the time!
      retLine.trim();
      if(retLine.charAt(0) == '{') {
        if(ci[DEBUG] > 3) {
          textOut(returnedType + F(" JSON: "));
          textOut(retLine);
          textOut("\n");
        }
        if(requestMode != modeWeather && requestMode != modePower  || (requestMode == modePower && ci[SOLAR_READER_DEVICE] < 1)){
          if(retLine.indexOf("\"error\"") < 0) {
            success = true;
            specialUrl = "";
            break;
          }
        }
      } else if(retLine.indexOf('*') > 0) {
        if(requestMode == modeWeather || (requestMode == modePower && ci[SOLAR_READER_DEVICE] > 0)){
          success = true;
          if(ci[DEBUG] > 4) {
            textOut(returnedType + F(" delimited data: "));
            textOut(retLine);
            textOut("\n");
          }
          break;
        }
      }
      /*
      else if (retLine.charAt(0) == '|' || retLine.charAt(0) == '!' ) {
          success = true;
          //instant commands coming from the backend will have a commandId set to -2.  the absolute value of that, 2, ends up being the outputMode
          if(retLine.charAt(0) != '!') {
            //retLine = retLine.substring(1); //i am dubious, but the command strings are coming in beginning with "|!"
          }
          //Serial.print(returnedType + " delimited data for command: ");
          //Serial.println(retLine);
          int len = retLine.length();
          char *buf = (char*)malloc(len + 1);
          memcpy(buf, retLine.c_str(), len);
          buf[len] = '\0';
          char *line = buf;
      
          if (ci[DEBUG] > 4) {
            textOut(F("delimited data: "));
            textOut(String(retLine));
            textOut("\n");
          }
          // split in-place on '!'
          char *parts[3] = {0};
          int part = 0;
          parts[part++] = line;
          if (ci[DEBUG] > 12) {
            textOut(F("before line parse loop\n"));
          }
          for (char *p = line; *p && part < 3; p++) {
            yield();
            if (*p == '!') {
              *p = '\0';
              parts[part++] = p + 1;
            }
          }
          if (lastCommandLogId == 0 && part > 2) {
            lastCommandLogId = strtoul(parts[2], NULL, 10);
            if (lastCommandLogId > 0) {
              //canSleep = false;
              //deferredCanSleep = true;
            //} else if (deferredCanSleep) {
              //canSleep = true;
              //deferredCanSleep = false;
            }
            // build "!command" WITHOUT String
            char cmdBuf[128];
            cmdBuf[0] = '!';
            strncpy(cmdBuf + 1, parts[1] ? parts[1] : "", sizeof(cmdBuf) - 2);
            cmdBuf[sizeof(cmdBuf) - 1] = '\0';
            Serial.println("1:---------------------");
            Serial.println(cmdBuf);
            runCommand(cmdBuf, false);
            break;
          }
          
      } 
      */
      else {
        if(ci[DEBUG] > 4) {
           textOut(returnedType +  F(" non-JSON line returned: "));
           textOut(retLine);
           textOut("\n");
        }
      }
    }
  }  
  if(requestMode > -1 && success) {
    updateTimes[requestMode] = millis();
  }
  clientGet.stop();
  /*
  Serial.print("Mode?: ");
  Serial.print(requestMode);
  Serial.print("Success?: ");
  Serial.println(success);
  */
  //Serial.print("LINE!!!!?: ");
  //Serial.println(retLine);
  return retLine;
}

bool hardwareControlStringInvalid(const char *str) {
  while (*str) {
    char c = *str;

    bool isValid =
      (c >= 'A' && c <= 'Z') ||   // uppercase
      (c >= 'a' && c <= 'z') ||   // lowercase
      (c >= '0' && c <= '9') ||   // digits
      (c == '*') ||
      (c == ' ') ||
      (c == '.') ||
      (c == ',') ||
      (c == '-') ||
      (c == '!');
    if (!isValid) {
      return true; // found a forbidden character
    }

    str++;
  }

  return false; // all characters are acceptable citizens
}

//if the backend sends too much text data at once, it is likely to get gzipped, which is hard to deal with on a microcontroller with limited resources
//so a better strategy is to send double-delimited data instead of JSON, with data consistently in known ordinal positions
//thereby making the data payloads small enough that the server never gzips them
//i've made it so the ESP8266 can receive data in either format. it takes the lead on specifying which format it prefers
//but if it misbehaves, i can force it to be one format or the other remotely 
void setLocalHardwareToServerStateFromNonJson(char *nonJsonLine) {
    if (ci[POLLING_SKIP_LEVEL] < 15) {
        return;
    }
    static int limitCursor = 1;
    if (limitCursor > 11) {
        limitCursor = 1;
    }
    int pinNumber = 0;
    int value = -1;
    int canBeAnalog = 0;
    int serverSaved = 0;

    char friendlyPinName[50];
    char nonJsonPinArray[12][60];
    char nonJsonDatum[64];
    char nonJsonPinDatum[5][60];

    char pinIdCopy[50];
    char i2c = 0;

    splitStringToCharArrays(nonJsonLine, '|', nonJsonPinArray, 12);

    int beginLoop = 1;
    int endLoop = 12;

    if (ci[POLLING_SKIP_LEVEL] == 16) {
        beginLoop = limitCursor;
        endLoop = limitCursor + 1;
        limitCursor++;
    }

    int foundPins = 0;
    int initialPinMapSize = pinMap.size();
    if(ci[DEBUG] == 7) {
      textOut(F("before hardware loop\n"));
    }
    for (int i = beginLoop; i < endLoop; i++) {
        yield();
        if(ci[DEBUG] == 7) {
          textOut(String(i));
        }
        strncpy(nonJsonDatum, nonJsonPinArray[i], sizeof(nonJsonDatum) - 1);
        if(ci[DEBUG] == 7) {
          textOut(":");
          //textOut(nonJsonDatum);
        }
        nonJsonDatum[sizeof(nonJsonDatum) - 1] = '\0';
        if(ci[DEBUG] == 7) {
          textOut("+");
        }
        if (!strchr(nonJsonDatum, '*')){
          continue;
        }

        if(hardwareControlStringInvalid(nonJsonDatum)) { //this will handle almost any junked up control string
          continue;
        }

        if(i > 8) {
          //anomalyLog(String(nonJsonDatum));
          //Serial.println("\n~" + String(nonJsonDatum) + "~");
        }
        if(ci[DEBUG] == 7) {
          textOut("*");
        }

        splitStringToCharArrays(nonJsonDatum, '*', nonJsonPinDatum, 5);
        if(ci[DEBUG] == 7) {
          textOut("|");
        }
        yield();

        // ----------------------------
        // SAFE COPY (DO NOT MUTATE ORIGINAL)
        // ----------------------------
        if(ci[DEBUG] == 7) {
          textOut("-");
        }
        //copies nonJsonPinDatum[1] to pinIdCopy:
        strncpy(pinIdCopy, nonJsonPinDatum[1], sizeof(pinIdCopy) - 1);
        if(ci[DEBUG] == 7) {
          textOut("=");
        }
        pinIdCopy[sizeof(pinIdCopy) - 1] = '\0';
        if(ci[DEBUG] == 7) {
          textOut("^");
        }
        char *dotPos = strchr(pinIdCopy, '.');
        if (dotPos) {
            *dotPos = '\0';
            i2c = atoi(pinIdCopy);
            pinNumber = atoi(dotPos + 1);
        } else {
            i2c = 0;
            pinNumber = atoi(pinIdCopy);
        }
        if(ci[DEBUG] == 7) {
          textOut("$");
        }
        value = atoi(nonJsonPinDatum[2]);
        /*
        textOut(String(nonJsonDatum));
        textOut("; ");
        textOut(String(nonJsonPinDatum[2]));
        textOut("?=");
        textOut(String(pinNumber));
        textOut(":");
        textOut(String(value));
        textOut("\n");
        */
        canBeAnalog = atoi(nonJsonPinDatum[3]);
        serverSaved = atoi(nonJsonPinDatum[4]);
        if(ci[DEBUG] == 7) {
          textOut("@");
        }
        strncpy(friendlyPinName, nonJsonPinDatum[0], sizeof(friendlyPinName) - 1);
        friendlyPinName[sizeof(friendlyPinName) - 1] = '\0';

        // ----------------------------
        // IMPORTANT: KEEP ORIGINAL KEY EXACTLY AS BEFORE
        // ----------------------------
        char *rawKey = nonJsonPinDatum[1];

        pinName[foundPins] = friendlyPinName;
        pinList[foundPins] = rawKey;
        if(ci[DEBUG] == 7) {
          textOut("#");
        }
        // ----------------------------
        // SAFE MAP ACCESS (NO operator[] INSERT SIDE EFFECTS)
        // ----------------------------
        int existingValue = -1;
        auto it = pinMap.find(rawKey);
        if (it != pinMap.end()) {
            existingValue = it->second;
        }
        if(ci[DEBUG] == 7) {
          textOut("(");
        }
        if (!localSource || serverSaved == 1) {
            if (serverSaved == 1) {
                localSource = false;
            } else {
              /*
                Serial.print("[");
                Serial.print(nonJsonPinDatum[1]);
                Serial.println("]");
                Serial.print(pinMap.size());
                Serial.print(" ");
                */
                auto it = pinMap.find(rawKey);
                if(ci[DEBUG] == 7) {
                  textOut("[");
                }
                
                pinMap.erase(rawKey);
                if(strlen(rawKey) < 8 && (it != pinMap.end()  || initialPinMapSize==0)) { //only insert if initialPinMapSize is 0 or pinMap key was found
                  pinMap.insert({rawKey, value});
                }
                if(ci[DEBUG] == 7) {
                  textOut("]");
                }
                //Serial.println(pinMap.size());
            }
        }
        if(ci[DEBUG] == 7) {
          textOut(")");
        }
        //where we actually change GPIO states on both master and any slaves, but only if there has been an actual change
        /*
        textOut(String(i2c));
        textOut(".");
        textOut(String(pinNumber));
        textOut(": ");
        textOut(String(existingValue));
        textOut("?=");
        textOut(String(value));
        textOut("\n");
        */
        if (existingValue != value || resendSlavePinInfo) {
            if (i2c > 0) {
                if(ci[DEBUG] == 7) {
                  textOut(F("before setting slave hardware\n"));
                }
                setPinValueOnSlave(i2c, (char)pinNumber, (char)value);
            } else {
                //textOut("----------------------------------\n");
                //textOut(String(pinNumber));
                //textOut("\n");
                pinMode(pinNumber, OUTPUT);
                if(ci[DEBUG] == 7) {
                  textOut(F("before setting local hardware\n"));
                }
                if (canBeAnalog) {
                    analogWrite(pinNumber, value);
                } else {
                    digitalWrite(pinNumber, value > 0 ? HIGH : LOW);
                }
            }
        }

        foundPins++;
    }
    if(ci[DEBUG] == 7) {
      textOut(F("about to leave the hardware setting function\n"));
    }
    resendSlavePinInfo = false;
    pinTotal = foundPins;
}




///////////////////////////////////
///screen, etc///////////////////
////////////////////////////////

void backlightOn() {
  lcd.backlight();
  backlightOnTime = millis();
}

void backlightOff() {
  lcd.noBacklight();
}

void updateScreen(String json, char startLine, bool withInit) { //handles the display of everything
  bool clearScreen = true;
  disableInterrupts();
  allowInterrupts = false;
  bool showTimingDebugInfo = false;

  if(messageOnDisplay != "") { //if there is a message, do not update screen
    return;
  }
  if(clearScreen) {
    lcd.clear();
  }
  char buffer[12];
  if(currentMode == modeWeather) {
    char directionIndication = ' ';
    char format[] = "%7.2f";
    lcd.setCursor(0, 0);
    lcd.print("Current Weather");
    if (oldTemperatureValue == -100) { //this condition a proxy for there being no old weather data
      directionIndication = ' ';
    } else if(oldTemperatureValue-temperatureValue > ci[TEMPERATURE_DELTA_REPONSIVENESS]) {//we want a change in temperature to be at least as big as temperature_delta_for_change to produce a change arrow
      directionIndication  = 'v';
    } else if (oldTemperatureValue-temperatureValue < -ci[TEMPERATURE_DELTA_REPONSIVENESS]) {
      directionIndication  = '^';
    } else {
      directionIndication  = '=';
    }
    lcd.setCursor(19, 1);
    lcd.print(directionIndication);
    lcd.setCursor(0, 1);
    sprintf(buffer, format, temperatureValue * 1.8 +32);
    lcd.print(buffer);
    lcd.setCursor(13, 1);
    lcd.print("deg F");
    if (oldTemperatureValue == -100) { //this condition a proxy for there being no old weather data
      directionIndication = ' ';
    } else if(oldPressureValue - pressureValue > ci[PRESSURE_DELTA_REPONSIVENESS]) {//we want a change in pressure to be at least as big as pressure_delta_for_change to produce a change arrow
      directionIndication  = 'v';
    } else if (oldPressureValue - pressureValue < -ci[PRESSURE_DELTA_REPONSIVENESS]) {
      directionIndication  = '^';
    } else {
      directionIndication  = '=';
    }
    lcd.setCursor(19, 2);
    lcd.print(directionIndication);  
    lcd.setCursor(0, 2);
    sprintf(buffer, format, pressureValue);
    lcd.print(buffer);
    lcd.setCursor(13, 2);
    lcd.print("mm Hg");
    if (oldTemperatureValue == -100) { //this condition a proxy for there being no old weather data
      directionIndication = ' ';
    } else if(oldHumidityValue - humidityValue > ci[HUMIDITY_DELTA_REPONSIVENESS]) { //we want a change in humidity to be at least as big as humidity_delta_for_change to produce a change arrow
      directionIndication  = 'v';
    } else if (oldHumidityValue - humidityValue < -ci[HUMIDITY_DELTA_REPONSIVENESS]) {
      directionIndication  = '^';
    } else {
      directionIndication  = '=';
    }
    lcd.setCursor(19, 3);
    lcd.print(directionIndication);
    lcd.setCursor(0, 3);
    sprintf(buffer, format, humidityValue);
    lcd.print(buffer);
    lcd.setCursor(13, 3);
    lcd.print("% rel");
    if(showTimingDebugInfo) {
      lcd.setCursor(17, 0);
      lcd.print((millis() - updateTimes[modeWeather])/1000);
    }
  } else if(currentMode == modePower) {
    char format[] = "%6d";
    lcd.setCursor(0, 0);
    lcd.print("Solar: ");
    sprintf(buffer, format, pvPower);
    lcd.setCursor(12, 0);
    lcd.print(buffer);
    lcd.setCursor(19, 0);
    lcd.print("w");
    lcd.setCursor(0, 1);
    lcd.print("Load: ");
    lcd.setCursor(12, 1);
    sprintf(buffer, format, loadPower);
    lcd.print(buffer);
    lcd.setCursor(19, 1);
    lcd.print("w");
    lcd.setCursor(0, 2);
    lcd.print("Battery: ");
    lcd.setCursor(12, 2);
    sprintf(buffer, format, batPercent);
    lcd.print(buffer);
    lcd.setCursor(19, 2);
    lcd.print("%");
    lcd.setCursor(0, 3);
    if(batPower < 0) {
      lcd.print("Charging: ");
    } else {
      lcd.print("Draining: "); 
    }
    lcd.setCursor(12, 3);
    sprintf(buffer, format, abs(batPower));
    lcd.print(buffer);
    lcd.setCursor(19, 3);
    lcd.print("w");
    if(showTimingDebugInfo) {
      lcd.setCursor(10, 0);
      lcd.print((millis() - updateTimes[2])/1000);
    }
  } else {
    if(specialUrl != "") {
      allowInterrupts = true;
      enableInterrupts();
      return;
    }
    allowInterrupts = true;
    if(withInit == true) {
      menuBegin = 0;
      menuCursor = 0;
    }
    if(startLine == 0){
      menuBegin = 0;
    }
    
    int value = -1;
    int serverSaved = 0;
    String friendlyPinName = "";
    String id = "";
    if(json != "") {
      DeserializationError error = deserializeJson(jsonBuffer, json);
    }
    if(jsonBuffer["device"]) { //deviceName is a global
      //deviceName = (String)jsonBuffer["device"]; //yeah do not do this
    }
    char * nodeName="pins";
    if(jsonBuffer[nodeName]) {
      char totalShown = 0;
      totalMenuItems = jsonBuffer[nodeName].size();
      for(int i=0; i<jsonBuffer[nodeName].size(); i++) {
        if(i >= startLine && totalShown < totalScreenLines) {
          lcd.setCursor(0, i - startLine);
          friendlyPinName = (String)jsonBuffer[nodeName][i]["name"];
          //Serial.println(friendlyPinName);
          value = (int)jsonBuffer[nodeName][i]["value"];
          id = (String)jsonBuffer[nodeName][i]["id"];
          if(i == menuCursor) {
            lcd.print(">");
          } else {
            lcd.print(" ");
          }
          if(value == 1) {
            lcd.print("*" + friendlyPinName.substring(0, 18));
          } else {
            lcd.print(" " + friendlyPinName.substring(0, 18));
          }
          totalShown++; 
        }
      }
    }
    //Serial.print("\ntotal menu items:");
    //Serial.println((int)totalMenuItems);
    if(showTimingDebugInfo) {
      lcd.setCursor(17, 0);
      lcd.print((millis() - updateTimes[0])/1000);
    }
  }
  allowInterrupts = true;
  enableInterrupts();
}

void moveCursorUp(){
  if(currentMode != modeDeviceSwitcher) {
    //Serial.print("MODE WRONG: ");
    //Serial.println(currentMode);
    return;
  }
  if(ci[DEBUG] > 12) {
    textOut(F("up: "));
    textOut((String)menuCursor);
    textOut("\n");
  }

  if(menuCursor > totalScreenLines - 1) {
    lcd.setCursor(0, totalScreenLines - 1);
  } else {
    lcd.setCursor(0, menuCursor);
  }
  lcd.print(" ");
  if(menuBegin > 0) {
    //scroll screen up:
    menuBegin--;
    menuCursor--;
    updateScreen("", menuBegin, false);
  } else {
    menuCursor--;
    if(menuCursor < 0  || menuCursor > 250) {
      if(ci[DEBUG] > 12) {
        textOut(F(" less than zero "));
        textOut((String)menuCursor);
        textOut("\n");
      }
      menuCursor = 0;
    }
    updateScreen("", menuBegin, false);
  }
  if(menuCursor == totalScreenLines) {
    //menuCursor = totalScreenLines - 1;
  }
  //lcd.setCursor(0, menuCursor);
  lcd.setCursor(0, (menuCursor - menuBegin));
  lcd.print(">");
  if(ci[DEBUG] > 12) {
    textOut((String)menuCursor);
    textOut("\n");
  }
}

void moveCursorDown(){
  if(currentMode != modeDeviceSwitcher) {
    return;
  }
  if(ci[DEBUG] > 12) {
    textOut("up: ");
    textOut((String)menuCursor);
    textOut("\n");
  }
  lcd.setCursor(0, menuCursor);
  lcd.print(" ");
  menuCursor++;
  if(menuCursor > totalMenuItems-1) {
    menuCursor = totalMenuItems-1;
  }
  if(menuCursor > totalScreenLines - 1) {
    //scroll screen up:
    menuBegin = menuCursor-(totalScreenLines - 1);
    if(ci[DEBUG] > 12) {
      textOut(F(" Menu begin: "));
      textOut((String)menuBegin);
      textOut("\n");
    }
    updateScreen("", menuBegin, false);
    lcd.setCursor(0, totalScreenLines - 1);
  } else {
    updateScreen("", menuBegin, false);
    lcd.setCursor(0, menuCursor);
  }
  lcd.print(">");
  if(ci[DEBUG] > 12) {
    textOut((String)menuCursor);
    textOut("\n");
  }
}

void toggleDevice(){
  if(currentMode == modeWeather) { //reboot the system if toggle is hit while we're looking at weather
    rebootEsp();
  }
  if(currentMode != modeDeviceSwitcher) {
    return;
  }
  if(ci[DEBUG] > 12) {
    textOut("TOGGLE");
    textOut((String)menuCursor);
    textOut("\n");
  }
  //updateScreen("", menuBegin, false);
  //lcd.setCursor(0,0);
  //lcd.print("Saving...");
  if(menuCursor > totalScreenLines - 1) {
    lcd.setCursor(0, totalScreenLines - 1);
    //Serial.print(totalScreenLines - 1);
  } else {
    lcd.setCursor(0, menuCursor);
     //Serial.print(menuCursor);
  }
  //Serial.print(" for menu item: ");
  if(getPinValue(menuCursor) == 0) {
    lcd.print(">*");
    sendDataToController(menuCursor, 1);
  } else {
    lcd.print("> ");
    sendDataToController(menuCursor, 0);
  }
  //Serial.println((int)menuCursor);
  
}

void advanceMode() {
  modeCursor++;
  if(modeCursor >= 3) { //mode 3 isn't used in the menu system
    modeCursor = 0; 
  }
  currentMode = modes[modeCursor];
  if(ci[DEBUG] > 12) {
    textOut("current mode: ");
    textOut((String)currentMode);
    textOut("\n");
  }
  updateScreen("", menuBegin, false);
}
 
void buttonPushed() {
  //Serial.print("button pushed ");
  //Serial.println(allowInterrupts);
  messageOnDisplay = "";
  if(!allowInterrupts) {
    return;
  }
  backlightOn();
  disableInterrupts();
  boolean skipButtonFunction = false;
  if(lastTimeButtonPushed == 0 || millis() - lastTimeButtonPushed > 150) { //150 millisecond debounce
    lastTimeButtonPushed = millis();
  } else {
    //too soon, so debounce!
    skipButtonFunction = true;
  }
  timeOutForServerDataUpdates = millis();
  volatile int val;
  volatile int hardwarePinNumber;
  //backlightOn();
  for(volatile char i=0; i<buttonNumber; i++) {
    hardwarePinNumber = buttonPins[i];
    val = digitalRead(hardwarePinNumber);
    if(val == 1) {
      //Serial.print("Button: ");
      //Serial.println((String)(i + 48)); //show it as a number
      if(millis() - backlightOnTime > ci[BACKLIGHT_TIMEOUT] * 1000) {
        skipButtonFunction = true; //if we're in LCD blackout, don't do button function, just turn on backlight
      }
      
      if(!skipButtonFunction){
        if(hardwarePinNumber == buttonUp) {
          //Serial.println("up");
          moveCursorUp();
        }
        if(hardwarePinNumber == buttonDown) {
          //Serial.println("down");
          moveCursorDown();
        }
        if(hardwarePinNumber == buttonChange) {
          toggleDevice();
        }
        if(hardwarePinNumber == buttonMode) {
          advanceMode();
        }
      }
    }
  }
  enableInterrupts();
}

void disableInterrupts(){
  for(char i=0; i<buttonNumber; i++) {
    detachInterrupt(digitalPinToInterrupt(buttonPins[i]));
  }
}

void enableInterrupts(){
   for(char i=0; i<buttonNumber; i++) {
    pinMode(buttonPins[i], OUTPUT);
    attachInterrupt(digitalPinToInterrupt(buttonPins[i]), buttonPushed, RISING);
  }
}

char getPinValue(char ordinal) {
  char * nodeName="pins";
  char value = -1;
  if(jsonBuffer[nodeName]) {
    for(int i=0; i<jsonBuffer[nodeName].size(); i++) {
      value = (int)jsonBuffer[nodeName][i]["value"];
      if(ordinal == i) {
        return value;
      }
    }
  }
  return 0;
}

void sendDataToController(char ordinal, char value) {
  char * nodeName="pins";
  String id = "";
  if(jsonBuffer[nodeName]) {
    for(int i=0; i<jsonBuffer[nodeName].size(); i++) {
      id = (String)jsonBuffer[nodeName][i]["id"];
      if((int)ordinal == i) {
        //we just snag one of the updates and use it to send data to the remote controller
        specialUrl =  (String)"/writeLocalData?id=" + id + "&on=" + (int)value + "&ipaddress=" + ourIpAddress;
      }
    }
  }
}

void rebootEsp() {
  Serial.println("Rebooting ESP");
  backlightOn();
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Forced to restart...");
  ESP.restart();
}



//////////////////////////////

void stopWebSocket(){
  //lastGoodKey = "";
  if(outputMode == 3) {
    responseBuffer = fastResponseBuffer; //anything heading to the output now has to take the responseBuffer route
    fastResponseBuffer = "";
    //Serial.println("OUTPUTMODE CHANGEO1: " + String(outputMode) + " TO " + String(oldOutputMode));
    outputMode = oldOutputMode;
    lastTimeOutputModeChanged = millis();

    //Serial.println("---------------");
    //Serial.println(outputMode);
    saveCommandState(0, 0, 0, 0);
  }
  webSocket.disconnect();
}

void startWebSocket(int origin){
  //origin only for debugging
  if(ci[DEBUG] > 2) {
    Serial.println(F("Origin: ") + String(origin));
  }
  //if we have a pending lastCommandLogId we need to stay out of here
  if(lastCommandLogId > 0) {
    return;
  }

  if(outputMode != 3) {
    oldOutputMode = outputMode;
    //oldOutputMode = 0;
    lastTimeOutputModeChanged = millis();
    //Serial.println("OUTPUTMODE CHANGEO2: " + String(outputMode) + " TO " + String(3));
  }
  outputMode = 3;
  if(webSocket.isConnected()) {
    return;
  }
  saveCommandState(0, VERSION, -3, 0);
  wiFiConnect();
 
  char socketUrl[128];
  snprintf(
    socketUrl,
    sizeof(socketUrl),
    "/?k2=%s&type=device&device_id=%d",
    lastGoodKey.c_str(),
    ci[DEVICE_ID]
  );

  if(ci[DEBUG] > 1) {
    Serial.println(socketUrl);
  }
  webSocket.begin(cs[HOST_GET], 8080, socketUrl);
}

 

 


///////////////////////////////////////////////
//command functions
///////////////////////////////////////////////
#define CFG_REQ_FS        0b00000001
#define CFG_REQ_SLAVE     0b00000010
#define CFG_REQ_FRAM      0b00000100
#define CFG_REQ_RTC       0b00001000
///////////////////////////////
#define CFG_REQ_IR        0b00010000
#define CFG_UNUSED_1      0b00100000
#define CFG_DISP_REQ      0b01000000
#define CFG_REQ_DEFER     0b10000000
  
void runCommand(const char * commandText, bool deferred){
  //can change the default values of some config data for things like polling
  //dumpMemoryStats(99);
  //return;
  String command;
  int commandId;
  String commandData;
  String commandArray[4];
  int latency;
  //first get rid of the first character, since all it does is signal that we are receiving a command:
  const char* cmd = commandText;
  if(cmd[0] == '!') {
    cmd++;
  }
  splitString(cmd, '|', commandArray, 3);
  commandId = commandArray[0].toInt();
  command = commandArray[1];
  commandData = commandArray[2];
 
  latency = commandArray[3].toInt();
 
  //Serial.println(commandId);
  if(commandId < -1) {
    /*
      Serial.println("***********");
      Serial.print(oldOutputMode);
      Serial.print(" ");
      Serial.println(outputMode);
     */
    //this can occasionally switch us to fast commmand mode simply by sending a command
    if(outputMode != abs(commandId)) {
      oldOutputMode = outputMode;
      lastTimeOutputModeChanged = millis();
      /*
      Serial.print("Changing outputmode from ");
      Serial.print(outputMode);
      Serial.print(" to ");
      Serial.println(abs(commandId));
      */
      //Serial.println("OUTPUTMODE CHANGEO5: " + String(outputMode) + " TO " + String(abs(commandId)));
      outputMode = abs(commandId);
    }
    /*
      Serial.print(oldOutputMode);
      Serial.print(" ");
      Serial.println(outputMode);
      */
  }
  String* results[4];
  int resultCount;
  command.trim();
  if(commandId) {
    //Serial.println("------------");
    //Serial.println(command);
    handleCommand(command, deferred);
    if(!deferred && (commandRequiresDeferment(command))) {
      //Serial.println("--------+"  + command + "*-----");
      notYetDeferred(commandText, commandId, (int32_t)(command.indexOf(F("update firmware"))>-1));
    }
    command = "";
  
  }
}

void handleCommand(String input, bool deferred) {
  String results[5];
  int resultCount = 0;
  if (input == "") {
    return;
  }
  int commandNumber = commandCount;//from global//sizeof(commands) / sizeof(commands[0]);
  for (int i = 0; i < commandNumber; i++) {
    yield();
    if (parseCommand(input, commands[i].name, results, resultCount, commands[i].maxArgs)) {
      uint8_t cfg = commands[i].configuration;
      // ?? Capability checks
      if ((cfg & CFG_REQ_RTC) && !(ci[RTC_ADDRESS] > 0)) {
        textOut(F("Error: RTC capability required\n"));
        return;
      }
      if ((cfg & CFG_REQ_FRAM) && !(ci[FRAM_ADDRESS] > 0)) {
        textOut(F("Error: FRAM capability required\n"));
        return;
      }
      if ((cfg & CFG_REQ_SLAVE) && !(ci[SLAVE_I2C] > 0)) {
        textOut(F("Error: Slave capability required\n"));
        return;
      }
      if ((cfg & CFG_REQ_IR) && !(ci[IR_PIN] > -1)) {
        textOut(F("Error: IR capability required\n"));
        return;
      }
      if (cfg & CFG_DISP_REQ && !(ci[DISPLAY_ADDRESS] > -1)) {
        textOut(F("Error: Local display required\n"));
        return;
      }
      
      /*
      // ? Deferred requirement check (if you want it enforced)
      if ((cfg & CFG_REQ_DEFER) && !deferred) {
        textOut(F("Error: Command must be deferred\n"));
        return;
      }
      */
      // ? All checks passed, execute
      commands[i].handler(results, resultCount, deferred);
      return;
    }
  }
  textOut(F("Command '") + input + F("' does not exist\n"));
}

void notYetDeferred(const char * commandText, int commandId, int commandType){
  //Serial.println("^^^^^^^^^^^^^^");
  //Serial.print(lastCommandLogId);
  //Serial.print(" $ ");
  //Serial.println(commandId);
  if(lastCommandLogId > 0 || commandId <0) {
    saveCommandState(lastCommandLogId, VERSION, commandId, commandType);
  }
  String command;
  if (commandText == nullptr) {
    return;
  }
  size_t len = strlen(commandText);
  if (deferredCommand != nullptr) {
    delete[] deferredCommand;
  }
  deferredCommand = new char[len + 1];  // +1 for null terminator
  strcpy(deferredCommand, commandText);
  if(commandId == -1) {
    //our command is via serial, so handle deferred commands immediately
    runCommand(deferredCommand, true);
  }
  return;
}

bool parseCommand(const String& input, const String& command, String* results, int& resultCount, int maxResults) {
    resultCount = 0;
    String s = input;
    s.trim();
    // Check if it starts with the command
    if (!s.startsWith(command)) {
        return false;
    }
    // Remove the command part
    s = s.substring(command.length());
    s.trim();
    bool inQuotes = false;
    String current = "";
    for (unsigned int i = 0; i < s.length(); i++) {
        char c = s[i];
        if (c == '"') {
            inQuotes = !inQuotes;
            continue; // don't include the quote
        }
        if (c == ' ' && !inQuotes) {
            if (current.length() > 0) {
                if (resultCount < maxResults) {
                    current = numericEquivalents(current);
                    results[resultCount++] = current;
                }
                current = "";
            }
        } else {
            current += c;
        }
    }
    // Add last token
    if (current.length() > 0 && resultCount < maxResults) {
        current = numericEquivalents(current);
        results[resultCount++] = current;
    }
    return true;
}

bool commandRequiresDeferment(String input) {
  String results[5];
  int resultCount = 0;
  if (input == "") {
    return false;
  }
  int commandNumber = commandCount;
  for (int i = 0; i < commandNumber; i++) {
    yield();

    if (parseCommand(input, commands[i].name, results, resultCount, commands[i].maxArgs)) {
      return (commands[i].configuration & CFG_REQ_DEFER) != 0;
    }
  }
  // Command not found ? no deferment requirement (you could argue either way)
  return false;
}

void saveCommandState(uint32_t lastCommandLogId, uint16_t version, int32_t commandId, int32_t commandType) {
    File file = LittleFS.open(F("/commandstate.txt"), "w");
    if (!file) {
        // optional: Serial.println("Failed to open file for writing");
        return;
    }
    file.println(lastCommandLogId);
    file.println(version);
    file.println(commandId);
    file.println(commandType);
    file.close();
}

int32_t loadCommandStateVersion(int dataToReturn) {
    File file = LittleFS.open("/commandstate.txt", "r");
    if (!file) {
        // optional: Serial.println("Failed to open file for reading");
        return 0;
    }
    int lineCount = 4;
    int32_t lines[4];
    for(int lineNumber = 0; lineNumber<lineCount; lineNumber++){
      lines[lineNumber] = (int32_t)file.readStringUntil('\n').toInt();
    }
    return lines[dataToReturn];
}

void doSerialCommands() {
  static String command;
  yield();
  while (Serial.available()) {
    char c = Serial.read();
    serialByteCount++;
    if (c == '\r' || c == '\n') {
      if (command.length() > 0) {
        if (ci[DEBUG] > 1) {
          Serial.print(F("Serial command: "));
          Serial.println(command);
        }
        String fullCommand = "!-1|" + command;
        runCommand(fullCommand.c_str(), false);
        command = "";   // reset AFTER parsing
        return;
      }
    } else {
      command += c;
    }
  }
}
 
///////////////////////////////////////////////
//end of command functions
///////////////////////////////////////////////



 //serial.swap() does not take an absolute state like we need it to, so we set or clear the global serialSwapped
void serialSwap(int8_t value) {
  if(!serialSwapped) {
    if(value != 0) {
      serialSwapped = 1;
      Serial.swap();
    }
  } else {
     if(value == 0) {
      serialSwapped = 0;
      Serial.swap();
    }
  }
}


//////////////////////////////
//safe mode implementation:

uint32_t rtcChecksum(const RTCBootInfo &d) {
  return d.magic ^ d.lastMillis ^ d.rebootCount ^ d.lastCommandLogId ^ d.lastVersion ^ d.lastCommandId ^ d.lastCommandType  ^ d.useHardcodedConfig  ^ d.flagValue;
}

bool rtcRead(RTCBootInfo &out) {
  ESP.rtcUserMemoryRead(0, (uint32_t*)&out, sizeof(out));
  if (out.magic != RTC_MAGIC) {
    return false;
  }
  uint32_t check = rtcChecksum(out);
  return (check == out.checksum);
}

void rtcWrite(RTCBootInfo &d) {
  d.magic = RTC_MAGIC;
  d.checksum = 0;             // Reset to 0 so it doesn't affect the XOR
  d.checksum = rtcChecksum(d); // Now calculate
  bool ok = ESP.rtcUserMemoryWrite(0, (uint32_t*)&d, sizeof(d));
  //Serial.printf("RTC write: %s\n", ok ? "OK" : "FAIL");
}

void rtcInitOnBoot() {
  if (!rtcRead(rtc)) {
    if(ci[DEBUG] > 0) {
      //Serial.println(F("Had to re-init RTC data"));
    }   
    // Fresh start (power loss or garbage)
    rtc.magic = RTC_MAGIC;
    rtc.lastMillis = 0;
    rtc.rebootCount = 0;
    rtc.lastCommandLogId = 0;
    rtc.lastVersion = 0;
    rtc.lastCommandId = 0;
    rtc.lastCommandType = 0;
    rtc.flagValue = 16000;
    rtcWrite(rtc);
  }
  // Each boot increments this
  rtc.rebootCount++;
  // Start fresh heartbeats
  //rtc.lastMillis = 0;
}

void rtcMarkStable() {
  rtc.rebootCount = 0;
  rtcWrite(rtc);
}

void rtcUpdateHeartbeat() {
  rtc.flagValue = 17000;
  rtc.lastMillis = millis();
  //Serial.println("heartbeat city");
  rtcWrite(rtc);
}
////////////////////////
