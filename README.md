# FreshBite Prototype

Responsive dashboard for the FreshBite smart-packaging prototype.

## Live ESP32 connection

The website supports **Firebase Realtime Database** as a live stream source. The ESP32 writes its latest readings to:

`/freshbite/latest`

Expected JSON:

```json
{
  "temperature": 24.8,
  "humidity": 58.0,
  "gas": 312,
  "timestamp": 1797517000000
}
```

- `temperature`: DHT22 temperature in °C
- `humidity`: DHT22 relative humidity in %
- `gas`: raw analog-to-digital converter (ADC) value from the MQ sensor; not ppm and not a direct spoilage score
- `timestamp`: Unix time in milliseconds

### Firebase setup

1. Create a Firebase project and add a **Realtime Database**.
2. In **Authentication → Sign-in method**, enable **Email/Password**.
3. Create a dedicated Email/Password account for the ESP32 device.
4. Copy the Web API key from Project settings → General, and copy the exact Realtime Database URL shown in the Firebase console.
5. Copy `esp32/secrets.example.h` to `esp32/secrets.h` on your computer. Fill in the Wi-Fi details, Firebase API key, database URL, and device account email/password. The real `secrets.h` is ignored by Git.
6. Open `esp32/freshbite_esp32_firebase.ino` in Arduino IDE. Install **DHT sensor library** by Adafruit, **Adafruit Unified Sensor**, and **FirebaseClient** by Mobizt. Use a recent Arduino-ESP32 3.x board package for the built-in certificate bundle call.
7. Upload the sketch to the ESP32 and open Serial Monitor at 115200 baud. Copy the printed Firebase device UID.
8. In Realtime Database → Rules, use the rules below, replacing `DEVICE_UID_FROM_SERIAL` with the printed UID:

```json
{
  "rules": {
    "freshbite": {
      "latest": {
        ".read": true,
        ".write": "auth != null && auth.uid === 'DEVICE_UID_FROM_SERIAL'"
      }
    }
  }
}
```

The readings are public-read so the hosted dashboard can stream them without a user login. Writes are restricted to the authenticated ESP32 account. Do not enable public writes.

### Website setup

Open the hosted FreshBite dashboard → Device Setup:
- Select **Firebase Realtime Database**
- Enter the Realtime Database URL from the console
- Set Database path to `freshbite/latest`
- Press **Save & connect**

The dashboard then receives updates through Firebase's real-time REST event stream.

## Hardware assumptions in the example sketch

- DHT22 DATA → ESP32 GPIO 4
- MQ sensor AO → ESP32 GPIO 34 **through a voltage divider**
- The MQ module may be powered from its rated supply, but its analog output at GPIO 34 must never exceed 3.3 V. All grounds must be common.

The LCD is not needed for cloud upload; it can remain on its existing wiring/code. The sketch currently uploads DHT22 and raw MQ ADC readings only.

## Demo mode

The dashboard keeps its sample-data mode. Sample readings are labeled as demo data and are not presented as live hardware measurements.
