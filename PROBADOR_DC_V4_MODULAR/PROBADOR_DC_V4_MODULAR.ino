/*
  PROBADOR DC V4 - BASE MODULAR
  ESP32 DevKit V1 / LCD 20x4 I2C / joystick
  Base de interfaz. Las etapas de potencia permanecen deshabilitadas.
*/
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_INA219.h>

const int PIN_SDA = 21, PIN_SCL = 22;
const int PIN_VRX = 34, PIN_VRY = 35, PIN_SW = 32;
const int PIN_PULSADOR_HOMBRE_MUERTO = 13; // NA a GND, INPUT_PULLUP, activo LOW.
const int PIN_SD_CS = 4, PIN_SD_SCK = 18, PIN_SD_MISO = 19, PIN_SD_MOSI = 23;
const int PIN_RELE_1 = 16, PIN_RELE_2 = 17, PIN_RELE_3 = 26, PIN_RELE_4 = 27;
const int RELES_OFF = HIGH; // Modulo de reles activo en LOW.

LiquidCrystal_I2C* lcd = nullptr;
Adafruit_INA219 ina219;
bool lcdOK = false, ina219OK = false, sdOK = false;
String tipoMedicion = "AC";

int menuLista(const char* titulo, const char* const opciones[], int cantidad);
void mensaje(const char* linea1, const char* linea2 = "");
void menuPrincipal();
void menuSeleccionACDC();
void menuEnsayos(byte modoInicial);
void menuWifi();
bool wifiConectarGuardadas();

// ================= REGISTRO AUTOMATICO EN MICROSD =================
// Archivo CSV unico: /REGISTROS.CSV
// El tiempo se registra desde el arranque (no hay RTC/fecha calendario).
// Sensores no validados se guardan como NO DISPONIBLE; nunca se simulan.
static const char* ARCHIVO_REGISTROS_SD = "/REGISTROS.CSV";

static void inicializarRegistroSD() {
  if (!sdOK) {
    Serial.println("MICROSD: NO DISPONIBLE");
    return;
  }

  bool crearCabecera = !SD.exists(ARCHIVO_REGISTROS_SD);
  File archivo = SD.open(ARCHIVO_REGISTROS_SD, FILE_APPEND);
  if (!archivo) {
    sdOK = false;
    Serial.println("MICROSD: ERROR ABRIENDO REGISTROS.CSV");
    return;
  }

  if (crearCabecera || archivo.size() == 0) {
    archivo.println("tiempo_arranque_ms,modo,evento,tipo_medicion,tension_V,corriente_A,temperatura_C,estado_carga,tiempo_modo_s,detalle");
  }
  archivo.close();
  Serial.println("MICROSD: REGISTRO LISTO");
}

static void registrarSD(const String& modo, const String& evento,
                        const String& estadoCarga, uint32_t tiempoModoSeg,
                        const String& detalle = "") {
  if (!sdOK) return;

  String tension = "NO DISPONIBLE";
  if (tipoMedicion == "DC" && ina219OK) {
    float v = ina219.getBusVoltage_V();
    if (!isnan(v) && !isinf(v)) tension = String(v, 3);
    else tension = "LECTURA_INVALIDA";
  } else if (tipoMedicion == "AC") {
    tension = "NO DISPONIBLE";
  }

  File archivo = SD.open(ARCHIVO_REGISTROS_SD, FILE_APPEND);
  if (!archivo) {
    Serial.println("MICROSD: ERROR DE ESCRITURA");
    return;
  }

  archivo.print(millis()); archivo.print(',');
  archivo.print(modo); archivo.print(',');
  archivo.print(evento); archivo.print(',');
  archivo.print(tipoMedicion); archivo.print(',');
  archivo.print(tension); archivo.print(',');
  archivo.print("NO DISPONIBLE"); archivo.print(',');
  archivo.print("NO DISPONIBLE"); archivo.print(',');
  archivo.print(estadoCarga); archivo.print(',');
  archivo.print(tiempoModoSeg); archivo.print(',');
  archivo.println(detalle);
  archivo.close();
}
// ==================================================================

void iniciarServidorWeb();
void atenderServidorWeb();
void menuConfiguracion();
void menuCalibracion();
void menuGPIO();
void menuDiagnostico();
void menuConfigTecnica();
void menuMemoria();
void menuRestaurar();
void menuInfo();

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

// Mapa funcional confirmado:
// R1 = puente de lampara serie; R2 = conexion de carga;
// R3 = seleccion AC/DC; R4 = rango AC.
// Todos los reles son activos en LOW.
// R3 en reposo (HIGH/NC) selecciona AC; activado (LOW/NO), DC.
// R4 en reposo (HIGH/NC) selecciona rango AC alto.
static void aplicarSeleccionMedicion() {
  digitalWrite(PIN_RELE_1, RELES_OFF); // Nunca puentear la lampara en esta etapa.
  digitalWrite(PIN_RELE_2, RELES_OFF); // Nunca conectar la carga en esta etapa.
  digitalWrite(PIN_RELE_3, (tipoMedicion == "DC") ? LOW : HIGH);
  digitalWrite(PIN_RELE_4, HIGH);     // Rango AC alto por defecto.
}

// Prepara solo la seleccion de medicion. Las etapas de potencia quedan aisladas.
static void prepararRelesModo() {
  digitalWrite(PIN_RELE_1, RELES_OFF);
  digitalWrite(PIN_RELE_2, RELES_OFF);
  aplicarSeleccionMedicion();
}

// Parada segura acordada: carga desconectada, lampara serie insertada,
// AC seleccionado y rango AC alto. No se activa ninguna etapa de potencia.
static void detenerRelesSeguro() {
  digitalWrite(PIN_RELE_2, RELES_OFF);
  digitalWrite(PIN_RELE_1, RELES_OFF);
  digitalWrite(PIN_RELE_3, HIGH); // AC en reposo (contacto NC).
  digitalWrite(PIN_RELE_4, HIGH); // Rango AC alto (contacto NC).
  tipoMedicion = "AC";
}

void setup() {
  // Esta es la primera operacion del firmware: no ejecutar pruebas de reles
  // ni activar salidas automaticamente durante el arranque.
  inicializarRelesApagados();

  Serial.begin(115200);
  pinMode(PIN_SW, INPUT_PULLUP);
  pinMode(PIN_PULSADOR_HOMBRE_MUERTO, INPUT_PULLUP);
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

  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOK = SD.begin(PIN_SD_CS, SPI, 4000000);
  inicializarRegistroSD();

  mensaje("PROBADOR DC V4", "BASE MODULAR");
  wifiConectarGuardadas();
  iniciarServidorWeb();

  // Reafirmar el estado seguro DESPUES de inicializar LCD, SD y Wi-Fi.
  // R1 y R2 siempre quedan apagados; R3=AC y R4=rango alto.
  detenerRelesSeguro();
  Serial.println("SEGURIDAD: R1=OFF R2=OFF R3=AC R4=RANGO ALTO");

  delay(900);
}

void loop() {
  // R1 y R2 se mantienen apagados en los menus.
  // Solo los modos MANUAL, CICLICO y DIRECTO pueden activarlos
  // durante la prueba LOGICA, sin potencia ni carga conectadas.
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
