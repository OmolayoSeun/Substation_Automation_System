#include <math.h>
#include "EEPROM.h"
#include <LiquidCrystal_I2C.h>
#include <Wire.h>
#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <addons/TokenHelper.h>
#include <addons/RTDBHelper.h>
#include <EmonLib.h>
#include "DHT.h"

#define USER_EMAIL "email"
#define USER_PASSWORD "password"

#define DATABASE_URL "DATABASE_URL"
#define API_KEY "API_KEY"

#define FEEDER1_VOLT 35
#define FEEDER1_CURRENT 34
#define FEEDER1_TEMP 33
#define FEEDER2_TEMP 32
#define FEEDER2_CURRENT 39
#define FEEDER2_VOLT 36

#define FEEDER1_RELAY 4
#define FEEDER2_RELAY 15
#define BUZZER 23

#define SAMPLE_SIZE 50
#define EEPROM_SIZE 40

FirebaseData fbdo;
FirebaseJson json;

FirebaseAuth auth;
FirebaseConfig config;

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org");
DHT dht1(FEEDER1_TEMP, DHT11);
DHT dht2(FEEDER2_TEMP, DHT11);


const char* ssid = "Airtel_4G_SMARTBOX_F6FC";
const char* password = "8D971915";
const float alpha = 0.3;
byte smallZero[] = { B00110, B01001, B01001, B00110, B00000, B00000, B00000 };

LiquidCrystal_I2C lcd(0x27, 20, 4);
EnergyMonitor emon1;
EnergyMonitor emon2;
float parameters[8];
float uploadParam[8] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
bool feeder1_status = false, feeder2_status = false;
char connectStatus = 'D';
float temp3 = 0.0, temp1 = 0.0, temp2 = 0.0;
float f1_v_calib, f1_c_calib, f2_v_calib, f2_c_calib, f1_v_thresh,
  f1_c_thresh, f1_t_thresh, f2_v_thresh, f2_c_thresh, f2_t_thresh;
float count = 0.0;
bool fromDevice1 = false;
bool fromDevice2 = false;
long prevTime;
int32_t adcVal;

void setup() {
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  Serial.begin(115200);

  dht1.begin();
  dht2.begin();

  pinMode(FEEDER1_VOLT, INPUT);
  pinMode(FEEDER1_CURRENT, INPUT);
  pinMode(FEEDER1_TEMP, INPUT);
  pinMode(FEEDER2_VOLT, INPUT);
  pinMode(FEEDER2_TEMP, INPUT);
  pinMode(FEEDER2_CURRENT, INPUT);
  pinMode(FEEDER1_RELAY, OUTPUT);
  pinMode(FEEDER2_RELAY, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  digitalWrite(FEEDER1_RELAY, HIGH);
  digitalWrite(FEEDER2_RELAY, LOW);

  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.createChar(0, smallZero);
  delay(100);

  lcd.setCursor(1, 0);
  lcd.print("AUTO. OF A 33/11kV");

  lcd.setCursor(0, 1);
  lcd.print("INJECTION SUBSTATION");

  lcd.setCursor(1, 2);
  lcd.print("BY EBAKO CYRIL E.");

  lcd.setCursor(1, 3);
  lcd.print("PG/MENG/2019/0097");

  if (!EEPROM.begin(EEPROM_SIZE)) {
    lcd.clear();
    lcd.setCursor(5, 1);
    lcd.print("failed to");
    lcd.setCursor(1, 2);
    lcd.print("initialize EEPROM");

    delay(1000000);
  }
  read();

  temp1 = 0.0;
  WiFi.begin(ssid, password);

label1:
  if (WiFi.status() == WL_CONNECTED) {
    initFirebase();
    checkForCalib();
  } else {
    temp1 += 1.0;
    if (temp1 < 6.0) {
      delay(500);
      goto label1;
    }
  }

  emon1.voltage(FEEDER1_VOLT, f1_v_calib, 1.7);
  emon1.current(FEEDER1_CURRENT, f1_c_calib);

  emon2.voltage(FEEDER2_VOLT, f2_v_calib, 1.7);
  emon2.current(FEEDER2_CURRENT, f2_c_calib);

  //delay(1000);
  start();
  uploadParam[0] = 0.0;
  uploadParam[1] = 0.0;
  uploadParam[2] = 0.0;
  uploadParam[3] = 0.0;
  uploadParam[4] = 0.0;
  uploadParam[5] = 0.0;
  uploadParam[6] = 0.0;
  uploadParam[7] = 0.0;
  prevTime = millis();
}
void start() {
  for (int i = 0; i < 10; i++) {
    emon1.calcVI(10, 500);
    emon2.calcVI(10, 500);

    emon1.Vrms;
    emon1.Irms;
    fabs(emon1.powerFactor);

    emon2.Vrms;
    emon2.Irms;
    fabs(emon2.powerFactor);
  }
}
void initFirebase() {
  Serial.println("Start initFirebase()");
  config.api_key = API_KEY;
  auth.user.email = USER_EMAIL;
  auth.user.password = USER_PASSWORD;
  config.database_url = DATABASE_URL;
  config.token_status_callback = tokenStatusCallback;

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  Firebase.setDoubleDigits(5);

  config.timeout.wifiReconnect = 10 * 1000;
  config.timeout.socketConnection = 10 * 1000;
  config.timeout.serverResponse = 10 * 1000;
  config.timeout.rtdbKeepAlive = 45 * 1000;
  config.timeout.rtdbStreamReconnect = 1 * 1000;
  config.timeout.rtdbStreamError = 3 * 1000;

  timeClient.begin();
  timeClient.setTimeOffset(0);
  Serial.println("Ending initFirebase()");
}
void checkForCalib() {

  Serial.println("Start checkForCalib()");
  temp1 = 0.0, temp2 = 0.0;
  Firebase.RTDB.getFloat(&fbdo, F("/feeder1_volt_calib_value"), &uploadParam[0]);
  Firebase.RTDB.getFloat(&fbdo, F("/feeder1_current_calib_value"), &uploadParam[1]);
  Firebase.RTDB.getFloat(&fbdo, F("/feeder2_volt_calib_value"), &uploadParam[2]);
  Firebase.RTDB.getFloat(&fbdo, F("/feeder2_current_calib_value"), &uploadParam[3]);

  Firebase.RTDB.getFloat(&fbdo, F("/feeder1VoltThreshold"), &uploadParam[4]);
  Firebase.RTDB.getFloat(&fbdo, F("/feeder1CurrentThreshold"), &uploadParam[5]);
  Firebase.RTDB.getFloat(&fbdo, F("/feeder1TempThreshold"), &uploadParam[6]);
  Firebase.RTDB.getFloat(&fbdo, F("/feeder2VoltThreshold"), &uploadParam[7]);
  Firebase.RTDB.getFloat(&fbdo, F("/feeder2CurrentThreshold"), &temp1);
  Firebase.RTDB.getFloat(&fbdo, F("/feeder2TempThreshold"), &temp2);

  Serial.println(uploadParam[0]);
  Serial.println(uploadParam[1]);
  Serial.println(uploadParam[2]);
  Serial.println(uploadParam[3]);
  Serial.println(uploadParam[4]);
  Serial.println(uploadParam[6]);
  Serial.println(uploadParam[7]);
  Serial.println(temp1);
  Serial.println(temp2);

  if (uploadParam[0] != f1_v_calib && uploadParam[0] != 0.0) {
    f1_v_calib = uploadParam[0];
    EEPROM.writeFloat(0, f1_v_calib);
    Serial.println("feeder1 volt calib Done");
  }
  if (uploadParam[1] != f1_c_calib && uploadParam[1] != 0.0) {
    f1_c_calib = uploadParam[1];
    EEPROM.writeFloat(4, f1_c_calib);
    Serial.println("feeder1 current calib Done");
  }
  if (uploadParam[2] != f2_v_calib && uploadParam[2] != 0.0) {
    f2_v_calib = uploadParam[2];
    EEPROM.writeFloat(8, f2_v_calib);
    Serial.println("feeder2 volt calib Done");
  }
  if (uploadParam[3] != f2_c_calib && uploadParam[3] != 0.0) {
    f2_c_calib = uploadParam[3];
    EEPROM.writeFloat(12, f2_c_calib);
    Serial.println("feeder2 current calib Done");
  }
  if (uploadParam[4] != f1_v_thresh && uploadParam[4] != 0.0) {
    f1_v_thresh = uploadParam[4];
    EEPROM.writeFloat(16, f1_v_thresh);
    Serial.println("feeder1 volt threshold Done");
  }

  if (uploadParam[5] != f1_c_thresh && uploadParam[5] != 0.0) {
    f1_c_thresh = uploadParam[5];
    EEPROM.writeFloat(20, f1_c_thresh);
    Serial.println("feeder1 current threshold Done");
  }
  if (uploadParam[6] != f1_t_thresh && uploadParam[6] != 0.0) {
    f1_t_thresh = uploadParam[6];
    EEPROM.writeFloat(24, f1_t_thresh);
    Serial.println("feeder1 temp threshold Done");
  }
  if (uploadParam[7] != f2_v_thresh && uploadParam[7] != 0.0) {
    f2_v_thresh = uploadParam[7];
    EEPROM.writeFloat(28, f2_v_thresh);
    Serial.println("feeder2 volt threshold Done");
  }
  if (temp1 != f2_c_thresh && temp1 != 0.0) {
    f2_c_thresh = temp1;
    EEPROM.writeFloat(32, f2_c_thresh);
    Serial.println("feeder2 current threshold Done");
  }
  if (temp2 != f2_t_thresh && temp2 != 0.0) {
    f2_t_thresh = temp2;
    EEPROM.writeFloat(36, f2_t_thresh);
    Serial.println("feeder2 temp threshold Done");
  }

  EEPROM.commit();

  Serial.println("Ending checkForCalib()");
}

void read() {
  f1_v_calib = EEPROM.readFloat(0);
  f1_c_calib = EEPROM.readFloat(4);
  f2_v_calib = EEPROM.readFloat(8);
  f2_c_calib = EEPROM.readFloat(12);
  f1_v_thresh = EEPROM.readFloat(16);
  f1_c_thresh = EEPROM.readFloat(20);
  f1_t_thresh = EEPROM.readFloat(24);
  f2_v_thresh = EEPROM.readFloat(28);
  f2_c_thresh = EEPROM.readFloat(32);
  f2_t_thresh = EEPROM.readFloat(36);

  Serial.println(f1_v_calib);
  Serial.println(f1_c_calib);
  Serial.println(f2_v_calib);
  Serial.println(f2_c_calib);
  Serial.println(f1_v_thresh);
  Serial.println(f1_c_thresh);
  Serial.println(f1_t_thresh);
  Serial.println(f2_v_thresh);
  Serial.println(f2_c_thresh);
  Serial.println(f2_t_thresh);
}

int average(byte pin) {
  int sum = 0;
  for (byte i = 0; i < SAMPLE_SIZE; i++) {
    sum += analogRead(pin);
    delay(1);
  }
  return (sum / SAMPLE_SIZE);
}
int smoothAnalog(byte pin) {
  temp1 = 0.0;
  for (byte i = 0; i < SAMPLE_SIZE; i++) {
    temp1 = (alpha * analogRead(pin)) + ((1 - alpha) * temp1);
    delay(1);
  }
  return (int)temp1;
}

float calculate(byte pin, float calibValue) {
  float sum = 0.0;

  long dc_offset_sum = 0;
  for (int i = 0; i < 200; i++) {
    dc_offset_sum += analogRead(pin);
    delayMicroseconds(100);
  }
  int dc_offset = dc_offset_sum / 200;

  for (int i = 0; i < SAMPLE_SIZE; i++) {
    long instantaneous_voltage = analogRead(pin);
    -dc_offset;
    sum += instantaneous_voltage * instantaneous_voltage;
    delayMicroseconds(50);
  }

  float meanSquare = sum / SAMPLE_SIZE;

  return sqrt(meanSquare) * calibValue / (4095.0 / 3.3);
}

void loop() {

  emon1.calcVI(20, 500);
  emon2.calcVI(20, 500);

  temp1 = emon1.Vrms;
  temp2 = emon1.Irms;
  temp3 = fabs(emon1.powerFactor);
  parameters[0] = (temp1 > 60.0) ? temp1 : 0.0;
  parameters[1] = (temp2 > 0.10) ? temp2 : 0.0;
  parameters[2] = dht1.readTemperature();
  parameters[3] = (temp3 > 0.10) ? temp3 : 0.0;

  temp1 = emon2.Vrms;
  temp2 = emon2.Irms;
  temp3 = fabs(emon2.powerFactor);
  parameters[4] = (temp1 > 60.0) ? temp1 : 0.0;
  parameters[5] = (temp2 > 0.10) ? temp2 : 0.0;
  parameters[6] = dht2.readTemperature();
  parameters[7] = (temp3 > 0.10) ? temp3 : 0.0;

  lcd.clear();
  lcd.setCursor(19, 0);
  lcd.print(connectStatus);

  lcd.setCursor(0, 0);
  lcd.print(parameters[0]);
  lcd.print("V");

  lcd.setCursor(0, 1);
  lcd.print(parameters[1]);
  lcd.print("A");

  lcd.setCursor(0, 2);
  lcd.print(parameters[2]);
  lcd.write(byte(0));
  lcd.print("C");

  lcd.setCursor(0, 3);
  lcd.print(parameters[3]);

  lcd.setCursor(10, 0);
  lcd.print("|");
  lcd.print(parameters[4]);
  lcd.print("V");

  lcd.setCursor(10, 1);
  lcd.print("|");
  lcd.print(parameters[5]);
  lcd.print("A");

  lcd.setCursor(10, 2);
  lcd.print("|");
  lcd.print(parameters[6]);
  lcd.write(byte(0));
  lcd.print("C");

  lcd.setCursor(10, 3);
  lcd.print("|");
  lcd.print(parameters[7]);

  if ((parameters[0] > f1_v_thresh || parameters[1] > f1_c_thresh || parameters[2] > f1_t_thresh) && feeder1_status == true) {
    feeder1_status = false;
    fromDevice1 = true;
    digitalWrite(FEEDER1_RELAY, HIGH);
    beep();
    updateRelayStatus();
  }

  if ((parameters[4] > f2_v_thresh || parameters[5] > f2_c_thresh || parameters[6] > f2_t_thresh) && feeder2_status == true) {
    feeder2_status = false;
    digitalWrite(FEEDER2_RELAY, LOW);
    fromDevice2 = true;
    beep();
    updateRelayStatus();
  }

  uploadParam[0] += parameters[0];
  uploadParam[1] += parameters[1];
  uploadParam[2] += parameters[2];
  uploadParam[3] += parameters[3];
  uploadParam[4] += parameters[4];
  uploadParam[5] += parameters[5];
  uploadParam[6] += parameters[6];
  uploadParam[7] += parameters[7];
  count++;

  updateSystemState();

  if (millis() - prevTime > 10000) {
    firebaseFunc();
    prevTime = millis();

    if ((parameters[0] < f1_v_thresh && parameters[1] < f1_c_thresh && parameters[2] < f1_t_thresh) && fromDevice1 == true) {
      feeder1_status = true;
      digitalWrite(FEEDER1_RELAY, LOW);
      fromDevice1 = false;
      updateRelayStatus();
    }

    if ((parameters[4] < f2_v_thresh && parameters[5] < f2_c_thresh && parameters[6] < f2_t_thresh) && fromDevice2 == true) {
      feeder2_status = true;
      digitalWrite(FEEDER2_RELAY, HIGH);
      fromDevice2 = false;
      updateRelayStatus();
    }

  } else delay(200);
}

void updateRelayStatus() {

  if (WiFi.status() == WL_CONNECTED) {
    timeClient.update();
    Firebase.RTDB.setBool(&fbdo, F("/feeder1Status"), feeder1_status);
    Firebase.RTDB.setBool(&fbdo, F("/feeder2Status"), feeder2_status);
    if (parameters[0] > f1_v_thresh) {
      Firebase.RTDB.setString(&fbdo, ("/notifications/" + String(timeClient.getEpochTime())), "Feeder 1 threshold voltage reached.");
    } else if (parameters[1] > f1_c_thresh) {
      Firebase.RTDB.setString(&fbdo, ("/notifications/" + String(timeClient.getEpochTime())), "Feeder 1 threshold current reached.");
    } else if (parameters[2] > f1_t_thresh) {
      Firebase.RTDB.setString(&fbdo, ("/notifications/" + String(timeClient.getEpochTime())), "Feeder 1 threshold temperature reached.");
    } else if (parameters[4] > f2_v_thresh) {
      Firebase.RTDB.setString(&fbdo, ("/notifications/" + String(timeClient.getEpochTime())), "Feeder 2 threshold voltage reached.");
    } else if (parameters[5] > f2_c_thresh) {
      Firebase.RTDB.setString(&fbdo, ("/notifications/" + String(timeClient.getEpochTime())), "Feeder 2 threshold current reached.");
    } else if (parameters[7] > f2_t_thresh) {
      Firebase.RTDB.setString(&fbdo, ("/notifications/" + String(timeClient.getEpochTime())), "Feeder 2 threshold temperature reached.");
    } else {
      Firebase.RTDB.setString(&fbdo, ("/notifications/" + String(timeClient.getEpochTime())), "Feeder has been reconnected.");
    }
  }
}
void firebaseFunc() {

  if (WiFi.status() == WL_CONNECTED) {
    timeClient.update();

    connectStatus = 'C';

    json.set("feeder1Volt", uploadParam[0] / count);
    json.set("feeder1Current", uploadParam[1] / count);
    json.set("feeder1Temp", uploadParam[2] / count);
    json.set("feeder1PowerFactor", uploadParam[3] / count);
    json.set("feeder2Volt", uploadParam[4] / count);
    json.set("feeder2Current", uploadParam[5] / count);
    json.set("feeder2Temp", uploadParam[6] / count);
    json.set("feeder2PowerFactor", uploadParam[7] / count);

    Firebase.RTDB.setJSON(&fbdo, ("/logs/" + String(timeClient.getEpochTime())), &json);
    checkForCalib();
  } else {
    connectStatus = 'D';
  }
  count = 0.0;
  uploadParam[0] = 0.0;
  uploadParam[1] = 0.0;
  uploadParam[2] = 0.0;
  uploadParam[3] = 0.0;
  uploadParam[4] = 0.0;
  uploadParam[5] = 0.0;
  uploadParam[6] = 0.0;
  uploadParam[7] = 0.0;
}

void updateSystemState() {
  if (WiFi.status() == WL_CONNECTED) {
    connectStatus = 'C';
    if (Firebase.RTDB.getBool(&fbdo, F("/feeder1Status"), &feeder1_status) && Firebase.RTDB.getBool(&fbdo, F("/feeder2Status"), &feeder2_status)) {
      Serial.print("Feeder1 status: ");
      Serial.println(feeder1_status);

      Serial.print("Feeder2 status: ");
      Serial.println(feeder2_status);

      digitalWrite(FEEDER1_RELAY, feeder1_status ? LOW : HIGH);
      digitalWrite(FEEDER2_RELAY, feeder2_status ? HIGH : LOW);
    } else {
      Serial.println("Failed to get feeders status:");
      Serial.println(fbdo.errorReason());
    }

  } else {
    connectStatus = 'D';
  }
}

void beep() {
  digitalWrite(BUZZER, HIGH);
  delay(500);
  digitalWrite(BUZZER, LOW);
}
