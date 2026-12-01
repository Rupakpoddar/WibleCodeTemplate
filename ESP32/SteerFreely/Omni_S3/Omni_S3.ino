/*
  * Project Information:
    - Developer: Rupak Poddar
    - Wible Code Template for ESP32
    - Tested on: ESP32-S3
    - Steer Freely Omnidirectional & Motion Control Example

  * Instructions:
    - After flashing this code, open the Wible app on your smartphone.
    - Then select "Steer Freely" and look for the listing called "Wible".
*/

#include <Arduino.h>
#include <BLE.h>

#if ESP_ARDUINO_VERSION_MAJOR < 4
  #error "This sketch requires the ESP32 board package 4.0.0 or newer."
#endif

#if !BLE_ENABLED
  #error "BLE is not available for the selected board. Select a board with BLE support."
#endif

// UUIDs for the BLE service and characteristics
static const BLEUUID UART_SERVICE_UUID("00000001-0000-FEED-0000-000000000000");
static const BLEUUID RX_CHARACTERISTIC_UUID("00000002-0000-FEED-0000-000000000000");
static const BLEUUID TX_CHARACTERISTIC_UUID("00000003-0000-FEED-0000-000000000000");

// Set verbose flag to enable print statements
#define VERBOSE true

// Motor speed limits and motion thresholds
#define MIN_SPEED 80
#define MAX_SPEED 255
#define MOTION_TIMEOUT_MS 250
#define MOTION_X_UPPER_BOUND (128+32)
#define MOTION_X_LOWER_BOUND (128-32)
#define MOTION_Y_UPPER_BOUND (128+32)
#define MOTION_Y_LOWER_BOUND (128-32)

//                    FRONT 
//                      ↑ 
//            M1 ○ ┌─────────┐ ○ M2 
//                 │  ROBOT  │ 
//            M4 ○ └─────────┘ ○ M3 
//                      ↓ 
//                    BACK 
// 
//          A = Forward | B = Backward 

// Motor driver and light GPIOs
#define M1A 18
#define M1B 19
#define M2A 20
#define M2B 21
#define M3A 2
#define M3B 3
#define M4A 6
#define M4B 7
#define LED 22

// Forward declaration
void stopMotors();

// BLE characteristic handle (use txCharacteristic.setValue() and .notify() to send data to the app)
BLECharacteristic txCharacteristic;

// Global variables
volatile bool deviceConnected = false;
volatile bool motionActive = false;
volatile unsigned long lastMotionCommandTime = 0;

void onDeviceConnect(BLEServer &server, const BLEConnInfo &conn) {
  deviceConnected = true;
  if (VERBOSE) {
    Serial.println("Device connected.");
  }
}

void onDeviceDisconnect(BLEServer &server, const BLEConnInfo &conn, uint8_t reason) {
  deviceConnected = false;
  // Restart advertising after disconnecting
  BLE.startAdvertising();
  if (VERBOSE) {
    Serial.println("Device disconnected. Re-advertising...");
  }
}

void onRxWrite(BLECharacteristic &chr, const BLEConnInfo &conn) {
  String rxValue = chr.getStringValue();
  if (rxValue.length() > 0) {
    if (VERBOSE) {
      Serial.print("\n----- Received string: ");
      Serial.print(rxValue);
      Serial.println(" -----\n");
    }

    unsigned char speed = 0;
    String command = "";
    
    if (rxValue.length() == 7) {  // Button input
      // Parse rxValue in {SSS}{CCCC} format: SSS = speed, CCCC = command.
      speed = rxValue.substring(0, 3).toInt();
      command = rxValue.substring(3, 7);

      if (speed != 0) {
        speed = map(speed, 1, 100, MIN_SPEED, MAX_SPEED);
      }
    }
    else if (rxValue.length() == 8) { // Motion input
      lastMotionCommandTime = millis();
      motionActive = true;

      // Parse rxValue in X{AAA}Y{BBB} format: AAA = X-axis position from 0 to 255, BBB = Y-axis position from 0 to 255.
      unsigned char xValue = rxValue.substring(1, 4).toInt();
      unsigned char yValue = rxValue.substring(5, 8).toInt();

      // Phone position: Neutral
      if ((xValue <= MOTION_X_UPPER_BOUND)
          && (xValue >= MOTION_X_LOWER_BOUND)
          && (yValue <= MOTION_Y_UPPER_BOUND)
          && (yValue >= MOTION_Y_LOWER_BOUND)) { 
        stopMotors();
        return;
      }

      // Phone position: Forward
      if ((xValue > MOTION_X_UPPER_BOUND)
          && (yValue <= MOTION_Y_UPPER_BOUND)
          && (yValue >= MOTION_Y_LOWER_BOUND)) { 
        speed = map(xValue, MOTION_X_UPPER_BOUND, 255, MIN_SPEED, MAX_SPEED);
        command = "FWRD";
      }

      // Phone position: Backward
      if ((xValue < MOTION_X_LOWER_BOUND)
          && (yValue <= MOTION_Y_UPPER_BOUND)
          && (yValue >= MOTION_Y_LOWER_BOUND)) { 
        speed = map(MOTION_X_LOWER_BOUND-xValue, 0, MOTION_X_LOWER_BOUND, MIN_SPEED, MAX_SPEED);
        command = "BKWD";
      }

      // Phone position: Left
      if ((xValue <= MOTION_X_UPPER_BOUND)
          && (xValue >= MOTION_X_LOWER_BOUND)
          && (yValue < MOTION_Y_LOWER_BOUND)) { 
        speed = map(MOTION_Y_LOWER_BOUND-yValue, 0, MOTION_Y_LOWER_BOUND, MIN_SPEED, MAX_SPEED);
        command = "ROLT";
      }

      // Phone position: Right
      if ((xValue <= MOTION_X_UPPER_BOUND)
          && (xValue >= MOTION_X_LOWER_BOUND)
          && (yValue > MOTION_Y_UPPER_BOUND)) { 
        speed = map(yValue, MOTION_Y_UPPER_BOUND, 255, MIN_SPEED, MAX_SPEED);
        command = "RORT";
      }

      // Phone position: Front left
      if ((xValue > MOTION_X_UPPER_BOUND)
          && (yValue < MOTION_Y_LOWER_BOUND)) {
        speed = map(xValue, MOTION_X_UPPER_BOUND, 255, MIN_SPEED, MAX_SPEED);
        command = "FRRL";
      }

      // Phone position: Front right
      if ((xValue > MOTION_X_UPPER_BOUND)
          && (yValue > MOTION_Y_UPPER_BOUND)) {
        speed = map(xValue, MOTION_X_UPPER_BOUND, 255, MIN_SPEED, MAX_SPEED);
        command = "FRRR";
      }

      // Phone position: Back left
      if ((xValue < MOTION_X_LOWER_BOUND)
          && (yValue < MOTION_Y_LOWER_BOUND)) {
        speed = map(MOTION_X_LOWER_BOUND-xValue, 0, MOTION_X_LOWER_BOUND, MIN_SPEED, MAX_SPEED);
        command = "BKRL";
      }

      // Phone position: Back right
      if ((xValue < MOTION_X_LOWER_BOUND)
          && (yValue > MOTION_Y_UPPER_BOUND)) {
        speed = map(MOTION_X_LOWER_BOUND-xValue, 0, MOTION_X_LOWER_BOUND, MIN_SPEED, MAX_SPEED);
        command = "BKRR";
      }
    }
    else {
      stopMotors();
      if (VERBOSE) {
        Serial.println("Invalid input");
      }
      return;
    }

    if (VERBOSE) {
      Serial.print("Speed: ");
      Serial.println(speed);
      Serial.print("Command: ");
      Serial.println(command);
    }

    // STOP
    if (command == "STOP") {
      stopMotors();
    }

    // LED ON
    if (command == "LTON") {
      digitalWrite(LED, HIGH);
    }

    // LED OFF
    if (command == "LTOF") {
      digitalWrite(LED, LOW);
    }

    // FORWARD
    if (command == "FWRD") {
      analogWrite(M1A, speed);
      analogWrite(M2A, speed);
      analogWrite(M3A, speed);
      analogWrite(M4A, speed);
      analogWrite(M1B, 0);
      analogWrite(M2B, 0);
      analogWrite(M3B, 0);
      analogWrite(M4B, 0);
    }

    // BACKWARD
    if (command == "BKWD") {
      analogWrite(M1A, 0);
      analogWrite(M2A, 0);
      analogWrite(M3A, 0);
      analogWrite(M4A, 0);
      analogWrite(M1B, speed);
      analogWrite(M2B, speed);
      analogWrite(M3B, speed);
      analogWrite(M4B, speed);
    }

    // LEFT
    if (command == "LEFT") {
      analogWrite(M1A, 0);
      analogWrite(M2A, speed);
      analogWrite(M3A, 0);
      analogWrite(M4A, speed);
      analogWrite(M1B, speed);
      analogWrite(M2B, 0);
      analogWrite(M3B, speed);
      analogWrite(M4B, 0);
    }

    // RIGHT
    if (command == "RGHT") {
      analogWrite(M1A, speed);
      analogWrite(M2A, 0);
      analogWrite(M3A, speed);
      analogWrite(M4A, 0);
      analogWrite(M1B, 0);
      analogWrite(M2B, speed);
      analogWrite(M3B, 0);
      analogWrite(M4B, speed);
    }

    /*
      * Utilize additional control buttons and multi-touch commands from below
    */
    // ROTATE LEFT
    if (command == "ROLT") {
      analogWrite(M1A, 0);
      analogWrite(M2A, speed);
      analogWrite(M3A, speed);
      analogWrite(M4A, 0);
      analogWrite(M1B, speed);
      analogWrite(M2B, 0);
      analogWrite(M3B, 0);
      analogWrite(M4B, speed);
    }

    // ROTATE RIGHT
    if (command == "RORT") {
      analogWrite(M1A, speed);
      analogWrite(M2A, 0);
      analogWrite(M3A, 0);
      analogWrite(M4A, speed);
      analogWrite(M1B, 0);
      analogWrite(M2B, speed);
      analogWrite(M3B, speed);
      analogWrite(M4B, 0);
    }

    // FORWARD + LEFT
    if (command == "FRLT") {
      analogWrite(M1A, 0);
      analogWrite(M2A, speed);
      analogWrite(M3A, 0);
      analogWrite(M4A, speed);
      analogWrite(M1B, 0);
      analogWrite(M2B, 0);
      analogWrite(M3B, 0);
      analogWrite(M4B, 0);
    }

    // FORWARD + RIGHT
    if (command == "FRRT") {
      analogWrite(M1A, speed);
      analogWrite(M2A, 0);
      analogWrite(M3A, speed);
      analogWrite(M4A, 0);
      analogWrite(M1B, 0);
      analogWrite(M2B, 0);
      analogWrite(M3B, 0);
      analogWrite(M4B, 0);
    }

    // FORWARD + ROTATE LEFT
    if (command == "FRRL") {
      analogWrite(M1A, speed/2);
      analogWrite(M2A, speed);
      analogWrite(M3A, speed);
      analogWrite(M4A, speed/2);
      analogWrite(M1B, 0);
      analogWrite(M2B, 0);
      analogWrite(M3B, 0);
      analogWrite(M4B, 0);
    }

    // FORWARD + ROTATE RIGHT
    if (command == "FRRR") {
      analogWrite(M1A, speed);
      analogWrite(M2A, speed/2);
      analogWrite(M3A, speed/2);
      analogWrite(M4A, speed);
      analogWrite(M1B, 0);
      analogWrite(M2B, 0);
      analogWrite(M3B, 0);
      analogWrite(M4B, 0);
    }

    // BACKWARD + LEFT
    if (command == "BKLT") {
      analogWrite(M1A, 0);
      analogWrite(M2A, 0);
      analogWrite(M3A, 0);
      analogWrite(M4A, 0);
      analogWrite(M1B, speed);
      analogWrite(M2B, 0);
      analogWrite(M3B, speed);
      analogWrite(M4B, 0);
    }

    // BACKWARD + RIGHT
    if (command == "BKRT") {
      analogWrite(M1A, 0);
      analogWrite(M2A, 0);
      analogWrite(M3A, 0);
      analogWrite(M4A, 0);
      analogWrite(M1B, 0);
      analogWrite(M2B, speed);
      analogWrite(M3B, 0);
      analogWrite(M4B, speed);
    }

    // BACKWARD + ROTATE LEFT
    if (command == "BKRL") {
      analogWrite(M1A, 0);
      analogWrite(M2A, 0);
      analogWrite(M3A, 0);
      analogWrite(M4A, 0);
      analogWrite(M1B, speed/2);
      analogWrite(M2B, speed);
      analogWrite(M3B, speed);
      analogWrite(M4B, speed/2);
    }

    // BACKWARD + ROTATE RIGHT
    if (command == "BKRR") {
      analogWrite(M1A, 0);
      analogWrite(M2A, 0);
      analogWrite(M3A, 0);
      analogWrite(M4A, 0);
      analogWrite(M1B, speed);
      analogWrite(M2B, speed/2);
      analogWrite(M3B, speed/2);
      analogWrite(M4B, speed);
    }

    /*
      * Utilize additional function buttons from below
    */
    // FUNCTION 1
    // if (command == "FNC1") {}

    // FUNCTION 2
    // if (command == "FNC2") {}

    // FUNCTION 3
    // if (command == "FNC3") {}

    // FUNCTION 4
    // if (command == "FNC4") {}
  }
}

// Halts the sketch if a BLE setup step fails
void haltOnError(const char *step) {
  if (VERBOSE) {
    Serial.printf("ERROR: %s failed.\n", step);
  }
  while (true) {
    delay(1000);
  }
}

void setup() {
  if (VERBOSE) {
    Serial.begin(115200);
    delay(100);
    Serial.println("\n\nWible ESP32 Steer Freely\n");
  }

  pinMode(M1A, OUTPUT);
  pinMode(M1B, OUTPUT);
  pinMode(M2A, OUTPUT);
  pinMode(M2B, OUTPUT);
  pinMode(M3A, OUTPUT);
  pinMode(M3B, OUTPUT);
  pinMode(M4A, OUTPUT);
  pinMode(M4B, OUTPUT);
  pinMode(LED, OUTPUT);

  stopMotors();

  // Initialize BLE
  if (!BLE.begin("Wible")) haltOnError("BLE init");

  BLEServer server = BLE.createServer();
  if (!server) haltOnError("Server creation");
  server.onConnect(onDeviceConnect);
  server.onDisconnect(onDeviceDisconnect);

  // Create the BLE Service
  BLEService service = server.createService(UART_SERVICE_UUID);
  if (!service) haltOnError("Service creation");

  // Create the RX Characteristic (write_nr)
  BLECharacteristic rxCharacteristic = service.createCharacteristic(
    RX_CHARACTERISTIC_UUID,
    BLEProperty::WriteNR,
    BLEPermission::WriteOpen
  );
  if (!rxCharacteristic) haltOnError("RX characteristic creation");
  rxCharacteristic.onWrite(onRxWrite);

  // Create the TX Characteristic (read, notify)
  txCharacteristic = service.createCharacteristic(
    TX_CHARACTERISTIC_UUID,
    BLEProperty::Read | BLEProperty::Notify,
    BLEPermission::ReadOpen
  );
  if (!txCharacteristic) haltOnError("TX characteristic creation");

  // Start the server
  if (!server.start()) haltOnError("Server start");

  // Start advertising
  BLEAdvertising advertising = BLE.getAdvertising();
  advertising.addServiceUUID(UART_SERVICE_UUID);
  advertising.setScanResponse(true);
  advertising.setMinPreferred(0x06);
  advertising.setMaxPreferred(0x12);
  advertising.setName("Wible");
  if (!advertising.start()) haltOnError("Advertising start");

  if (VERBOSE) {
    Serial.println("Device initialized. Advertising...");
  }
}

void loop() {
  if (!deviceConnected) {
    stopMotors();

    digitalWrite(LED, HIGH);
    delay(250);
    digitalWrite(LED, LOW);
    delay(250);
  }

  if (motionActive) {
    if (millis() - lastMotionCommandTime > MOTION_TIMEOUT_MS) {
      motionActive = false;
      stopMotors();
    }
  }
}

void stopMotors() {
  analogWrite(M1A, 0);
  analogWrite(M1B, 0);
  analogWrite(M2A, 0);
  analogWrite(M2B, 0);
  analogWrite(M3A, 0);
  analogWrite(M3B, 0);
  analogWrite(M4A, 0);
  analogWrite(M4B, 0);
}
