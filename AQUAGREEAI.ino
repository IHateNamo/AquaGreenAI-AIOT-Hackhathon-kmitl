#define BLYNK_TEMPLATE_ID "TMPL6mTmChli6"
#define BLYNK_TEMPLATE_NAME "AquaGreenAi"

#define BLYNK_PRINT Serial
#include <SPI.h>
#include <WiFiNINA.h>
#include <BlynkSimpleWiFiNINA.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <ArduinoHttpClient.h>
#include <ArduinoJson.h>
#include <time.h>

char auth[] = "WQVVuYELHoKM0fxkXcOpUqj3g_xQtduk";
char ssid[] = "skibididoi"; 
char pass[] = "qkab1509";   

// --- Firebase Firestore REST API ---
const char* firebaseHost = "firestore.googleapis.com";
const char* projectId = "arduinosensoralerts";
const char* apiKey = "AIzaSyB88B5BQM3OJPXZGLFYBZopAOYhOaBQdio";
const char* collectionPath = "sensor_readings";

// --- Pins ---
const int PH_PIN = A1;
const int TDS_PIN = A2;
const int TURBIDITY_PIN = A3;
const int ONEWIRE_BUS_PIN = 2;
const int WATER_PUMP_RELAY_PIN = 3;
const int AIR_PUMP_RELAY_PIN = 4;

// --- Sensor Calibration & Thresholds ---
const float PH_C = 25.85;
const float PH_M = -6.80;
const int TURBIDITY_THRESHOLD = 30; // Threshold for turbidity (0-100)

// --- Settings ---
const int ADC_MAX_VALUE = 4095;
const float VOLTAGE_REFERENCE = 3.3;
const long GMT_OFFSET_SECONDS = 7 * 3600; // GMT+7

const int NUM_SAMPLES = 15; 
const long SENSOR_READ_INTERVAL_MS = 15000L; 
const long FIREBASE_SEND_INTERVAL_MS = 60000L; 




OneWire oneWire(ONEWIRE_BUS_PIN);
DallasTemperature sensors(&oneWire);
BlynkTimer timer;
WiFiSSLClient wifi;
HttpClient client = HttpClient(wifi, firebaseHost, 443);

bool isManualMode = false;


float g_temperatureC = 25.0;
float g_phValue = 7.0;
float g_tdsValue = 300.0;
float g_turbidityValue = 80.0;


// Setup 

void setup() {
  Serial.begin(115200);
  while (!Serial);
  Serial.println("\nกำลังเริ่มต้นระบบ AquaGreenAi v5.0 (Efficient Version)...");

  analogReadResolution(12);
  sensors.begin();
  
  pinMode(WATER_PUMP_RELAY_PIN, OUTPUT);
  digitalWrite(WATER_PUMP_RELAY_PIN, LOW);
  pinMode(AIR_PUMP_RELAY_PIN, OUTPUT);
  digitalWrite(AIR_PUMP_RELAY_PIN, LOW);

  Blynk.config(auth, "blynk.cloud", 80);



  timer.setInterval(SENSOR_READ_INTERVAL_MS, readSensorsAndControl);

  timer.setInterval(FIREBASE_SEND_INTERVAL_MS, sendDataToFirebase);
}


// Main Loop 

void loop() {

  Blynk.run();
  timer.run();
}


//Core Functions



void readSensorsAndControl() {
  Serial.println("--------------------");
  Serial.println("TASK 1: Reading sensors and controlling pumps...");
  
  //รวบรวมข้อมูลจากเซ็นเซอร์ 
  sensors.requestTemperatures();
  float tempC = sensors.getTempCByIndex(0);
  if (tempC == DEVICE_DISCONNECTED_C || tempC < -50) {
    Serial.println("ไม่สามารถอ่านค่าอุณหภูมิได้! Using last known value.");
   
  } else {
    g_temperatureC = tempC; 
  }

  // Update other global sensor values
  g_phValue = readPh();
  g_tdsValue = readTds(g_temperatureC);
  g_turbidityValue = readTurbidity();

  Serial.print("  อุณหภูมิ: "); Serial.print(g_temperatureC); Serial.println(" *C");
  Serial.print("  ค่า pH: "); Serial.println(g_phValue, 2);
  Serial.print("  ค่า TDS: "); Serial.print(g_tdsValue); Serial.println(" ppm");
  Serial.print("  ค่าความขุ่น: "); Serial.print(g_turbidityValue); Serial.println(" NTU");

  // --- 2. ส่งข้อมูลขึ้นคลาวด์ (Blynk) ---
  Blynk.virtualWrite(V0, g_temperatureC);
  Blynk.virtualWrite(V1, g_phValue);
  Blynk.virtualWrite(V2, g_tdsValue);
  Blynk.virtualWrite(V3, g_turbidityValue);
  Serial.println("  ส่งข้อมูลไปที่ Blynk สำเร็จ");

  
  if (!isManualMode) {
    Serial.println("  🤖 ทำงานในโหมดอัตโนมัติ...");

    // Water Pump
    if ( (g_phValue < 7.3 || g_turbidityValue < TURBIDITY_THRESHOLD || g_tdsValue > 500) || (g_temperatureC > 35) ) {
      Serial.println("  ⚠️ คุณภาพน้ำผิดปกติ! เปิดปั๊มน้ำ...");
      digitalWrite(WATER_PUMP_RELAY_PIN, HIGH);
      Blynk.virtualWrite(V4, 255); // LED Config
    } else {
      digitalWrite(WATER_PUMP_RELAY_PIN, LOW);
      Blynk.virtualWrite(V4, 0); // LED Config
    }

    //Air Pump
    if (g_tdsValue > 600 || g_temperatureC > 32) {
      Serial.println("  💨 อุณหภูมิ/TDS สูง! เปิดปั๊มลม...");
      digitalWrite(AIR_PUMP_RELAY_PIN, HIGH);
      Blynk.virtualWrite(V7, 255); // อัปเดต LED
    } else {
      digitalWrite(AIR_PUMP_RELAY_PIN, LOW);
      Blynk.virtualWrite(V7, 0); // ปิด LED
    }
  } else {
    Serial.println("  MANUAL MODE: ข้ามการควบคุมปั๊มอัตโนมัติ");
  }
}

/**
 Sends the last known sensor data to Firebase.
 */
void sendDataToFirebase() {
 
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("❌ ไม่สามารถส่งข้อมูลไป Firebase: WiFi ไม่ได้เชื่อมต่อ");
    return;
  }
  
  Serial.println("--------------------");
  Serial.println("TASK 2: 📡 กำลังส่งข้อมูลไป Firebase...");

  char url[256];
  snprintf(url, sizeof(url), "/v1/projects/%s/databases/(default)/documents/%s?key=%s", projectId, collectionPath, apiKey);

  StaticJsonDocument<512> doc;
  JsonObject fields = doc.createNestedObject("fields");

 
  fields["ph"]["doubleValue"] = round(g_phValue * 100) / 100.0;
  fields["tds"]["doubleValue"] = round(g_tdsValue * 10) / 10.0;
  fields["turbidity"]["doubleValue"] = round(g_turbidityValue * 10) / 10.0;
  fields["temperature"]["doubleValue"] = round(g_temperatureC * 10) / 10.0;
  fields["device_id"]["stringValue"] = "MKR1010_AquaGreen";
  
  unsigned long epochTime = WiFi.getTime();
  if (epochTime > 0) {
    time_t localTime = epochTime + GMT_OFFSET_SECONDS; 
    
    
    struct tm * timeinfo;
    timeinfo = localtime(&localTime);
    
    char timestamp[30];
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ", timeinfo);
    fields["timestamp"]["timestampValue"] = timestamp;
    Serial.print("  🕒 Timestamp ที่สร้าง: ");
    Serial.println(timestamp);
  } else {
    Serial.println("ไม่สามารถดึงเวลาจาก NTP Server ได้");
  }

  String jsonString;
  serializeJson(doc, jsonString);
  

  
  client.post(url, "application/json", jsonString);

  int statusCode = client.responseStatusCode();
  String responseBody = client.responseBody();

  Serial.print("  📊 Firebase Response Code: ");
  Serial.println(statusCode);
  if (statusCode >= 200 && statusCode < 300) {
    Serial.println("  ✅ ส่งข้อมูลไป Firebase สำเร็จ!");
  } else {
    Serial.println("  ❌ ส่งข้อมูลล้มเหลว!");
    Serial.println("  📄 Response: " + responseBody);
  }
}


// Sensor Functions

// ฟังก์ชันสำหรับอ่านค่า pH
float readPh() {
  long total_adc_val = 0;
  for (int i = 0; i < NUM_SAMPLES; i++) {
    total_adc_val += analogRead(PH_PIN);
    delay(10); // <-- This is a 10ms blocking delay
  }
 
  float avg_adc_val = (float)total_adc_val / NUM_SAMPLES;
  float voltage = avg_adc_val * (VOLTAGE_REFERENCE / ADC_MAX_VALUE);
  return (PH_M * voltage) + PH_C;
}

// ฟังก์ชันสำหรับอ่านค่า TDS
float readTds(float temperature) {
  int analogBuffer[NUM_SAMPLES];
  for (int i = 0; i < NUM_SAMPLES; i++) {
    analogBuffer[i] = analogRead(TDS_PIN);
    delay(20); 
  }
  // Total block time = 15 * 20ms = 300ms (Down from 1200ms)
  
  float medianVoltage = getMedianNum(analogBuffer, NUM_SAMPLES) * (float)VOLTAGE_REFERENCE / ADC_MAX_VALUE;
  float compensationCoefficient = 1.0 + 0.02 * (temperature - 25.0);
  float compensationVoltage = medianVoltage / compensationCoefficient;
  return (133.42 * pow(compensationVoltage, 3) - 255.86 * pow(compensationVoltage, 2) + 857.39 * compensationVoltage) * 0.5;
}

// ฟังก์ชันสำหรับอ่านค่าความขุ่น (Turbidity)
float readTurbidity() {
  int SensorValue = analogRead(TURBIDITY_PIN);
  // This function is fast, no loop or delay needed.
  int turbidity = map(SensorValue, 0, ADC_MAX_VALUE, 100, 0);
  return turbidity;
}

// ฟังก์ชันหาค่ากลาง 
int getMedianNum(int bArray[], int iFilterLen) {
  int bTab[iFilterLen];
  for (byte i = 0; i < iFilterLen; i++) bTab[i] = bArray[i];
  int i, j, bTemp;
  for (j = 0; j < iFilterLen - 1; j++) {
    for (i = 0; i < iFilterLen - j - 1; i++) {
      if (bTab[i] > bTab[i + 1]) {
        bTemp = bTab[i];
        bTab[i] = bTab[i + 1];
        bTab[i + 1] = bTemp;
      }
    }
  }
  if ((iFilterLen & 1) > 0) bTemp = bTab[(iFilterLen - 1) / 2];
  else bTemp = (bTab[iFilterLen / 2] + bTab[iFilterLen / 2 - 1]) / 2;
  return bTemp;
}


//  BLYNK_WRITE Functions 


// Manual Water Pump Control 
BLYNK_WRITE(V5) {
  int pinValue = param.asInt();
  isManualMode = true; 
  
  if (pinValue == 1) {
    Serial.println("ปั๊มน้ำ: เปิดด้วยตนเอง");
    digitalWrite(WATER_PUMP_RELAY_PIN, HIGH);
    Blynk.virtualWrite(V4, 255);
  } else {
    Serial.println("ปั๊มน้ำ: ปิดด้วยตนเอง");
    digitalWrite(WATER_PUMP_RELAY_PIN, LOW);
    Blynk.virtualWrite(V4, 0);
  }
}

// Air Pump Control
BLYNK_WRITE(V6) {
  int pinValue = param.asInt();
  isManualMode = true;

  if (pinValue == 1) {
    Serial.println("ปั๊มลม: เปิดด้วยตนเอง"); 
    digitalWrite(AIR_PUMP_RELAY_PIN, HIGH);
    Blynk.virtualWrite(V7, 255);
  } else {
    Serial.println("ปั๊มลม: ปิดด้วยตนเอง");
    digitalWrite(AIR_PUMP_RELAY_PIN, LOW);
    Blynk.virtualWrite(V7, 0);
  } 
}


BLYNK_WRITE(V8) {
  if (param.asInt() == 1) {
    isManualMode = false;
    Serial.println("✅ กลับสู่โหมดอัตโนมัติแล้ว");
    Blynk.virtualWrite(V5, 0); 
    Blynk.virtualWrite(V6, 0); 
    
  
    readSensorsAndControl();
  }
}