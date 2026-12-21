#include "config.h"
#include "globals.h"

char* cs[CONFIG_STRING_COUNT]; //used for string configurations
int ci[CONFIG_TOTAL_COUNT]; //used for int configurations

 
void initMasterDefaults() {
  cs[STORAGE_PASSWORD] = "your_secret";  // must match storage_password in backend
  cs[URL_GET] = "/weather/server.php";
  cs[HOST_GET] = "yoursite.com";
  cs[ENCRYPTION_SCHEME] = "9876543210ABCDEF"; // 16-char hex string
 
  cs[SENSOR_CONFIG_STRING] = "";//"0*-1*5273*0*NULL*NULL*propane level*0*15*-1*-1*-1*1";
  cs[PINS_TO_START_LOW] = ""; //comma-delimited integers of pins to start low
  cs[WIFI_SSID] = "your_ssd1";
  cs[WIFI_PASSWORD] = "";
  cs[WIFI_SSID_1] = "your_ssd2";
  cs[WIFI_PASSWORD_1] = "12341234";

  cs[WIFI_SSID_2] = "your_ssd3";
  cs[WIFI_PASSWORD_2] = "";
  
  ci[SENSOR_ID] = 280;          //if we have an onboard sensor, which we might decide to support
  ci[SENSOR_I2C] = 0x76;
  ci[BACKLIGHT_TIMEOUT] = 100;
  ci[DEVICE_ID] = 11;
  ci[POLLING_GRANULARITY] = 2;
  ci[DATA_LOGGING_GRANULARITY] = 300;
  ci[OFFLINE_LOG_GRANULARITY] = 100;
  ci[WIFI_TIMEOUT] = 100;
  ci[OFFLINE_RECONNECT_INTERVAL] = 20;
  
  ci[REBOOT_POLLING_TIMEOUT] = 80;
  ci[ALLOWANCE_FOR_BOOT] = 70;
  ci[CONNECTION_FAILURE_RETRY_SECONDS] = 4;
  ci[CONNECTION_RETRY_NUMBER] = 22;
  
  ci[WEATHER_DEVICE] = 3;
  ci[CONTROL_DEVICE] = 17;
  
  
  ci[UI_HIATUS] = 15;
  ci[WEATHER_UPDATE_INTERVAL] = 67;
  ci[ENERGY_UPDATE_INTERVAL] = 116;
  
  ci[TEMPERATURE_DELTA_REPONSIVENESS] = 2; //these are in decidegrees
  ci[PRESSURE_DELTA_REPONSIVENESS] = 5;   //these are in decipascals or whatevs
  ci[HUMIDITY_DELTA_REPONSIVENESS] = 3;   //these are in decipercents
 
  ci[SENSOR_DATA_PIN] = -1;
  ci[SENSOR_POWER_PIN] = 12;
  ci[SENSOR_SUB_TYPE] = 21;
  ci[IR_PIN] = 14;
  ci[INA219_ADDRESS] = 0x40;
  ci[FRAM_ADDRESS] = 0x50;
  ci[RTC_ADDRESS] = 0x68;
  ci[SLAVE_I2C] = 20;
  ci[SLAVE_PET_WATCHDOG_COMMAND] = 203;
  ci[DEBUG] = 12;
  ci[POLLING_SKIP_LEVEL] = 50;
  ci[LOCAL_WEB_SERVICE_RESPONSIVENESS] = 1;
  ci[BAUD_RATE_LEVEL] = 9;
  ci[CONFIG_PERSIST_METHOD] = 0;
  ci[SEND_TELEMETRY_TYPE_IN_RESERVED] = 1;
  ci[ANOMALY_LOG_LEVEL] = 1;
  ci[DISPLAY_ADDRESS] = 0x27;
}

 
