#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Preferences.h>
#include <math.h>

// ---------------- PANTALLA OLED ----------------
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(
  U8G2_R0,
  U8X8_PIN_NONE
);

// ---------------- PINES ESP32-C3 ----------------
#define PIN_SDA       8
#define PIN_SCL       9

#define PIN_JOY_X     0
#define PIN_JOY_Y     1
#define PIN_JOY_SW    2

#define PIN_ZMPT      3

// ---------------- MEDICION ----------------
const int MUESTRAS = 1200;
const int INTERVALO_US = 200;

float factorCalibracion = 20.0;

const float FACTOR_MIN = 0.1;
const float FACTOR_MAX = 500.0;

// ---------------- MEMORIA ----------------
Preferences memoria;

// ---------------- VARIABLES ----------------
float tensionAC = 0;
float salidaRMS = 0;

unsigned long ultimoAjuste = 0;
unsigned long ultimoBoton = 0;

bool botonAnterior = HIGH;

// =================================================
// MEDICION RMS DEL ZMPT101B
// =================================================
float medirRMS() {
  double suma = 0;
  double sumaCuadrados = 0;

  for (int i = 0; i < MUESTRAS; i++) {
    int lectura = analogRead(PIN_ZMPT);
    suma += lectura;
    delayMicroseconds(INTERVALO_US);
  }

  double promedio = suma / MUESTRAS;

  for (int i = 0; i < MUESTRAS; i++) {
    int lectura = analogRead(PIN_ZMPT);
    double diferencia = lectura - promedio;
    sumaCuadrados += diferencia * diferencia;
    delayMicroseconds(INTERVALO_US);
  }

  double rms = sqrt(sumaCuadrados / MUESTRAS);
  float voltiosADC = rms * (3.3 / 4095.0);

  return voltiosADC;
}

// =================================================
// AJUSTE CON JOYSTICK
// =================================================
void ajustarCalibracion() {
  int joystickY = analogRead(PIN_JOY_Y);

  if (millis() - ultimoAjuste < 180) return;

  float paso;

  if (factorCalibracion < 10) paso = 0.1;
  else if (factorCalibracion < 100) paso = 1.0;
  else paso = 5.0;

  if (joystickY < 1200) {
    factorCalibracion += paso;
    factorCalibracion = min(factorCalibracion, FACTOR_MAX);
    ultimoAjuste = millis();
  }

  if (joystickY > 2800) {
    factorCalibracion -= paso;
    factorCalibracion = max(factorCalibracion, FACTOR_MIN);
    ultimoAjuste = millis();
  }
}

// =================================================
// GUARDAR CALIBRACION
// =================================================
void guardarCalibracion() {
  memoria.putFloat("factor", factorCalibracion);

  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(10, 25, "CALIBRACION");
  oled.drawStr(10, 43, "GUARDADA");
  oled.sendBuffer();

  delay(1000);
}

// =================================================
// MOSTRAR DATOS
// =================================================
void mostrarPantalla() {
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);

  oled.drawStr(0, 10, "PRUEBA ZMPT101B");
  oled.drawHLine(0, 14, 128);

  oled.setFont(u8g2_font_helvB14_tf);
  oled.setCursor(0, 34);
  oled.print(tensionAC, 2);
  oled.print(" V");

  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(0, 47, "AC RMS");

  oled.setCursor(0, 60);
  oled.print("Factor:");
  oled.print(factorCalibracion, 1);

  oled.sendBuffer();
}

// =================================================
// CONFIGURACION
// =================================================
void setup() {
  Serial.begin(115200);

  pinMode(PIN_JOY_SW, INPUT_PULLUP);

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_ZMPT, ADC_11db);

  Wire.begin(PIN_SDA, PIN_SCL);
  oled.begin();

  memoria.begin("zmpt", false);

  factorCalibracion = memoria.getFloat("factor", 20.0);

  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(10, 25, "INICIANDO ZMPT");
  oled.drawStr(10, 43, "ESPERE...");
  oled.sendBuffer();

  delay(1200);
}

// =================================================
// PROGRAMA PRINCIPAL
// =================================================
void loop() {
  salidaRMS = medirRMS();
  tensionAC = salidaRMS * factorCalibracion;

  ajustarCalibracion();

  bool botonActual = digitalRead(PIN_JOY_SW);

  if (botonAnterior == HIGH && botonActual == LOW) {
    if (millis() - ultimoBoton > 300) {
      guardarCalibracion();
      ultimoBoton = millis();
    }
  }

  botonAnterior = botonActual;

  mostrarPantalla();

  Serial.print("Salida RMS: ");
  Serial.print(salidaRMS, 4);
  Serial.print(" V | Factor: ");
  Serial.print(factorCalibracion, 2);
  Serial.print(" | Tension AC: ");
  Serial.print(tensionAC, 2);
  Serial.println(" V");
}
