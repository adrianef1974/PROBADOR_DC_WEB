#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_ADS1X15.h>
#include <Adafruit_INA219.h>
#include <math.h>

// ============================================================
// PROBADOR DE MODULOS: ACS712 + ZMPT101B BAJO + ADS1115
//                         + INA219 + LCD 20x4
// ESP32 DEVKIT V1
//
// ADS1115:
//   A0 = ACS712 OUT
//   A1 = ZMPT101B de baja tension OUT
//
// INA219: SOLO se utiliza para medir tension DC de bus.
// La corriente de ensayo se obtiene por ACS712 + ADS1115.
//
// IMPORTANTE:
// - El factor ZMPT se aplica como V_AC = RMS_ADC * FACTOR.
// - La tabla de factores es experimental, con capacitor en serie.
// - Rango de uso inicial limitado a 2.6..12.4 V AC.
// - No conectar OUT a ADS1115 hasta verificar que la tension
//   instantanea nunca exceda los limites de alimentacion del ADC.
// - ACS712 alimentado a 5 V puede entregar una señal AC con
//   picos superiores a 3.3 V. Usar acondicionamiento/divisor
//   adecuado y considerar su relacion en la conversion.
// - Este sketch es de prueba; no acciona reles ni potencia.
// ============================================================

// ---------------- LCD ----------------
#define LCD_ADDR 0x27
#define LCD_COLS 20
#define LCD_ROWS 4

// ---------------- I2C ----------------
#define PIN_SDA 21
#define PIN_SCL 22

// ---------------- ADS1115 ----------------
#define ADS_ADDR 0x48
#define ACS_CHANNEL 0       // A0
#define ZMPT_CHANNEL 1      // A1
#define NUM_MUESTRAS 430    // Aproximadamente 0.5 s a 860 SPS

// ---------------- ACS712 ----------------
// Sensibilidad DC experimental confirmada: aprox. 68 mV/A.
// Sensibilidad AC provisional: debe validarse con las muestras ADC.
const float SENS_DC_V_A = 0.068f;
const float SENS_AC_V_A = 0.064f;  // PROVISIONAL

// ---------------- ZMPT101B BAJO ----------------
// Tabla experimental: tension real AC -> factor F.
// Capacitor conectado en serie con el modulo ZMPT.
// Solo se usa el tramo hasta 12.4 V para esta prueba.
struct PuntoZMPT {
  float voltiosReales;
  float factor;
};

const PuntoZMPT tablaZMPT[] = {
  {2.6f,  63.0f},
  {5.2f,  75.0f},
  {6.4f,  73.0f},
  {12.4f, 79.0f}
};

const int CANT_PUNTOS_ZMPT =
  sizeof(tablaZMPT) / sizeof(tablaZMPT[0]);

const float ZMPT_MIN_V = 2.6f;
const float ZMPT_MAX_V = 12.4f;

// ---------------- Actualizacion ----------------
#define INTERVALO_LCD 250

LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS);
Adafruit_ADS1115 ads;
Adafruit_INA219 ina219;

bool adsOK = false;
bool inaOK = false;

char modo = 'A'; // A = corriente AC, D = corriente DC

// ACS712
float ceroACS_V = 0.0f;
float ruidoACS_AC_V = 0.0f;
float acsMedia_V = 0.0f;
float acsRmsAC_V = 0.0f;
float corrienteDC_A = 0.0f;
float corrienteAC_A = 0.0f;

// ZMPT
float zmptMedia_V = 0.0f;
float zmptRms_V = 0.0f;
float zmptFactor = 0.0f;
float zmptVoltajeAC_V = 0.0f;
bool zmptEnRango = false;

// INA219: tension DC unicamente
float inaVoltajeDC_V = 0.0f;

// ============================================================
// UTILIDADES LCD
// ============================================================

void mostrarLinea(byte fila, const char *texto) {
  char buffer[LCD_COLS + 1];
  snprintf(buffer, sizeof(buffer), "%-20.20s", texto);
  lcd.setCursor(0, fila);
  lcd.print(buffer);
}

// ============================================================
// LECTURA DE UN CANAL ADS1115
// Se usa conversion single-shot para garantizar una conversion
// nueva por muestra. A 860 SPS, 430 muestras equivalen aprox.
// a medio segundo por canal.
// ============================================================

float leerCanalVoltios(uint8_t canal) {
  int16_t cuenta = ads.readADC_SingleEnded(canal);
  return (float)cuenta * 4.096f / 32768.0f; // GAIN_ONE
}

// ============================================================
// CALCULO MEDIA Y RMS AC DE UN CANAL
// RMS de la componente alterna: se elimina la media DC.
// ============================================================

void adquirirMediaYRMS(uint8_t canal, float &media, float &rmsAC) {
  double suma = 0.0;
  double sumaCuadrados = 0.0;

  for (int i = 0; i < NUM_MUESTRAS; i++) {
    float v = leerCanalVoltios(canal);
    suma += v;
    sumaCuadrados += (double)v * (double)v;
  }

  media = (float)(suma / NUM_MUESTRAS);

  double mediaCuadratica = sumaCuadrados / NUM_MUESTRAS;
  double varianza = mediaCuadratica - (double)media * (double)media;

  if (varianza < 0.0) varianza = 0.0;
  rmsAC = sqrtf((float)varianza);
}

// ============================================================
// CALIBRAR CERO ACS712
// Debe realizarse sin corriente en el conductor IP+ / IP-.
// ============================================================

void calibrarCeroACS() {
  Serial.println();
  Serial.println(F("CALIBRANDO CERO ACS712"));
  Serial.println(F("No debe circular corriente."));

  adquirirMediaYRMS(ACS_CHANNEL, ceroACS_V, ruidoACS_AC_V);

  Serial.print(F("Cero ACS: "));
  Serial.print(ceroACS_V, 5);
  Serial.println(F(" V"));

  Serial.print(F("Ruido AC inicial: "));
  Serial.print(ruidoACS_AC_V, 5);
  Serial.println(F(" V"));
}

// ============================================================
// FACTOR ZMPT POR INTERPOLACION LINEAL
// La tabla contiene factores ajustados experimentalmente.
// ============================================================

float obtenerFactorZMPT(float tensionEstimada, bool &enRango) {
  enRango = (tensionEstimada >= ZMPT_MIN_V &&
             tensionEstimada <= ZMPT_MAX_V);

  if (tensionEstimada <= tablaZMPT[0].voltiosReales) {
    return tablaZMPT[0].factor;
  }

  if (tensionEstimada >= tablaZMPT[CANT_PUNTOS_ZMPT - 1].voltiosReales) {
    return tablaZMPT[CANT_PUNTOS_ZMPT - 1].factor;
  }

  for (int i = 0; i < CANT_PUNTOS_ZMPT - 1; i++) {
    float v1 = tablaZMPT[i].voltiosReales;
    float v2 = tablaZMPT[i + 1].voltiosReales;

    if (tensionEstimada >= v1 && tensionEstimada <= v2) {
      float f1 = tablaZMPT[i].factor;
      float f2 = tablaZMPT[i + 1].factor;
      float proporcion = (tensionEstimada - v1) / (v2 - v1);
      return f1 + proporcion * (f2 - f1);
    }
  }

  enRango = false;
  return tablaZMPT[0].factor;
}

// ============================================================
// CALCULAR TENSION ZMPT
// Se resuelve iterativamente porque el factor depende de la
// tension real aproximada: V = RMS_ADC * F(V).
// No se extrapola fuera de 2.6..12.4 V.
// ============================================================

void calcularZMPT() {
  adquirirMediaYRMS(ZMPT_CHANNEL, zmptMedia_V, zmptRms_V);

  if (zmptRms_V < 0.001f) {
    zmptVoltajeAC_V = 0.0f;
    zmptFactor = 0.0f;
    zmptEnRango = false;
    return;
  }

  float factor = 79.0f;
  float tension = zmptRms_V * factor;
  bool rango = false;

  for (int i = 0; i < 5; i++) {
    factor = obtenerFactorZMPT(tension, rango);
    tension = zmptRms_V * factor;
  }

  zmptFactor = factor;
  zmptVoltajeAC_V = tension;
  zmptEnRango = (tension >= ZMPT_MIN_V && tension <= ZMPT_MAX_V);
}

// ============================================================
// CALCULAR CORRIENTE ACS712
// ============================================================

void calcularCorrienteACS() {
  if (modo == 'D') {
    float delta = ceroACS_V - acsMedia_V;

    // En el sentido DC ensayado, OUT disminuye con la corriente.
    if (delta < 0.0f) delta = 0.0f;

    corrienteDC_A = delta / SENS_DC_V_A;
  }

  float rmsCorregido2 =
    acsRmsAC_V * acsRmsAC_V -
    ruidoACS_AC_V * ruidoACS_AC_V;

  if (rmsCorregido2 < 0.0f) rmsCorregido2 = 0.0f;

  float rmsCorregido = sqrtf(rmsCorregido2);
  corrienteAC_A = rmsCorregido / SENS_AC_V_A;
}

// ============================================================
// INA219: SOLO TENSION DC
// No se utiliza su lectura de corriente para el ensayo.
// ============================================================

void leerINA219() {
  if (!inaOK) return;
  inaVoltajeDC_V = ina219.getBusVoltage_V();
}

// ============================================================
// LCD
// ============================================================

void actualizarLCD() {
  char linea[32];

  if (zmptEnRango) {
    snprintf(linea, sizeof(linea), "ZMPT BAJO:%5.2fV AC",
             zmptVoltajeAC_V);
  } else {
    snprintf(linea, sizeof(linea), "ZMPT: FUERA RANGO");
  }
  mostrarLinea(0, linea);

  if (modo == 'D') {
    snprintf(linea, sizeof(linea), "ACS DC:%6.3f A",
             corrienteDC_A);
  } else {
    snprintf(linea, sizeof(linea), "ACS AC:%6.3f A",
             corrienteAC_A);
  }
  mostrarLinea(1, linea);

  if (inaOK) {
    snprintf(linea, sizeof(linea), "INA219 DC:%6.2f V",
             inaVoltajeDC_V);
  } else {
    snprintf(linea, sizeof(linea), "INA219 NO DETECTADO");
  }
  mostrarLinea(2, linea);

  if (zmptEnRango) {
    snprintf(linea, sizeof(linea), "F:%2.0f RMS:%1.3fV",
             zmptFactor, zmptRms_V);
  } else {
    snprintf(linea, sizeof(linea), "ZMPT RMS:%1.3fV F:--",
             zmptRms_V);
  }
  mostrarLinea(3, linea);
}

// ============================================================
// MONITOR SERIE
// ============================================================

void mostrarSerie() {
  Serial.println(F("----------------------------------------"));

  Serial.print(F("Modo corriente ACS: "));
  Serial.println(modo == 'D' ? F("DC") : F("AC"));

  Serial.print(F("ACS media: "));
  Serial.print(acsMedia_V, 5);
  Serial.println(F(" V"));

  Serial.print(F("ACS RMS AC: "));
  Serial.print(acsRmsAC_V, 5);
  Serial.println(F(" V"));

  Serial.print(F("ACS corriente DC: "));
  Serial.print(corrienteDC_A, 3);
  Serial.println(F(" A"));

  Serial.print(F("ACS corriente AC: "));
  Serial.print(corrienteAC_A, 3);
  Serial.println(F(" A"));

  Serial.print(F("ZMPT media: "));
  Serial.print(zmptMedia_V, 5);
  Serial.println(F(" V"));

  Serial.print(F("ZMPT RMS ADC: "));
  Serial.print(zmptRms_V, 5);
  Serial.println(F(" V"));

  Serial.print(F("ZMPT factor aplicado: "));
  Serial.println(zmptFactor, 2);

  Serial.print(F("ZMPT tension AC corregida: "));
  Serial.print(zmptVoltajeAC_V, 3);
  Serial.println(F(" V"));

  Serial.print(F("ZMPT dentro del rango experimental: "));
  Serial.println(zmptEnRango ? F("SI") : F("NO"));

  if (inaOK) {
    Serial.print(F("INA219 tension DC: "));
    Serial.print(inaVoltajeDC_V, 3);
    Serial.println(F(" V"));
  }

  Serial.println(F("----------------------------------------"));
}

// ============================================================
// COMANDOS SERIE
// D = corriente DC
// A = corriente AC
// Z = recalibrar cero ACS sin corriente
// H = ayuda
// ============================================================

void procesarComandos() {
  if (!Serial.available()) return;

  char comando = Serial.read();

  if (comando == 'D' || comando == 'd') {
    modo = 'D';
    Serial.println(F("Modo corriente DC seleccionado."));
  } else if (comando == 'A' || comando == 'a') {
    modo = 'A';
    Serial.println(F("Modo corriente AC seleccionado."));
  } else if (comando == 'Z' || comando == 'z') {
    calibrarCeroACS();
  } else if (comando == 'H' || comando == 'h') {
    Serial.println();
    Serial.println(F("COMANDOS:"));
    Serial.println(F("D = Corriente ACS en DC"));
    Serial.println(F("A = Corriente ACS en AC"));
    Serial.println(F("Z = Calibrar cero ACS sin corriente"));
    Serial.println(F("H = Ayuda"));
  }
}

// ============================================================
// SETUP
// ============================================================

void setup() {
  Serial.begin(115200);
  delay(500);

  Wire.begin(PIN_SDA, PIN_SCL);

  lcd.init();
  lcd.backlight();

  mostrarLinea(0, "PROBADOR AC/DC");
  mostrarLinea(1, "ACS + ZMPT + INA219");
  mostrarLinea(2, "INICIANDO MODULOS");
  mostrarLinea(3, "ESP32 DEVKIT V1");

  adsOK = ads.begin(ADS_ADDR);

  if (adsOK) {
    ads.setGain(GAIN_ONE);
    ads.setDataRate(RATE_ADS1115_860SPS);
    Serial.println(F("ADS1115 detectado."));
  } else {
    Serial.println(F("ERROR: ADS1115 no detectado."));
  }

  inaOK = ina219.begin();

  if (inaOK) {
    ina219.setCalibration_32V_2A();
    Serial.println(F("INA219 detectado. Lectura usada: tension DC."));
  } else {
    Serial.println(F("INA219 no detectado."));
  }

  if (!adsOK) {
    mostrarLinea(0, "ERROR ADS1115");
    mostrarLinea(1, "REVISAR CONEXIONES");
    while (true) delay(1000);
  }

  mostrarLinea(0, "CALIBRANDO ACS712");
  mostrarLinea(1, "SIN CORRIENTE");
  mostrarLinea(2, "MUESTREANDO...");
  mostrarLinea(3, "ESPERE");

  // IMPORTANTE: sin corriente en ACS712 durante este paso.
  calibrarCeroACS();

  mostrarLinea(0, "SISTEMA LISTO");
  mostrarLinea(1, "A=ACS AC / D=ACS DC");
  mostrarLinea(2, "ZMPT BAJO EN A1");
  mostrarLinea(3, "SERIE: H PARA AYUDA");

  Serial.println();
  Serial.println(F("SISTEMA LISTO."));
  Serial.println(F("ACS712 en A0; ZMPT bajo en A1."));
  Serial.println(F("INA219 mide tension DC solamente."));
  Serial.println(F("A=AC, D=DC, Z=cero ACS, H=ayuda."));
  Serial.println(F("ATENCION: verificar limites electricos ADC antes de conectar."));
  delay(1500);
}

// ============================================================
// LOOP
// ============================================================

void loop() {
  procesarComandos();

  if (!adsOK) return;

  // Adquisicion independiente de cada sensor en el ADS1115.
  adquirirMediaYRMS(ACS_CHANNEL, acsMedia_V, acsRmsAC_V);
  calcularCorrienteACS();

  calcularZMPT();
  leerINA219();

  actualizarLCD();
  mostrarSerie();

  delay(INTERVALO_LCD);
}
