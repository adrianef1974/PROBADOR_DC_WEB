/*
  PROBADOR AC/DC V4.0.2
  ESP32 DevKit V1 / LCD 20x4 I2C / joystick
  Firmware integrado. R1/R2 se controlan desde los modos de ensayo y menu GPIO.
*/
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_INA219.h>
#include "00_CONFIG_MODO_ENSAYO.h"

const int PIN_SDA = 21, PIN_SCL = 22;
const int PIN_VRX = 34, PIN_VRY = 35, PIN_SW = 32;
const int PIN_PULSADOR_INICIO = 13; // Boton INICIO: NA a GND, INPUT_PULLUP, activo LOW.
const int PIN_SD_CS = 4, PIN_SD_SCK = 18, PIN_SD_MISO = 19, PIN_SD_MOSI = 23;
const int PIN_RELE_1 = 25, PIN_RELE_2 = 26, PIN_RELE_3 = 16, PIN_RELE_4 = 17;
const int RELES_OFF = HIGH; // Modulo de reles activo en LOW.

LiquidCrystal_I2C* lcd = nullptr;
Adafruit_INA219 ina219;
bool lcdOK = false, ina219OK = false, sdOK = false;
bool ads1115OK = false;
bool lm35OK = false; // Estado de lectura LM35 por ADS1115 A2.
bool ds18b20OK = false; // Estado de lectura DS18B20 por GPIO27.
bool temperaturaOK = false;
extern bool lm35Habilitado, ds18b20Habilitado;
extern float acsSensDC_VA, acsSensAC_VA, acsFactorDivisor, acsFiltroAlpha;
extern float zmptAjusteFactor, tensionDCFactor, tensionDCOffset;
extern uint16_t acsMuestras, adsSPS;
extern bool acsCeroValido, acsDivisorValidado;
void guardarConfigAnalogica();
bool calibrarCeroACS();
void aplicarVelocidadADS();
String tipoMedicion = "AC";

int menuLista(const char* titulo, const char* const opciones[], int cantidad);
void mensaje(const char* linea1, const char* linea2 = "");
void menuPrincipal();
void menuSeleccionACDC();
void menuEnsayos(byte modoInicial);
void menuWifi();
bool wifiConectarGuardadas();
static bool wifiLevantarAP();
void iniciarServidorWeb();
void inicializarCarpetasRegistrosSD();
bool inicializarMemoriaRegistrosESP32();
void sincronizarRegistrosPendientesSD();
void revisarSDySincronizarRegistros();
bool guardarRegistroDoble(const String& modo, const String& encabezado, const String& fila);
bool memoriaRegistrosDisponible();
uint32_t memoriaRegistrosTotal();
uint32_t memoriaRegistrosUsado();
void atenderServidorWeb();
void menuConfiguracion();
void menuCalibracion();
void menuGPIO();
void menuDiagnostico();
void menuConfigTecnica();
void menuMemoria();
void menuRestaurar();
void menuInfo();
void inicializarModuloZMPT();
void inicializarSensorTemperatura();
float leerTemperaturaLM35C();
float leerTemperaturaDS18B20C();
float leerTemperaturaC();
static float leerTensionAC();
float leerCorrienteACS_A();
static float leerTensionDC();
static bool seleccionarRangoAC(float esperadoMin, float esperadoMax);
static float editarDecimal(const char* titulo, float actual, float paso, float maximo, const char* unidad);

// Se habilita primero el pull-up y despues la salida en nivel inactivo.
// Esto reduce la posibilidad de que una entrada activa LOW quede flotando
// durante la inicializacion del firmware.
static void inicializarRelesApagados() {
  const int pines[] = {PIN_RELE_1, PIN_RELE_2, PIN_RELE_3, PIN_RELE_4};

  // Primero colocar pull-up en TODAS las entradas, antes de habilitar salidas.
  for (byte i = 0; i < 4; i++) {
    pinMode(pines[i], INPUT_PULLUP);
  }
  // Preparar el nivel inactivo en los cuatro latches de salida.
  for (byte i = 0; i < 4; i++) {
    digitalWrite(pines[i], RELES_OFF);
  }
  // Habilitar las cuatro salidas ya preparadas en HIGH (rele apagado).
  for (byte i = 0; i < 4; i++) {
    pinMode(pines[i], OUTPUT);
    digitalWrite(pines[i], RELES_OFF);
  }
}

// MAPA DEFINITIVO PARA PCB: R1=25, R2=26, R3=16, R4=17.
// R1 puente de lampara; R2 conexion de carga; R3 selector AC/DC.
// R4 reservado (ya no hay segundo ZMPT). Todos activos en LOW.
// R3 en reposo HIGH/NC selecciona AC; activado LOW/NO selecciona DC.
static void aplicarSeleccionMedicion() {
  digitalWrite(PIN_RELE_1, RELES_OFF); // Estado inicial: lampara insertada.
  digitalWrite(PIN_RELE_2, RELES_OFF); // Estado inicial: carga desconectada.
  digitalWrite(PIN_RELE_3, (tipoMedicion == "DC") ? LOW : HIGH);
  digitalWrite(PIN_RELE_4, RELES_OFF); // Reservado; siempre apagado.
}

// Prepara solo la seleccion de medicion. Las etapas de potencia quedan aisladas.
static void prepararRelesModo() {
  digitalWrite(PIN_RELE_1, RELES_OFF);
  digitalWrite(PIN_RELE_2, RELES_OFF);
  aplicarSeleccionMedicion();
}

// Parada segura: carga desconectada, lampara serie insertada,
// se conserva AC/DC elegido y R4 queda apagado/reservado.
static void detenerRelesSeguro() {
  digitalWrite(PIN_RELE_2, RELES_OFF);
  digitalWrite(PIN_RELE_1, RELES_OFF);
  // Conserva el tipo elegido; solo devuelve la etapa de carga a estado seguro.
  digitalWrite(PIN_RELE_3, (tipoMedicion == "DC") ? LOW : HIGH);
  digitalWrite(PIN_RELE_4, RELES_OFF); // R4 reservado, sin segundo ZMPT.
}

void setup() {
  // Esta es la primera operacion del firmware: no ejecutar pruebas de reles
  // ni activar salidas automaticamente durante el arranque.
  inicializarRelesApagados();

  Serial.begin(115200);
  pinMode(PIN_SW, INPUT_PULLUP);
  pinMode(PIN_PULSADOR_INICIO, INPUT_PULLUP);
  Wire.begin(PIN_SDA, PIN_SCL);

  byte direccionLCD = 0;
  const byte direccionesLCD[] = {0x27, 0x3F};
  for (byte i = 0; i < 2; i++) {
    Wire.beginTransmission(direccionesLCD[i]);
    if (Wire.endTransmission() == 0) {
      direccionLCD = direccionesLCD[i];
      break;
    }
  }
  if (direccionLCD) {
    lcd = new LiquidCrystal_I2C(direccionLCD, 20, 4);
    lcd->init(); lcd->backlight(); lcdOK = true;
  }
  ina219OK = ina219.begin();
  if (ina219OK) {
    // Misma calibracion de referencia usada en el ensayo INA219 de 5,5 V.
    ina219.setCalibration_32V_2A();
  }
  inicializarModuloZMPT();
  inicializarSensorTemperatura(); // Inicializa DS18B20 en GPIO27; LM35 permanece en ADS A2.

  inicializarMemoriaRegistrosESP32(); // Memoria interna persistente: no depende de la microSD.

  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOK = SD.begin(PIN_SD_CS, SPI, 4000000);
  inicializarCarpetasRegistrosSD();
  if (sdOK) sincronizarRegistrosPendientesSD(); // Recupera copias locales pendientes.

  mensaje("PROBADOR AC/DC", "VERSION 4.0.2");
  bool wifiConectado = wifiConectarGuardadas();
  if (!wifiConectado) wifiLevantarAP(); // AP local de respaldo si no conecta a una red guardada.
  iniciarServidorWeb();

  // Seleccion obligatoria AC/DC al terminar la secuencia Wi-Fi.
  // La seleccion tambien queda disponible desde el menu principal.
  menuSeleccionACDC();

  // R1/R2 apagados; R3 conserva AC/DC elegido y R4 vuelve a rango alto.
  detenerRelesSeguro();
  Serial.println(String("GPIO RELÉS: R1=25 R2=26 R3=16 R4=17; R1/R2 OFF; R3=") + tipoMedicion + "; R4 RESERVADO");

  delay(900);
}

void loop() {
  // El control de R1/R2 se realiza dentro de cada ensayo y en CONFIG. GPIO.
  // Fuera de un ensayo, las salidas permanecen en estado de reposo.
  atenderServidorWeb();
  menuPrincipal();
}

void escribirLinea(byte fila, const String& texto) {
  if (!lcdOK) { Serial.println(texto); return; }
  lcd->setCursor(0, fila);
  String salida = texto;
  while (salida.length() < 20) salida += ' ';
  lcd->print(salida.substring(0, 20));
}

void mensaje(const char* linea1, const char* linea2) {
  if (lcdOK) {
    lcd->clear(); escribirLinea(0, linea1); escribirLinea(1, linea2);
    escribirLinea(3, "SW: VOLVER");
  } else {
    Serial.println(linea1); Serial.println(linea2);
  }
  while (digitalRead(PIN_SW) == LOW) delay(10);
  while (digitalRead(PIN_SW) == HIGH) delay(10);
  delay(180);
}

int menuLista(const char* titulo, const char* const opciones[], int cantidad) {
  int elegido = 0;
  bool redibujar = true;

  if (lcdOK) lcd->clear();

  while (true) {
    atenderServidorWeb();

    if (redibujar) {
      if (lcdOK) {
        escribirLinea(0, titulo);
        int inicio = (elegido / 3) * 3;
        for (int fila = 0; fila < 3; fila++) {
          int indice = inicio + fila;
          if (indice < cantidad) {
            String s = (indice == elegido) ? ">" : " ";
            s += opciones[indice];
            escribirLinea(fila + 1, s);
          } else {
            escribirLinea(fila + 1, "");
          }
        }
      } else {
        Serial.println(titulo);
        for (int i = 0; i < cantidad; i++) {
          String s = (i == elegido) ? "> " : "  ";
          s += opciones[i];
          Serial.println(s);
        }
      }
      redibujar = false;
    }

    int y = analogRead(PIN_VRY);
    if (y < 1100) {
      elegido = (elegido + cantidad - 1) % cantidad;
      redibujar = true;
      delay(190);
    } else if (y > 3000) {
      elegido = (elegido + 1) % cantidad;
      redibujar = true;
      delay(190);
    }

    if (digitalRead(PIN_SW) == LOW) {
      delay(180);
      while (digitalRead(PIN_SW) == LOW) delay(10);
      return elegido;
    }
  }
}
