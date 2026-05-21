// ESP32 B — CGM Sensor Simulator

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// --- BLE Identity ---
#define DEVICE_NAME "CGM_Sensor"
#define SERVICE_UUID "12345678-1234-1234-1234-123456789abc"
#define CHARACTERISTIC_UUID "87654321-4321-4321-4321-cba987654321"

// --- BGL normalization range ---
#define BGL_MIN 30.0f
#define BGL_MAX 500.0f

// --- Simulation parameters ---
#define NUM_FLOATS 24
#define SEND_INTERVAL 5000

BLEServer* pServer = nullptr;
BLECharacteristic* pCharacteristic = nullptr;
bool deviceConnected = false;
float bglHistory[NUM_FLOATS];

float normalizeBGL(float bgl) {
  float n = (bgl - BGL_MIN) / (BGL_MAX - BGL_MIN);
  if (n < 0.0f) n = 0.0f;
  if (n > 1.0f) n = 1.0f;
  return n;
}

float simulateNextBGL(float previous) {
  // 5% chance of critical event
  int event = random(0, 100);
  float delta = 0;
  
  if (event < 3) {  // 3% chance - critical low (below 55)
    delta = -random(3, 10) * 0.5f;  // Drop 1.5-5 mg/dL
  } 
  else if (event < 5) {  // 2% chance - critical high (above 300)
    delta = random(3, 10) * 0.5f;   // Rise 1.5-5 mg/dL
  }
  else if (event < 10) {  // 5% chance - moderate low (55-70)
    delta = -random(2, 6) * 0.5f;   // Drop 1-3 mg/dL
  }
  else if (event < 15) {  // 5% chance - moderate high (180-300)
    delta = random(2, 6) * 0.5f;    // Rise 1-3 mg/dL
  }
  else {  // 85% chance - normal fluctuation
    delta = ((float)random(-6, 7)) * 0.5f;  // -3 to +3 mg/dL
  }
  
  float next = previous + delta;
  
  // Apply limits based on severity
  if (next < 30.0f) next = 30.0f;      // Absolute min
  if (next > 500.0f) next = 500.0f;    // Absolute max
  
  return next;
}

class MyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) {
    deviceConnected = true;
    Serial.println("Client connected!");
  }
  void onDisconnect(BLEServer* pServer) {
    deviceConnected = false;
    Serial.println("Client disconnected. Advertising...");
    pServer->startAdvertising();
  }
};

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n==================================");
  Serial.println("  CGM SIMULATOR - ESP32 B");
  Serial.println("==================================");
  
  // Initialize random seed
  randomSeed(analogRead(0));
  
  // Generate initial 24 readings
  float currentBGL = 100.0f;
  for (int i = 0; i < NUM_FLOATS; i++) {
    currentBGL = simulateNextBGL(currentBGL);
    bglHistory[i] = currentBGL;
    Serial.printf("  Initial[%d]: %.1f mg/dL\n", i, currentBGL);
  }
  
  // Initialize BLE
  Serial.println("\n[BLE] Starting...");
  BLEDevice::init(DEVICE_NAME);
  
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());
  
  BLEService* pService = pServer->createService(SERVICE_UUID);
  
  pCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  pCharacteristic->addDescriptor(new BLE2902());
  
  pService->start();
  
  // Start advertising
  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMaxPreferred(0x12);
  BLEDevice::startAdvertising();
  
  Serial.println("[BLE] Advertising as: " DEVICE_NAME);
  Serial.println("[BLE] Service UUID: " SERVICE_UUID);
  Serial.println("[BLE] Waiting for connection...");
  Serial.println("==================================\n");
}

void loop() {
  if (deviceConnected) {
    // Shift history (drop oldest, add new)
    for (int i = 0; i < NUM_FLOATS - 1; i++) {
      bglHistory[i] = bglHistory[i + 1];
    }
    bglHistory[NUM_FLOATS - 1] = simulateNextBGL(bglHistory[NUM_FLOATS - 2]);
    
    // Normalize all values
    float normalizedData[NUM_FLOATS];
    for (int i = 0; i < NUM_FLOATS; i++) {
      normalizedData[i] = normalizeBGL(bglHistory[i]);
    }
    
    // Send via BLE
    pCharacteristic->setValue((uint8_t*)normalizedData, NUM_FLOATS * sizeof(float));
    pCharacteristic->notify();
    
    // Print status
    static unsigned long lastPrint = 0;
    if (millis() - lastPrint > 5000) {
      Serial.printf("Sent: %.1f mg/dL → %.3f normalized\n", 
                    bglHistory[NUM_FLOATS - 1], 
                    normalizedData[NUM_FLOATS - 1]);
      lastPrint = millis();
    }
  }
  
  delay(SEND_INTERVAL);
}