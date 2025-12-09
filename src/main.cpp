#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <BH1750.h>
#include <DHT.h>

// -------------------------- USER CONFIG --------------------------------
const char *WIFI_SSID = "";
const char *WIFI_PASSWORD = "";
const char *TB_ACCESS_TOKEN = "";

const char *TB_SERVER = "demo.thingsboard.io";
const int TB_PORT = 1883;

// -------------------------- PINS ---------------------------------------
#define LED1_PIN 12
#define LED2_PIN 13
#define DHTPIN 2
#define DHTTYPE DHT11

// I2C pins
#define I2C_SDA 4
#define I2C_SCL 5

// ----------------------- OBJECTS ---------------------------------------
WiFiClient espClient;
PubSubClient mqtt(espClient);
BH1750 lightMeter;
DHT dht(DHTPIN, DHTTYPE);

// Telemetry interval
unsigned long lastSend = 0;
const unsigned long SEND_INTERVAL = 5000;

// ----------------------- WIFI ------------------------------------------
void wifiConnect()
{
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting WiFi");
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi connected!");
}

// ---------------------- MQTT RPC HANDLER -------------------------------
void rpcCallback(char *topic, byte *payload, unsigned int length)
{
  Serial.println("\n--- RPC Received ---");
  Serial.print("Topic: ");
  Serial.println(topic);

  // Convert payload into string
  String jsonStr;
  for (uint i = 0; i < length; i++)
    jsonStr += (char)payload[i];
  Serial.print("Payload: ");
  Serial.println(jsonStr);

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, jsonStr);
  if (err)
  {
    Serial.println("JSON parse error!");
    return;
  }

  String method = doc["method"];
  bool hasParams = doc.containsKey("params");
  bool param = hasParams ? doc["params"].as<bool>() : false;

  // Extract request ID for response
  String topicStr = String(topic);
  int pos = topicStr.lastIndexOf('/');
  String requestId = topicStr.substring(pos + 1);

  // -----------------------------------------------------
  // RPC: getStateLED1
  // -----------------------------------------------------
  if (method == "getStateLED1")
  {
    bool state = digitalRead(LED1_PIN);
    StaticJsonDocument<64> resp;
    resp["state"] = state;

    char buffer[64];
    size_t n = serializeJson(resp, buffer);
    mqtt.publish(("v1/devices/me/rpc/response/" + requestId).c_str(), buffer, n);

    Serial.println("Responded getStateLED1");
    return;
  }

  if (method == "getStateLED2")
  {
    bool state = digitalRead(LED2_PIN);
    StaticJsonDocument<64> resp;
    resp["state"] = state;

    char buffer[64];
    size_t n = serializeJson(resp, buffer);
    mqtt.publish(("v1/devices/me/rpc/response/" + requestId).c_str(), buffer, n);

    Serial.println("Responded getStateLED2");
    return;
  }

  // -----------------------------------------------------
  // RPC: setLED1(true/false)
  // -----------------------------------------------------
  if (method == "setLED1" && hasParams)
  {
    digitalWrite(LED1_PIN, param ? HIGH : LOW);

    StaticJsonDocument<64> resp;
    resp["state"] = digitalRead(LED1_PIN);

    char buffer[64];
    size_t n = serializeJson(resp, buffer);
    mqtt.publish(("v1/devices/me/rpc/response/" + requestId).c_str(), buffer, n);

    Serial.println("LED1 updated");
    return;
  }

  // RPC: setLED2(true/false)
  if (method == "setLED2" && hasParams)
  {
    digitalWrite(LED2_PIN, param ? HIGH : LOW);

    StaticJsonDocument<64> resp;
    resp["state"] = digitalRead(LED2_PIN);

    char buffer[64];
    size_t n = serializeJson(resp, buffer);
    mqtt.publish(("v1/devices/me/rpc/response/" + requestId).c_str(), buffer, n);

    Serial.println("LED2 updated");
    return;
  }
}

// ---------------------- MQTT CONNECT ----------------------------------
void mqttConnect()
{
  mqtt.setServer(TB_SERVER, TB_PORT);
  mqtt.setCallback(rpcCallback);

  while (!mqtt.connected())
  {
    Serial.print("Connecting MQTT... ");

    if (mqtt.connect("ESP32C3", TB_ACCESS_TOKEN, NULL))
    {
      Serial.println("connected!");
      mqtt.subscribe("v1/devices/me/rpc/request/+");
    }
    else
    {
      Serial.print("failed, rc=");
      Serial.println(mqtt.state());
      delay(3000);
    }
  }
}

// ---------------------- TELEMETRY -------------------------------------
void sendTelemetry()
{
  float lux = NAN;
  float hum = dht.readHumidity();
  float temp = dht.readTemperature();
  float lx = lightMeter.readLightLevel();
  if (lx >= 0.0f && lx < 65535.0f)
    lux = lx;

  StaticJsonDocument<200> doc;
  doc["temperature"] = temp;
  doc["humidity"] = hum;
  doc["lux"] = lux;

  char buffer[200];
  size_t n = serializeJson(doc, buffer);

  mqtt.publish("v1/devices/me/telemetry", buffer, n);

  Serial.print("Telemetry sent: ");
  Serial.println(buffer);
}

// --------------------- SETUP -------------------------------------------
void setup()
{
  Serial.begin(115200);

  pinMode(LED1_PIN, OUTPUT);
  pinMode(LED2_PIN, OUTPUT);
  digitalWrite(LED1_PIN, LOW);
  digitalWrite(LED2_PIN, LOW);

  dht.begin();
  Wire.begin(I2C_SDA, I2C_SCL);
  // lightMeter.begin();
  if (!lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE))
  {
    Serial.println("[ERR] BH1750 init failed (check wiring/address)");
  }

  wifiConnect();
  mqttConnect();
}

// --------------------- LOOP --------------------------------------------
void loop()
{
  if (!mqtt.connected())
    mqttConnect();
  mqtt.loop();

  if (millis() - lastSend > SEND_INTERVAL)
  {
    lastSend = millis();
    sendTelemetry();
  }
}
