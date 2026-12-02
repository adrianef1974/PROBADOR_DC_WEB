/*
  ============================================================
  PRUEBA WIFI - ESP32-C3 + OLED + JOYSTICK
  ============================================================

  OLED I2C:
    SDA -> GPIO 8
    SCL -> GPIO 9

  JOYSTICK:
    VRX -> GPIO 0
    VRY -> GPIO 1
    SW  -> GPIO 2

  MENU:
    1 - ESCANEAR WIFI
    2 - EMERGENCIA

  ESCANEAR WIFI:
    - Busca redes disponibles
    - Selecciona una red
    - Ingresa contraseña con joystick
    - Contraseña visible
    - Intenta conectar
    - Muestra IP
    - Levanta servidor web

  EMERGENCIA:
    - ESP32 crea su propia red WiFi
    - SSID: PROBADOR-C3
    - IP: 192.168.4.1
    - Levanta servidor web
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <U8g2lib.h>

// ============================================================
// PINES
// ============================================================

#define SDA_PIN 8
#define SCL_PIN 9

#define JOY_X 0
#define JOY_Y 1
#define JOY_SW 2

// ============================================================
// OLED
// ============================================================

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);

// ============================================================
// WEB SERVER
// ============================================================

WebServer server(80);

// ============================================================
// WIFI EMERGENCIA
// ============================================================

const char* AP_SSID = "PROBADOR-C3";
const char* AP_PASSWORD = "12345678";

// ============================================================
// VARIABLES
// ============================================================

const int MAX_NETWORKS = 20;

String networks[MAX_NETWORKS];
int networkCount = 0;

int selectedNetwork = 0;

String wifiPassword = "";

bool wifiConnected = false;
bool emergencyMode = false;

// ============================================================
// JOYSTICK
// ============================================================

bool joystickPressed() {
  return digitalRead(JOY_SW) == LOW;
}

bool joyUp() {
  return analogRead(JOY_Y) < 1000;
}

bool joyDown() {
  return analogRead(JOY_Y) > 3000;
}

bool joyLeft() {
  return analogRead(JOY_X) < 1000;
}

bool joyRight() {
  return analogRead(JOY_X) > 3000;
}

// ============================================================
// ESPERA SOLTAR JOYSTICK
// ============================================================

void waitRelease() {
  while (joystickPressed()) {
    delay(20);
  }
  delay(150);
}

// ============================================================
// MOSTRAR TEXTO
// ============================================================

void showText(String line1,
              String line2 = "",
              String line3 = "",
              String line4 = "") {

  oled.clearBuffer();

  oled.setFont(u8g2_font_6x10_tf);

  oled.drawStr(0, 10, line1.c_str());
  oled.drawStr(0, 25, line2.c_str());
  oled.drawStr(0, 40, line3.c_str());
  oled.drawStr(0, 55, line4.c_str());

  oled.sendBuffer();
}

// ============================================================
// PAGINA WEB
// ============================================================

void handleRoot() {

  String html;

  html += "<!DOCTYPE html>";
  html += "<html>";
  html += "<head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<title>PROBADOR DC</title>";
  html += "</head>";

  html += "<body>";
  html += "<h1>PROBADOR DC</h1>";

  if (emergencyMode) {

    html += "<h2>MODO EMERGENCIA</h2>";
    html += "<p>WiFi creado por ESP32-C3</p>";
    html += "<p>SSID: PROBADOR-C3</p>";

  } else {

    html += "<h2>WIFI CONECTADO</h2>";
    html += "<p>Red: ";
    html += WiFi.SSID();
    html += "</p>";

  }

  html += "<p>IP: ";
  html += WiFi.localIP().toString();
  html += "</p>";

  html += "<p>Servidor web funcionando correctamente.</p>";

  html += "</body>";
  html += "</html>";

  server.send(200, "text/html", html);
}

// ============================================================
// SERVIDOR WEB
// ============================================================

void startWebServer() {

  server.on("/", handleRoot);

  server.begin();

  Serial.println("Servidor web iniciado");
}

// ============================================================
// ESCANEAR WIFI
// ============================================================

void scanWiFi() {

  showText("ESCANEANDO WIFI...",
           "Espere...");

  WiFi.mode(WIFI_STA);

  delay(300);

  int count = WiFi.scanNetworks();

  networkCount = 0;

  for (int i = 0;
       i < count && networkCount < MAX_NETWORKS;
       i++) {

    networks[networkCount] = WiFi.SSID(i);

    networkCount++;
  }

  WiFi.scanDelete();

  if (networkCount == 0) {

    showText("NO HAY REDES",
             "DETECTADAS",
             "",
             "Pulsar para volver");

    while (!joystickPressed()) {
      delay(20);
    }

    waitRelease();

    return;
  }

  selectNetwork();
}

// ============================================================
// SELECCIONAR RED
// ============================================================

void selectNetwork() {

  selectedNetwork = 0;

  while (true) {

    oled.clearBuffer();

    oled.setFont(u8g2_font_6x10_tf);

    oled.drawStr(0, 10, "SELECCIONAR WIFI");

    int first = selectedNetwork;

    if (first > networkCount - 4) {
      first = networkCount - 4;
    }

    if (first < 0) {
      first = 0;
    }

    for (int i = 0; i < 4; i++) {

      int index = first + i;

      if (index >= networkCount) {
        break;
      }

      String line;

      if (index == selectedNetwork) {
        line = "> ";
      } else {
        line = "  ";
      }

      line += networks[index];

      oled.drawStr(0, 22 + i * 10, line.c_str());
    }

    oled.sendBuffer();

    if (joyUp()) {

      selectedNetwork--;

      if (selectedNetwork < 0) {
        selectedNetwork = networkCount - 1;
      }

      delay(200);
    }

    if (joyDown()) {

      selectedNetwork++;

      if (selectedNetwork >= networkCount) {
        selectedNetwork = 0;
      }

      delay(200);
    }

    if (joystickPressed()) {

      waitRelease();

      enterPassword();

      return;
    }

    delay(30);
  }
}

// ============================================================
// TECLADO
// ============================================================

const char keyboard[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
  "abcdefghijklmnopqrstuvwxyz"
  "0123456789"
  "!@#$%&*-_+=.?";

int keyboardLength = sizeof(keyboard) - 1;

// ============================================================
// INGRESAR CONTRASEÑA
// ============================================================

void enterPassword() {

  wifiPassword = "";

  int charIndex = 0;

  while (true) {

    oled.clearBuffer();

    oled.setFont(u8g2_font_6x10_tf);

    oled.drawStr(0, 10, "CONTRASENA:");

    String visiblePassword = wifiPassword;

    oled.drawStr(0, 23, visiblePassword.c_str());

    String currentChar;

    currentChar += keyboard[charIndex];

    oled.drawStr(0, 38, "CHAR:");

    oled.setFont(u8g2_font_8x13B_tf);

    oled.drawStr(35, 39, currentChar.c_str());

    oled.setFont(u8g2_font_6x10_tf);

    oled.drawStr(0, 54, "<BORRAR  OK=AGREGAR");

    oled.sendBuffer();

    // ARRIBA
    if (joyUp()) {

      charIndex--;

      if (charIndex < 0) {
        charIndex = keyboardLength - 1;
      }

      delay(180);
    }

    // ABAJO
    if (joyDown()) {

      charIndex++;

      if (charIndex >= keyboardLength) {
        charIndex = 0;
      }

      delay(180);
    }

    // DERECHA = AGREGAR
    if (joyRight()) {

      wifiPassword += keyboard[charIndex];

      delay(180);
    }

    // IZQUIERDA = BORRAR
    if (joyLeft()) {

      if (wifiPassword.length() > 0) {
        wifiPassword.remove(wifiPassword.length() - 1);
      }

      delay(180);
    }

    // PULSAR = CONFIRMAR
    if (joystickPressed()) {

      waitRelease();

      connectWiFi();

      return;
    }

    delay(20);
  }
}

// ============================================================
// CONECTAR WIFI
// ============================================================

void connectWiFi() {

  WiFi.mode(WIFI_STA);

  WiFi.begin(
    networks[selectedNetwork].c_str(),
    wifiPassword.c_str()
  );

  showText("CONECTANDO...",
           networks[selectedNetwork],
           "",
           "Espere...");

  Serial.print("Conectando a: ");
  Serial.println(networks[selectedNetwork]);

  unsigned long startTime = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - startTime < 15000) {

    delay(300);
  }

  if (WiFi.status() == WL_CONNECTED) {

    wifiConnected = true;
    emergencyMode = false;

    String ip = WiFi.localIP().toString();

    showText("WIFI CONECTADO",
             networks[selectedNetwork],
             "IP:",
             ip);

    Serial.println();
    Serial.println("WIFI CONECTADO");
    Serial.print("IP: ");
    Serial.println(ip);

    startWebServer();

    delay(3000);

  } else {

    wifiConnected = false;

    showText("ERROR WIFI",
             "NO SE PUDO",
             "CONECTAR",
             "Pulsar para volver");

    Serial.println("No se pudo conectar");

    while (!joystickPressed()) {
      delay(20);
    }

    waitRelease();
  }
}

// ============================================================
// MODO EMERGENCIA
// ============================================================

void emergencyWiFi() {

  emergencyMode = true;
  wifiConnected = false;

  WiFi.disconnect(true);

  delay(500);

  WiFi.mode(WIFI_AP);

  bool result = WiFi.softAP(
    AP_SSID,
    AP_PASSWORD
  );

  if (result) {

    IPAddress ip = WiFi.softAPIP();

    String ipText = ip.toString();

    showText("MODO EMERGENCIA",
             "SSID: PROBADOR-C3",
             "IP:",
             ipText);

    Serial.println();
    Serial.println("MODO EMERGENCIA");
    Serial.println("SSID: PROBADOR-C3");
    Serial.print("IP: ");
    Serial.println(ipText);

    startWebServer();

  } else {

    showText("ERROR AP",
             "NO SE PUDO",
             "CREAR WIFI");

    Serial.println("Error creando AP");
  }
}

// ============================================================
// MENU PRINCIPAL
// ============================================================

void mainMenu() {

  int option = 0;

  while (true) {

    oled.clearBuffer();

    oled.setFont(u8g2_font_6x10_tf);

    oled.drawStr(0, 10, "MENU WIFI");

    if (option == 0) {
      oled.drawStr(0, 28, "> ESCANEAR WIFI");
      oled.drawStr(0, 43, "  EMERGENCIA");
    } else {
      oled.drawStr(0, 28, "  ESCANEAR WIFI");
      oled.drawStr(0, 43, "> EMERGENCIA");
    }

    oled.drawStr(0, 60, "JOY=SELECCIONAR");

    oled.sendBuffer();

    // ARRIBA
    if (joyUp()) {

      option--;

      if (option < 0) {
        option = 1;
      }

      delay(200);
    }

    // ABAJO
    if (joyDown()) {

      option++;

      if (option > 1) {
        option = 0;
      }

      delay(200);
    }

    // SELECCIONAR
    if (joystickPressed()) {

      waitRelease();

      if (option == 0) {
        scanWiFi();
      } else {
        emergencyWiFi();
      }

      return;
    }

    delay(20);
  }
}

// ============================================================
// SETUP
// ============================================================

void setup() {

  Serial.begin(115200);

  pinMode(JOY_SW, INPUT_PULLUP);

  Wire.begin(
    SDA_PIN,
    SCL_PIN
  );

  oled.begin();

  oled.clearBuffer();

  oled.setFont(u8g2_font_6x10_tf);

  oled.drawStr(0, 20, "PROBADOR DC");
  oled.drawStr(0, 35, "PRUEBA WIFI");
  oled.drawStr(0, 50, "ESP32-C3");

  oled.sendBuffer();

  delay(2000);

  mainMenu();
}

// ============================================================
// LOOP
// ============================================================

void loop() {

  server.handleClient();

  // Si no estamos conectados ni en AP,
  // volvemos al menú.
  if (!wifiConnected && !emergencyMode) {
    mainMenu();
  }

  delay(2);
}
