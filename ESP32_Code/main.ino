
#define BLYNK_TEMPLATE_ID "TMPL3EwGe3Miz"
#define BLYNK_TEMPLATE_NAME "Smart Classroom Control"
#define BLYNK_AUTH_TOKEN "3b-jTgH-Knm6mJJyoT1grXathYSNPxn_"

#include <WiFi.h>
#include <WebServer.h>
#include <BlynkSimpleEsp32.h>
#include <ESP32Servo.h>
#include <SPIFFS.h>
#include <time.h>

// WIFI
char ssid[] = "Redmi 15 5G";
char pass[] = "12345678901";

// PIN CONFIGURATION
#define IR_PIN 27
#define SOUND_PIN 34
#define SERVO_PIN 13

#define GREEN_LED 18
#define YELLOW_LED 19
#define RED_LED 23
#define BUZZER 25

#define LED1 16
#define LED2 17
#define LED3 26
#define LED4 32

#define MOTOR_PIN 33

// SOUND CALIBRATION
// Replace these with actual readings from your sensor.
#define RAW_AT_70 500
#define RAW_AT_110 1800

Servo doorServo;
WebServer server(80);
BlynkTimer timer;

// STATUS
float soundDB = 0;
String lightStatus = "GREEN";
bool redPrevious = false;

bool led1State = false;
bool led2State = false;
bool led3State = false;
bool led4State = false;
bool motorState = false;

// GRAPH HISTORY
float graphValues[60];
int graphIndex = 0;
int graphCount = 0;

// TIME
String getTimeNow() {
  struct tm timeinfo;

  if (!getLocalTime(&timeinfo)) {
    return "Time unavailable";
  }

  char buffer[30];
  strftime(buffer, sizeof(buffer),
           "%d-%m-%Y %H:%M:%S", &timeinfo);

  return String(buffer);
}

// SOUND READING
int readSoundAmplitude() {
  unsigned long start = millis();

  int minimum = 4095;
  int maximum = 0;

  while (millis() - start < 50) {
    int value = analogRead(SOUND_PIN);

    if (value < minimum) minimum = value;
    if (value > maximum) maximum = value;
  }

  return maximum - minimum;
}

// APPROXIMATE CALIBRATED SOUND LEVEL
float calculateDB(int amplitude) {
  if (amplitude <= RAW_AT_70) {
    return constrain(
      (float)amplitude * 70.0 / RAW_AT_70,
      0.0, 70.0
    );
  }

  if (amplitude <= RAW_AT_110) {
    return 70.0 +
      (float)(amplitude - RAW_AT_70) *
      40.0 / (RAW_AT_110 - RAW_AT_70);
  }

  return 110.0 +
    (float)(amplitude - RAW_AT_110) * 40.0 /
    RAW_AT_110;
}

// STORE RED LIGHT RECORD
void saveRedRecord() {
  File file = SPIFFS.open("/red_records.txt", FILE_APPEND);

  if (file) {
    file.println(getTimeNow());
    file.close();
  }
}

// NOISE CONTROL
void monitorSound() {

  int amplitude = readSoundAmplitude();
  soundDB = calculateDB(amplitude);

  graphValues[graphIndex] = soundDB;
  graphIndex = (graphIndex + 1) % 60;

  if (graphCount < 60) graphCount++;

  if (soundDB <= 70) {

    digitalWrite(GREEN_LED, HIGH);
    digitalWrite(YELLOW_LED, LOW);
    digitalWrite(RED_LED, LOW);
    digitalWrite(BUZZER, LOW);

    lightStatus = "GREEN";
  }

  else if (soundDB <= 110) {

    digitalWrite(GREEN_LED, LOW);
    digitalWrite(YELLOW_LED, HIGH);
    digitalWrite(RED_LED, LOW);
    digitalWrite(BUZZER, LOW);

    lightStatus = "YELLOW";
  }

  else {

    digitalWrite(GREEN_LED, LOW);
    digitalWrite(YELLOW_LED, LOW);
    digitalWrite(RED_LED, HIGH);
    digitalWrite(BUZZER, HIGH);

    lightStatus = "RED";
  }

  bool redNow = (lightStatus == "RED");

  // Notify only when RED first turns ON
  if (redNow && !redPrevious) {

    saveRedRecord();

    Blynk.logEvent(
      "red_light_on",
      "Warning! Classroom noise level exceeded 110 dB."
    );
  }

  redPrevious = redNow;

  Blynk.virtualWrite(V5, soundDB);
  Blynk.virtualWrite(V6, lightStatus);
}

// IR SENSOR AND SERVO
void monitorDoor() {

  if (digitalRead(IR_PIN) == LOW) {
    doorServo.write(0);
  }
  else {
    doorServo.write(90);
  }
}

// BLYNK LED CONTROLS
BLYNK_WRITE(V0) {
  led1State = param.asInt();
  digitalWrite(LED1, led1State);
}

BLYNK_WRITE(V1) {
  led2State = param.asInt();
  digitalWrite(LED2, led2State);
}

BLYNK_WRITE(V2) {
  led3State = param.asInt();
  digitalWrite(LED3, led3State);
}

BLYNK_WRITE(V3) {
  led4State = param.asInt();
  digitalWrite(LED4, led4State);
}

// BLYNK MOTOR CONTROL
BLYNK_WRITE(V4) {
  motorState = param.asInt();
  digitalWrite(MOTOR_PIN, motorState);
}

// WEBSITE


const char webpage[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Classroom Monitoring</title>

<script src="https://cdn.jsdelivr.net/npm/chart.js"></script>

<style>
body {
  font-family: Arial;
  background: #17152c;
  color: white;
  text-align: center;
  padding: 15px;
}

.card {
  background: #292544;
  padding: 20px;
  margin: 15px auto;
  border-radius: 12px;
  max-width: 650px;
}

h1 {
  color: #c6a8ff;
}

#level {
  font-size: 45px;
}

#status {
  font-size: 25px;
}

canvas {
  background: white;
  border-radius: 8px;
}
</style>
</head>

<body>

<h1>SMART CLASSROOM MONITORING</h1>

<div class="card">
<h2>Current Noise Level</h2>
<div id="level">-- dB</div>
</div>

<div class="card">
<h2>Noise Status</h2>
<div id="status">Loading...</div>
</div>

<div class="card">
<h2>Live Noise Graph</h2>
<canvas id="noiseChart"></canvas>
</div>

<div class="card">
<h2>Red Light Activation Records</h2>
<div id="records">Loading...</div>
</div>

<script>

const ctx = document.getElementById('noiseChart');

const chart = new Chart(ctx, {
  type: 'line',
  data: {
    labels: [],
    datasets: [{
      label: 'Noise Level (dB)',
      data: [],
      borderColor: 'red',
      tension: 0.3
    }]
  },
  options: {
    animation: false,
    scales: {
      y: {
        min: 0,
        max: 150
      }
    }
  }
});

async function updateData() {
  try {

    const response = await fetch('/data');
    const data = await response.json();

    document.getElementById('level').innerText =
      data.sound.toFixed(1) + ' dB';

    document.getElementById('status').innerText =
      data.light;

    chart.data.labels.push(data.time);

    chart.data.datasets[0].data.push(data.sound);

    if (chart.data.labels.length > 60) {
      chart.data.labels.shift();
      chart.data.datasets[0].data.shift();
    }

    chart.update('none');

    const rec = await fetch('/records');

    const records = await rec.text();

    document.getElementById('records').innerText =
      records || 'No records yet';

  } catch (error) {
    console.log(error);
  }
}

setInterval(updateData, 1000);

updateData();

</script>

</body>
</html>
)rawliteral";


// WEBSITE DATA
void handleData() {

  String json = "{";

  json += "\"sound\":" + String(soundDB, 1) + ",";
  json += "\"light\":\"" + lightStatus + "\",";
  json += "\"time\":\"" + getTimeNow() + "\"";

  json += "}";

  server.send(200, "application/json", json);
}

// RED RECORDS
void handleRecords() {

  File file = SPIFFS.open("/red_records.txt", FILE_READ);

  String records = "";

  if (file) {
    records = file.readString();
    file.close();
  }

  server.send(200, "text/plain", records);
}

// SETUP
void setup() {

  Serial.begin(115200);

  pinMode(IR_PIN, INPUT);

  pinMode(GREEN_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  pinMode(LED1, OUTPUT);
  pinMode(LED2, OUTPUT);
  pinMode(LED3, OUTPUT);
  pinMode(LED4, OUTPUT);

  pinMode(MOTOR_PIN, OUTPUT);

  analogReadResolution(12);

  doorServo.setPeriodHertz(50);
  doorServo.attach(SERVO_PIN, 500, 2400);
  doorServo.write(0);

  if (!SPIFFS.begin(true)) {
    Serial.println("SPIFFS error");
  }

  WiFi.begin(ssid, pass);

  Serial.print("Connecting to WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi Connected!");

  Serial.print("Website IP: ");
  Serial.println(WiFi.localIP());

  configTime(
    19800, 0,
    "pool.ntp.org",
    "time.google.com"
  );

  Blynk.config(BLYNK_AUTH_TOKEN);

  Blynk.connect(10000);

  server.on("/", []() {
    server.send_P(200, "text/html", webpage);
  });

  server.on("/data", handleData);
  server.on("/records", handleRecords);

  server.begin();

  timer.setInterval(300L, monitorDoor);
  timer.setInterval(1000L, monitorSound);

  Serial.println("Smart Classroom Started!");
}

// LOOP
void loop() {

  Blynk.run();
  timer.run();
  server.handleClient();

}
