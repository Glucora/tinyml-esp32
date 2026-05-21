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
#define BGL_MIN 47.0f
#define BGL_MAX 400.0f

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
  float delta = ((float)random(-10, 11)) * 0.5f;
  float next = previous + delta;
  if (next < 70.0f) next = 70.0f;
  if (next > 180.0f) next = 180.0f;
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