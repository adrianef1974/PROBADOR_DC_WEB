#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_ADS1X15.h>
#include <Adafruit_INA219.h>
#include <math.h>

// ==================================================
// PROBADOR ACS712 + ADS1115 + INA219 + LCD 20x4
// ESP32 DEVKIT V1
// ==================================================

// LCD
#define LCD_ADDR 0x27
#define LCD_COLS 20
#define LCD_ROWS 4

// I2C
#define PIN_SDA 21
#define PIN_SCL 22

// Direcciones
#define ADS_ADDR 0x48

// Entrada del ADS1115
#define ACS_CHANNEL 0

// Sensibilidades experimentales
// DC: prueba realizada con el ACS712
const float SENS_DC = 0.068;

// AC: valor provisional obtenido de la prueba experimental.
// Se ajustara despues de comparar las mediciones del ADS1115.
const float SENS_AC = 0.064;

// Cantidad de muestras por medicion
#define NUM_MUESTRAS 256

// Intervalo de actualizacion
#define INTERVALO_LCD 500

LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS);

Adafruit_ADS1115 ads;
Adafruit_INA219 ina219;

// Estados
bool adsOK = false;
bool inaOK = false;

char modo = 'D';

// Calibracion ACS712
float ceroACS = 0.0;
float ruidoAC = 0.0;

// Resultados
float voltajeMedio = 0.0;
float voltajeACRMS = 0.0;

float corrienteDC = 0.0;
float corrienteAC = 0.0;

// INA219
float inaVoltaje = 0.0;
float inaCorriente = 0.0;

// ==================================================
// MOSTRAR LINEA LCD
// ==================================================

void mostrarLinea(byte fila, String texto) {

  while (texto.length() < LCD_COLS) {
    texto += " ";
  }

  if (texto.length() > LCD_COLS) {
    texto = texto.substring(0, LCD_COLS);
  }

  lcd.setCursor(0, fila);
  lcd.print(texto);
}

// ==================================================
// LECTURA ADS1115
// ==================================================

void leerACS() {

  float suma = 0.0;
  float sumaCuadrados = 0.0;

  for (int i = 0; i < NUM_MUESTRAS; i++) {

    // Aproximadamente 860 muestras por segundo
    delayMicroseconds(1200);

    int16_t lectura = ads.getLastConversionResults();

    // Conversion a voltios con ganancia GAIN_ONE
    float voltios = lectura * 4.096 / 32768.0;

    suma += voltios;
    sumaCuadrados += voltios * voltios;
  }

  // Valor medio
  voltajeMedio = suma / NUM_MUESTRAS;

  // Valor RMS de la componente alterna,
  // eliminando el nivel medio de la señal.
  float mediaCuadratica = sumaCuadrados / NUM_MUESTRAS;

  float varianza = mediaCuadratica -
                   (voltajeMedio * voltajeMedio);

  if (varianza < 0) varianza = 0;

  voltajeACRMS = sqrtf(varianza);
}

// ==================================================
// CALIBRAR CERO ACS712
// IMPORTANTE: SIN CORRIENTE
// ==================================================

void calibrarCero() {

  Serial.println();
  Serial.println("CALIBRANDO CERO ACS712");
  Serial.println("Verificar que no circule corriente.");

  leerACS();

  ceroACS = voltajeMedio;
  ruidoAC = voltajeACRMS;

  Serial.print("Cero ACS712: ");
  Serial.print(ceroACS, 4);
  Serial.println(" V");

  Serial.print("Ruido AC inicial: ");
  Serial.print(ruidoAC, 5);
  Serial.println(" V");

  Serial.println("Calibracion terminada.");
}

// ==================================================
// CALCULAR CORRIENTES
// ==================================================

void calcularCorrientes() {

  // DC: en el sentido de corriente probado,
  // la salida OUT disminuye.
  float diferenciaDC = ceroACS - voltajeMedio;

  if (diferenciaDC < 0) {
    diferenciaDC = 0;
  }

  corrienteDC = diferenciaDC / SENS_DC;

  // AC: se descuenta el ruido medido sin corriente.
  float acCorregida2 =
      voltajeACRMS * voltajeACRMS -
      ruidoAC * ruidoAC;

  if (acCorregida2 < 0) {
    acCorregida2 = 0;
  }

  float acCorregida = sqrtf(acCorregida2);

  corrienteAC = acCorregida / SENS_AC;
}

// ==================================================
// LEER INA219
// ==================================================

void leerINA219() {

  if (!inaOK) return;

  inaVoltaje = ina219.getBusVoltage_V();

  inaCorriente = ina219.getCurrent_mA() / 1000.0;
}

// ==================================================
// ACTUALIZAR LCD
// ==================================================

void actualizarLCD() {

  char linea[32];

  snprintf(linea, sizeof(linea),
           "MODO:%c OUT:%1.3fV",
           modo, voltajeMedio);

  mostrarLinea(0, linea);

  if (modo == 'D') {

    snprintf(linea, sizeof(linea),
             "ACS DC:%1.3f A",
             corrienteDC);

  } else {

    snprintf(linea, sizeof(linea),
             "ACS AC:%1.3f A",
             corrienteAC);
  }

  mostrarLinea(1, linea);

  if (inaOK) {

    snprintf(linea, sizeof(linea),
             "INA:%1.2fV %1.3fA",
             inaVoltaje, inaCorriente);

  } else {

    snprintf(linea, sizeof(linea),
             "INA219 NO DETECTADO");
  }

  mostrarLinea(2, linea);

  snprintf(linea, sizeof(linea),
           "AC RMS:%1.4f V",
           voltajeACRMS);

  mostrarLinea(3, linea);
}

// ==================================================
// MONITOR SERIE
// ==================================================

void mostrarSerie() {

  Serial.println("--------------------------------");

  Serial.print("Modo: ");
  Serial.println(modo);

  Serial.print("OUT promedio: ");
  Serial.print(voltajeMedio, 4);
  Serial.println(" V");

  Serial.print("OUT AC RMS: ");
  Serial.print(voltajeACRMS, 5);
  Serial.println(" V");

  Serial.print("Corriente DC ACS712: ");
  Serial.print(corrienteDC, 3);
  Serial.println(" A");

  Serial.print("Corriente AC ACS712: ");
  Serial.print(corrienteAC, 3);
  Serial.println(" A");

  if (inaOK) {

    Serial.print("INA219 tension: ");
    Serial.print(inaVoltaje, 3);
    Serial.println(" V");

    Serial.print("INA219 corriente: ");
    Serial.print(inaCorriente, 3);
    Serial.println(" A");
  }

  Serial.println("--------------------------------");
}

// ==================================================
// COMANDOS
// ==================================================

void procesarComandos() {

  if (!Serial.available()) return;

  char comando = Serial.read();

  if (comando == 'D' || comando == 'd') {

    modo = 'D';
    Serial.println("MODO DC seleccionado.");
  }

  if (comando == 'A' || comando == 'a') {

    modo = 'A';
    Serial.println("MODO AC seleccionado.");
  }

  if (comando == 'Z' || comando == 'z') {

    calibrarCero();
  }

  if (comando == 'H' || comando == 'h') {

    Serial.println();
    Serial.println("COMANDOS DISPONIBLES");
    Serial.println("D = Medicion DC");
    Serial.println("A = Medicion AC");
    Serial.println("Z = Calibrar cero sin corriente");
    Serial.println("H = Ayuda");
  }
}

// ==================================================
// SETUP
// ==================================================

void setup() {

  Serial.begin(115200);

  delay(500);

  Wire.begin(PIN_SDA, PIN_SCL);

  // LCD
  lcd.init();
  lcd.backlight();

  mostrarLinea(0, "PROBADOR ACS712");
  mostrarLinea(1, "ADS1115 + INA219");
  mostrarLinea(2, "INICIANDO...");
  mostrarLinea(3, "ESP32 DEVKIT V1");

  // ADS1115
  adsOK = ads.begin(ADS_ADDR);

  if (adsOK) {

    ads.setGain(GAIN_ONE);
    ads.setDataRate(RATE_ADS1115_860SPS);

    // Conversion continua en A0
    ads.startADCReading(
      ADS1X15_REG_CONFIG_MUX_SINGLE_0,
      true
    );

    Serial.println("ADS1115 DETECTADO.");

  } else {

    Serial.println("ERROR: ADS1115 NO DETECTADO.");
  }

  // INA219
  inaOK = ina219.begin();

  if (inaOK) {

    ina219.setCalibration_32V_2A();

    Serial.println("INA219 DETECTADO.");

  } else {

    Serial.println("INA219 NO DETECTADO.");
  }

  if (!adsOK) {

    mostrarLinea(0, "ERROR ADS1115");
    mostrarLinea(1, "REVISAR CONEXIONES");

    while (true) {
      delay(1000);
    }
  }

  delay(500);

  // El sensor debe estar alimentado y sin corriente
  // durante esta calibracion inicial.
  calibrarCero();

  mostrarLinea(0, "SISTEMA LISTO");
  mostrarLinea(1, "MODO DC INICIAL");
  mostrarLinea(2, "SERIE: A / D / Z");
  mostrarLinea(3, "CALIBRACION OK");

  Serial.println();
  Serial.println("SISTEMA LISTO.");
  Serial.println("D = DC | A = AC | Z = CERO");

  delay(1500);
}

// ==================================================
// LOOP
// ==================================================

void loop() {

  procesarComandos();

  if (!adsOK) return;

  leerACS();

  calcularCorrientes();

  leerINA219();

  actualizarLCD();

  mostrarSerie();

  delay(INTERVALO_LCD);
}
