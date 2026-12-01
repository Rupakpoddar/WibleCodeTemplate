/*
  * Project Information:
    - Developer: Rupak Poddar
    - Wible Code Template for ESP32
    - Tested on: ESP32-C3, ESP32-C6, ESP32-S3
    - Serial Monitor Example

  * Instructions:
    - After flashing this code, open the Wible app on your smartphone.
    - Then select "Serial Monitor" and look for the listing called "Wible".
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

// BLE characteristic handle and connection state
BLECharacteristic txCharacteristic;
volatile bool deviceConnected = false;

// Initialize counter
int counter = 0;

// Implement delay without blocking
unsigned long previousMillis = 0; // Stores the last time the event occurred
const long interval = 1000; // Interval for the delay in milliseconds

void onDeviceConnect(BLEServer &server, const BLEConnInfo &conn) {
  deviceConnected = true;
  Serial.println("Device connected.");
}

void onDeviceDisconnect(BLEServer &server, const BLEConnInfo &conn, uint8_t reason) {
  deviceConnected = false;
  // Restart advertising after disconnecting
  BLE.startAdvertising();
  Serial.println("Device disconnected. Re-advertising...");
}

void onRxWrite(BLECharacteristic &chr, const BLEConnInfo &conn) {
  String rxValue = chr.getStringValue();
  if (rxValue.length() > 0) {
    Serial.print("Received: ");
    Serial.println(rxValue);
  }
}

// Halts the sketch if a BLE setup step fails
void haltOnError(const char *step) {
  Serial.printf("ERROR: %s failed.\n", step);
  while (true) {
    delay(1000);
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println("\n\nWible ESP32 Serial Monitor\n");

  // Initialize BLE
  if (!BLE.begin("Wible")) haltOnError("BLE init");

  // Raise the maximum MTU the ESP32 will accept (default is 256 in core 4.x).
  // The actual MTU is still negotiated with the phone on each connection.
  BLE.setMTU(517);

  BLEServer server = BLE.createServer();
  if (!server) haltOnError("Server creation");
  server.onConnect(onDeviceConnect);
  server.onDisconnect(onDeviceDisconnect);

  // Create the BLE Service
  BLEService service = server.createService(UART_SERVICE_UUID);
  if (!service) haltOnError("Service creation");

  // Create the RX Characteristic (write no response)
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

  Serial.println("Device initialized. Advertising...");
}

void loop() {
  if (deviceConnected) {
    unsigned long currentMillis = millis(); // Get the current time

    // Check if the interval has passed
    if (currentMillis - previousMillis >= interval) {
      // Save the last time the event occurred
      previousMillis = currentMillis;

      // Prepare the value to send
      String counterString = "Counter value: " + String(counter) + "\n";

      // Write the counter value to remote device
      txCharacteristic.setValue(counterString);
      txCharacteristic.notify();

      // Increment the counter
      counter++;
    }
  }
}
