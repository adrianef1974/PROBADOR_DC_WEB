/*
  PROBADOR - PRUEBA INDEPENDIENTE INA219 + OLED + JOYSTICK
  Placa: ESP32-C3 Super Mini

  Conexiones:
    I2C SDA: GPIO 8 (OLED + INA219)
    I2C SCL: GPIO 9 (OLED + INA219)
    OLED VCC: 3.3V
    INA219 VCC: 3.3V
    GND: comun
    Joystick VRX: GPIO 0
    Joystick VRY: GPIO 1
    Joystick SW:  GPIO 2
    Joystick VCC: 3.3V

  Bibliotecas:
    - U8g2
    - Adafruit INA219
    - Adafruit BusIO

  Referencia de prueba funcional:
    Fuente: 5.5 V
    Carga: 20 ohm / 100 W
    Lectura observada: 282.9 mA
    Calibracion fina pendiente.

  IMPORTANTE:
    El INA219 convencional tiene un limite de medicion de bus de 26 V.
    No conectar directamente a fuentes de 30 V o 48 V.
    VIN+ y VIN- solo se conectan a una fuente/carga adecuada.
*/

#include <Wire.h>
#include <U8g2lib.h>
#include <Adafruit_INA219.h>

// ---------------- PINES ----------------
#define SDA_PIN 8
#define SCL_PIN 9

#define JOY_X 0
#define JOY_Y 1
#define JOY_SW 2

// ---------------- OLED ----------------
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(
  U8G2_R0,
  U8X8_PIN_NONE
);

// ---------------- INA219 ----------------
Adafruit_INA219 ina219;
bool ina219Detectado = false;

// ---------------- VARIABLES ----------------
int valorX = 0;
int valorY = 0;
bool boton = false;

float tension = 0;
float corriente = 0;
float potencia = 0;

int pantalla = 0;
unsigned long ultimoCambio = 0;

void setup() {
  Serial.begin(115200);

  pinMode(JOY_SW, INPUT_PULLUP);

  analogReadResolution(12);

  Wire.begin(SDA_PIN, SCL_PIN);

  oled.begin();
  oled.setFont(u8g2_font_6x12_tf);

  // Inicializar INA219
  ina219Detectado = ina219.begin(&Wire);

  if (ina219Detectado) {
    ina219.setCalibration_32V_2A();
  }

  Serial.println("PRUEBA ESP32-C3");
  Serial.println("----------------");

  if (ina219Detectado) {
    Serial.println("INA219 DETECTADO");
  } else {
    Serial.println("INA219 NO DETECTADO");
  }
}

void loop() {

  // Leer joystick
  valorX = analogRead(JOY_X);
  valorY = analogRead(JOY_Y);
  boton = !digitalRead(JOY_SW);

  // Navegar con joystick
  if (millis() - ultimoCambio > 250) {

    if (valorX < 1000) {
      pantalla--;
      if (pantalla < 0) pantalla = 2;
      ultimoCambio = millis();
    }

    if (valorX > 3000) {
      pantalla++;
      if (pantalla > 2) pantalla = 0;
      ultimoCambio = millis();
    }
  }

  // Lectura INA219
  if (ina219Detectado) {
    tension = ina219.getBusVoltage_V();
    corriente = ina219.getCurrent_mA();
    potencia = ina219.getPower_mW();
  }

  // Mostrar pantalla
  oled.clearBuffer();

  oled.setFont(u8g2_font_6x12_tf);

  if (pantalla == 0) {
    oled.drawStr(0, 12, "PRUEBA INA219");
    oled.drawHLine(0, 16, 128);

    oled.drawStr(0, 32, "Estado:");

    if (ina219Detectado) {
      oled.drawStr(55, 32, "DETECTADO");
    } else {
      oled.drawStr(55, 32, "NO DETECTADO");
    }

    oled.drawStr(0, 49, "Direccion I2C: 0x40");
    oled.drawStr(0, 62, "Joystick: OK");
  }

  if (pantalla == 1) {
    oled.drawStr(0, 12, "MEDICIONES INA219");
    oled.drawHLine(0, 16, 128);

    if (ina219Detectado) {
      char texto[32];

      snprintf(texto, sizeof(texto), "Voltaje: %.2f V", tension);
      oled.drawStr(0, 31, texto);

      snprintf(texto, sizeof(texto), "Corriente: %.1f mA", corriente);
      oled.drawStr(0, 45, texto);

      snprintf(texto, sizeof(texto), "Potencia: %.1f mW", potencia);
      oled.drawStr(0, 59, texto);
    } else {
      oled.drawStr(0, 38, "INA219 sin conexion");
    }
  }

  if (pantalla == 2) {
    oled.drawStr(0, 12, "JOYSTICK");
    oled.drawHLine(0, 16, 128);

    char texto[32];

    snprintf(texto, sizeof(texto), "X: %d", valorX);
    oled.drawStr(0, 32, texto);

    snprintf(texto, sizeof(texto), "Y: %d", valorY);
    oled.drawStr(0, 45, texto);

    oled.drawStr(0, 60, boton ? "BOTON: PRESIONADO" : "BOTON: LIBRE");
  }

  oled.sendBuffer();

  delay(100);
}
