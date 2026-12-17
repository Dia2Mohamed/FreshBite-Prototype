/*
  FreshBite ESP32 -> Firebase Realtime Database
  Hardware assumed from the current FreshBite wiring:
    DHT22 DATA -> GPIO 4
    MQ sensor AO -> GPIO 34 THROUGH a voltage divider (never feed 5V to GPIO34)

  Firebase path written by this sketch: /freshbite/latest
  The website reads this node as a live stream.

  Keep your real Wi-Fi and Firebase account details in secrets.h.
  Do not commit secrets.h to a public repository.
*/

#define ENABLE_USER_AUTH
#define ENABLE_DATABASE

#include <WiFi.h>
#include <DHT.h>
#include <FirebaseClient.h>
#include "ExampleFunctions.h"
#include "secrets.h"
#include <time.h>

#define DHT_PIN 4
#define DHT_TYPE DHT22
#define MQ_ANALOG_PIN 34
#define SEND_INTERVAL_MS 5000UL

DHT dht(DHT_PIN, DHT_TYPE);

SSL_CLIENT ssl_client;
using AsyncClient = AsyncClientClass;
AsyncClient firebaseClient(ssl_client);

UserAuth deviceAuth(FIREBASE_API_KEY, FIREBASE_DEVICE_EMAIL, FIREBASE_DEVICE_PASSWORD, 3000);
FirebaseApp firebaseApp;
RealtimeDatabase database;

unsigned long lastSendMs = 0;
bool printedDeviceUid = false;

void printFirebaseResult(AsyncResult &result) {
  if (!result.isResult()) return;

  if (result.isEvent()) {
    Firebase.printf("Firebase event: %s | code: %d\\n",
                    result.eventLog().message().c_str(),
                    result.eventLog().code());
  }

  if (result.isError()) {
    Firebase.printf("Firebase error: %s | code: %d\\n",
                    result.error().message().c_str(),
                    result.error().code());
  }

  if (result.available()) {
    Firebase.printf("Firebase response: %s\\n", result.c_str());
  }
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to Wi-Fi");
  unsigned long started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < 30000UL) {
    Serial.print('.');
    delay(400);
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Wi-Fi connected. ESP32 IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Wi-Fi connection timed out. The sketch will retry in loop().");
  }
}

void syncClock() {
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  Serial.print("Syncing clock");
  unsigned long started = millis();
  while (time(nullptr) < 1700000000 && millis() - started < 15000UL) {
    Serial.print('.');
    delay(500);
  }
  Serial.println();
  if (time(nullptr) >= 1700000000) {
    Serial.println("Clock synchronized.");
  } else {
    Serial.println("Clock not synchronized yet; timestamp will be retried on later uploads.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);

  dht.begin();
  analogReadResolution(12); // ESP32 ADC range: 0..4095

  connectWiFi();
  if (WiFi.status() == WL_CONNECTED) syncClock();

  // Verify HTTPS certificates using the ESP32 built-in CA certificate bundle.
  // Requires a recent Arduino-ESP32 3.x board package.
  ssl_client.useBuiltinCACertBundle();

  Serial.println("Initializing Firebase authentication...");
  initializeApp(firebaseClient, firebaseApp, getAuth(deviceAuth), auth_debug_print, "freshbiteAuth");
  firebaseApp.getApp<RealtimeDatabase>(database);
  database.url(FIREBASE_DATABASE_URL);

  Serial.println("FreshBite sensor uploader is ready.");
  Serial.println("Expected Firebase path: /freshbite/latest");
  Serial.println("MQ value is raw ADC only; it is not ppm or a spoilage score.");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    static unsigned long lastReconnect = 0;
    if (millis() - lastReconnect > 10000UL) {
      lastReconnect = millis();
      Serial.println("Wi-Fi disconnected; reconnecting...");
      WiFi.reconnect();
    }
  }

  firebaseApp.loop();

  if (firebaseApp.ready() && !printedDeviceUid) {
    printedDeviceUid = true;
    Serial.print("Firebase device UID (use this in the database write rule): ");
    Serial.println(firebaseApp.getUid());
  }

  if (millis() - lastSendMs >= SEND_INTERVAL_MS) {
    lastSendMs = millis();

    if (WiFi.status() != WL_CONNECTED || !firebaseApp.ready()) {
      Serial.println("Waiting for Wi-Fi/Firebase authentication...");
      return;
    }

    float temperature = dht.readTemperature();
    float humidity = dht.readHumidity();
    int gasRaw = analogRead(MQ_ANALOG_PIN);

    if (isnan(temperature) || isnan(humidity)) {
      Serial.println("DHT22 read failed. Check its VCC, GND and DATA wiring.");
      return;
    }

    time_t nowSeconds = time(nullptr);
    if (nowSeconds < 1700000000) {
      Serial.println("Waiting for valid network time; skipping upload this cycle.");
      syncClock();
      return;
    }
    unsigned long long timestampMs = (unsigned long long)nowSeconds * 1000ULL;

    char json[160];
    const int jsonLength = snprintf(
      json, sizeof(json),
      "{\\\"temperature\\\":%.1f,\\\"humidity\\\":%.1f,\\\"gas\\\":%d,\\\"timestamp\\\":%llu}",
      temperature, humidity, gasRaw, timestampMs
    );
    if (jsonLength <= 0 || jsonLength >= (int)sizeof(json)) {
      Serial.println("Could not format the sensor JSON; skipping this upload.");
      return;
    }

    Serial.println("Uploading FreshBite readings:");
    Serial.println(json);

    database.set<object_t>(firebaseClient,
                           "/freshbite/latest",
                           object_t(json),
                           printFirebaseResult,
                           "freshbiteUpload");
  }
}
