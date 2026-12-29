/*
  PROBADOR AC/DC V5 UNIFICADO
  ESP32 DevKit V1 / LCD 20x4 I2C / joystick
  Firmware integrado. R1/R2 se controlan desde los modos de ensayo y menu GPIO.
*/
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <Update.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_INA219.h>



/* Tipo compartido integrado desde 00_CONFIG_MODO_ENSAYO.h */
struct ConfigModoEnsayo {
  float tensionNominal;
  float toleranciaPct;
  float tensionMin;
  float tensionMax;
  float corrienteMin;
  float corrienteMax;
  uint32_t tiempoTotal;
  uint32_t tiempoOn;
  uint32_t tiempoOff;
  float temperaturaMax;
  uint32_t intervaloRegistro;
};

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
extern uint16_t acsMuestras, zmptMuestras, adsSPS;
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
static bool calibrarCorrienteReferencia(bool esAC);
static void reiniciarFiltrosACS();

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

  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOK = SD.begin(PIN_SD_CS, SPI, 4000000);
  inicializarCarpetasRegistrosSD();

  mensaje("PROBADOR AC/DC", "VERSION 5 OTA WIFI");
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


/* ================= 01_MENU_PRINCIPAL.ino ================= */

static void menuModo() {
  const char* const op[] = {"AUTOMATICO","MANUAL","CICLICO","DIRECTO","VOLVER"};
  int n = menuLista("MODO",op,5);
  if(n>=0 && n<=3) menuEnsayos((byte)n);
}

void menuPrincipal() {
  const char* const op[] = {"TIPO DE ENSAYO","MODO","WIFI","CONFIGURACION","INFO"};
  int n = menuLista("MENU PRINCIPAL",op,5);
  switch(n) {
    case 0: menuSeleccionACDC(); break;
    case 1: menuModo(); break;
    case 2: menuWifi(); break;
    case 3: menuConfiguracion(); break;
    case 4: menuInfo(); break;
  }
}


/* ================= 02_MENU_SELECCION_ACDC.ino ================= */

#include <math.h>

static void mostrarConfirmacionACDC(const char* tipo) {
  if (lcdOK) {
    escribirLinea(0, String("SELECCION: ") + tipo);
    if (tipoMedicion == "DC") {
      String v = ina219OK
        ? String(leerTensionDC(), 2) + " V"
        : String("NO DISPONIBLE");
      escribirLinea(1, String("TENSION: ") + v);
      float corriente = leerCorrienteACS_A();
      escribirLinea(2, isfinite(corriente)
        ? String("CORRIENTE: ") + String(corriente, 3) + " A"
        : "CORRIENTE: NO DISP.");
      escribirLinea(3, "R3: DC  SW: CONT");
    } else {
      float vac=leerTensionAC();
      escribirLinea(1, isfinite(vac) ? String("TENSION AC: ")+String(vac,2)+" V" : "ZMPT: NO DISP./RANGO");
      float corriente=leerCorrienteACS_A();
      escribirLinea(2, isfinite(corriente) ? String("CORRIENTE: ")+String(corriente,3)+" A" : "ACS: CALIBRAR");
      escribirLinea(3, "R3: AC  SW: CONT");
    }
  } else {
    Serial.println(String("SELECCION: ") + tipo);
    if (tipoMedicion == "DC") {
      Serial.println(ina219OK
        ? String("TENSION: ") + String(leerTensionDC(), 2) + " V"
        : String("TENSION: NO DISPONIBLE"));
      float corriente = leerCorrienteACS_A();
      Serial.println(isfinite(corriente)
        ? String("CORRIENTE: ") + String(corriente, 3) + " A"
        : String("CORRIENTE: NO DISP."));
      Serial.println("R3: DC");
    } else {
      float vac=leerTensionAC();
      Serial.println(isfinite(vac) ? String("TENSION AC: ")+String(vac,2)+" V" : String("ZMPT: NO DISP./RANGO"));
      float corriente=leerCorrienteACS_A();
      Serial.println(isfinite(corriente) ? String("CORRIENTE: ")+String(corriente,3)+" A" : String("ACS: CALIBRAR"));
      Serial.println("R3: AC");
    }
  }

  while (digitalRead(PIN_SW) == LOW) delay(10);
  while (digitalRead(PIN_SW) == HIGH) {
    atenderServidorWeb();
    delay(10);
  }
  while (digitalRead(PIN_SW) == LOW) delay(10);
  delay(150);
}

void menuSeleccionACDC() {
  const char* const op[] = {"AC", "DC", "VOLVER"};
  int n = menuLista("SELECCION AC/DC", op, 3);

  if (n == 0) {
    tipoMedicion = "AC";
    reiniciarFiltrosACS();
    aplicarSeleccionMedicion(); // R3 en reposo: AC. R4 reservado.
    mostrarConfirmacionACDC("AC");
  } else if (n == 1) {
    tipoMedicion = "DC";
    reiniciarFiltrosACS();
    aplicarSeleccionMedicion(); // R3 activado: DC. R1/R2 siguen apagados.
    mostrarConfirmacionACDC("DC");
  }
}


/* ================= 03_MENU_ENSAYOS.ino ================= */

/*
  PROBADOR AC/DC V4.0.1 - MODULO 03
  Configuracion de AUTOMATICO, MANUAL, CICLICO y DIRECTO.
  Integra limites absolutos AC/DC, tolerancias, INA219 solo para tension DC, ACS712 para corriente AC/DC
  y registro CSV. R1/R2 operan mediante secuencia de relés configurada.
*/
#include <Preferences.h>
#include <math.h>

static const char* const nombresModo[] = {"AUTOMATICO","MANUAL","CICLICO","DIRECTO"};
static const float LIMITE_TENSION_AC = 60.0f; // Nuevo maximo permitido para ensayos AC (60 VCA).
static const float LIMITE_TENSION_DC = 26.0f;
static const float LIMITE_CORRIENTE_ENSAYO_A = 10.0f; // Limite absoluto de firmware configurado a 10 A.

static ConfigModoEnsayo cfgEnsayo[4];
static Preferences prefsEnsayo;
static String archivoEnsayoSD = "";
static String modoArchivoSD = "";
String modoActualWeb = "SIN ENSAYO";

static float limiteTensionActual() {
  return (tipoMedicion == "AC") ? LIMITE_TENSION_AC : LIMITE_TENSION_DC;
}

static float leerTensionActualV() {
  if (tipoMedicion == "AC") return leerTensionAC();
  return leerTensionDC();
}

static String carpetaModoSD(const String& modo) {
  if (modo == "AUTOMATICO") return "/REGISTROS/AUTOMATICO";
  if (modo == "MANUAL") return "/REGISTROS/MANUAL";
  if (modo == "CICLICO") return "/REGISTROS/CICLICO";
  if (modo == "DIRECTO") return "/REGISTROS/DIRECTO";
  return "";
}

// Registro CSV horizontal: una fila completa por ensayo finalizado.
struct RegistroFilaSD {
  uint32_t numero;
  float tension;
  float corriente;
  float temperatura;
  uint32_t tiempoPrueba;
  String mediciones[3];
  String resultado;
  bool activo;
};
static RegistroFilaSD filaSD = {};

static String limpiarCampoCSV(String s) {
  s.replace(',', ';'); s.replace('\\n', ' '); s.replace('\\r', ' ');
  return s;
}

static uint32_t numeroDesdeDetalle(const String& detalle) {
  int p = detalle.indexOf("PRUEBA ");
  if (p < 0) return 0;
  p += 7;
  uint32_t n = 0;
  while (p < (int)detalle.length() && isDigit(detalle[p])) {
    n = n * 10 + (detalle[p] - '0');
    p++;
  }
  return n;
}

static void registrarSD(const String& modo, const String& evento,
                        const String& estadoCarga, uint32_t tiempoModoSeg,
                        const String& detalle = "") {
  if (!sdOK) return;
  if (evento == "APERTURA_SESION" || evento == "CIERRE" ||
      evento == "BLOQUEADO" || evento == "CANCELADA") return;

  String carpeta = carpetaModoSD(modo);
  if (!carpeta.length()) return;
  if (!SD.exists("/REGISTROS")) SD.mkdir("/REGISTROS");
  if (!SD.exists(carpeta.c_str())) SD.mkdir(carpeta.c_str());

  if (archivoEnsayoSD.length() == 0 || modoArchivoSD != modo) {
    archivoEnsayoSD = carpeta + "/ENSAYO_" + String(millis()) + ".csv";
    modoArchivoSD = modo;
  }

  if (evento == "INICIO_PRUEBA") {
    filaSD = {};
    filaSD.activo = true;
    filaSD.numero = numeroDesdeDetalle(detalle);
    filaSD.tension = NAN;
    filaSD.corriente = NAN;
    filaSD.temperatura = NAN;
    filaSD.tiempoPrueba = 0;
    filaSD.mediciones[0] = "";
    filaSD.mediciones[1] = "";
    filaSD.mediciones[2] = "";
    filaSD.resultado = "";
    return;
  }
  if (!filaSD.activo) return;

  float v = leerTensionActualV();
  float a = leerCorrienteACS_A();
  float t = leerTemperaturaC();
  if (isfinite(v)) filaSD.tension = v;
  if (isfinite(a)) filaSD.corriente = a;
  if (isfinite(t)) filaSD.temperatura = t;
  filaSD.tiempoPrueba = tiempoModoSeg;

  if (modo == "AUTOMATICO" && evento == "MEDICION") {
    byte n = 0;
    if (detalle.indexOf("MEDICION 1") >= 0) n = 1;
    else if (detalle.indexOf("MEDICION 2") >= 0) n = 2;
    else if (detalle.indexOf("MEDICION 3") >= 0) n = 3;
    if (n >= 1 && n <= 3) {
      filaSD.mediciones[n-1] = (detalle.indexOf(";OK") >= 0) ? "OK" : "RECHAZADO";
    }
  }
  if (evento == "RESULTADO" || evento == "FIN_PRUEBA") {
    if (modo == "AUTOMATICO") {
      int p = detalle.indexOf("MAYORIA:");
      if (p >= 0) filaSD.resultado = limpiarCampoCSV(detalle.substring(p + 8));
      if (!filaSD.resultado.length()) filaSD.resultado = limpiarCampoCSV(detalle);
    } else {
      filaSD.resultado = limpiarCampoCSV(detalle);
    }
  }

  if (evento != "FIN_PRUEBA") return;

  File archivo = SD.open(archivoEnsayoSD.c_str(), FILE_APPEND);
  if (!archivo) {
    Serial.println("MICROSD: ERROR ABRIENDO ARCHIVO");
    sdOK = false;
    archivoEnsayoSD = "";
    modoArchivoSD = "";
    filaSD.activo = false;
    return;
  }

  if (archivo.size() == 0) {
    if (modo == "AUTOMATICO")
      archivo.println("numero,modo,tipo,tension,corriente,medicion1,medicion2,medicion3,resultado");
    else if (modo == "MANUAL")
      archivo.println("numero,modo,tipo,tension,corriente,resultado");
    else
      archivo.println("numero,modo,tipo,tension,corriente,temperatura,tiempo_prueba");
  }

  archivo.print(filaSD.numero); archivo.print(',');
  archivo.print(modo); archivo.print(',');
  archivo.print(tipoMedicion); archivo.print(',');
  if (isfinite(filaSD.tension)) archivo.print(filaSD.tension, 3);
  archivo.print(',');
  if (isfinite(filaSD.corriente)) archivo.print(filaSD.corriente, 4);

  if (modo == "AUTOMATICO") {
    for (byte i=0; i<3; i++) {
      archivo.print(',');
      archivo.print(filaSD.mediciones[i]);
    }
    archivo.print(',');
    archivo.println(limpiarCampoCSV(filaSD.resultado));
  } else if (modo == "MANUAL") {
    archivo.print(',');
    archivo.println(limpiarCampoCSV(filaSD.resultado));
  } else {
    archivo.print(',');
    if (isfinite(filaSD.temperatura)) archivo.print(filaSD.temperatura, 2);
    archivo.print(',');
    archivo.println(filaSD.tiempoPrueba);
  }
  archivo.close();
  filaSD.activo = false;
}

void inicializarCarpetasRegistrosSD() {
  if (!sdOK) {
    Serial.println("MICROSD: NO DISPONIBLE");
    return;
  }
  if (!SD.exists("/REGISTROS") && !SD.mkdir("/REGISTROS")) {
    sdOK = false;
    Serial.println("MICROSD: ERROR CREANDO /REGISTROS");
    return;
  }
  const char* carpetas[] = {
    "/REGISTROS/AUTOMATICO","/REGISTROS/MANUAL",
    "/REGISTROS/CICLICO","/REGISTROS/DIRECTO"
  };
  for (byte i=0; i<4; i++) {
    if (!SD.exists(carpetas[i]) && !SD.mkdir(carpetas[i])) {
      sdOK = false;
      Serial.println("MICROSD: ERROR CREANDO CARPETAS");
      return;
    }
  }
}

static void valoresIniciales(byte modo) {
  ConfigModoEnsayo c = {};
  c.tensionNominal = 12.0f;
  c.toleranciaPct = (tipoMedicion == "AC") ? 3.0f : 5.0f;
  c.tensionMin = 10.0f;
  c.tensionMax = (tipoMedicion == "AC") ? LIMITE_TENSION_AC : LIMITE_TENSION_DC;
  c.corrienteMin = 0.0f;
  c.corrienteMax = LIMITE_CORRIENTE_ENSAYO_A;
  c.tiempoTotal = 8UL * 3600UL;
  c.tiempoOn = 300;
  c.tiempoOff = 120;
  c.temperaturaMax = 80.0f;
  c.intervaloRegistro = 60;
  if (modo == 0) {
    c.tensionNominal = 12.0f;
  } else if (modo == 1) {
    // El margen de tolerancia debe caber dentro del limite absoluto.
    c.tensionMax = limiteTensionActual() / (1.0f + c.toleranciaPct / 100.0f);
  }
  cfgEnsayo[modo] = c;
}

static void cargarConfigModo(byte modo) {
  valoresIniciales(modo);
  String p = "m" + String(modo) + ((tipoMedicion == "AC") ? "a" : "d");
  prefsEnsayo.begin("probador", true);
  cfgEnsayo[modo].tensionNominal = prefsEnsayo.getFloat((p+"nom").c_str(), cfgEnsayo[modo].tensionNominal);
  cfgEnsayo[modo].toleranciaPct = prefsEnsayo.getFloat((p+"tol").c_str(), cfgEnsayo[modo].toleranciaPct);
  cfgEnsayo[modo].tensionMin = prefsEnsayo.getFloat((p+"vmin").c_str(), cfgEnsayo[modo].tensionMin);
  cfgEnsayo[modo].tensionMax = prefsEnsayo.getFloat((p+"vmax").c_str(), cfgEnsayo[modo].tensionMax);
  cfgEnsayo[modo].corrienteMin = prefsEnsayo.getFloat((p+"amin").c_str(), cfgEnsayo[modo].corrienteMin);
  cfgEnsayo[modo].corrienteMax = prefsEnsayo.getFloat((p+"amax").c_str(), cfgEnsayo[modo].corrienteMax);
  cfgEnsayo[modo].tiempoTotal = prefsEnsayo.getUInt((p+"tt").c_str(), cfgEnsayo[modo].tiempoTotal);
  cfgEnsayo[modo].tiempoOn = prefsEnsayo.getUInt((p+"on").c_str(), cfgEnsayo[modo].tiempoOn);
  cfgEnsayo[modo].tiempoOff = prefsEnsayo.getUInt((p+"off").c_str(), cfgEnsayo[modo].tiempoOff);
  cfgEnsayo[modo].temperaturaMax = prefsEnsayo.getFloat((p+"temp").c_str(), cfgEnsayo[modo].temperaturaMax);
  cfgEnsayo[modo].intervaloRegistro = prefsEnsayo.getUInt((p+"log").c_str(), cfgEnsayo[modo].intervaloRegistro);
  prefsEnsayo.end();
}

static void guardarConfigModo(byte modo) {
  String p = "m" + String(modo) + ((tipoMedicion == "AC") ? "a" : "d");
  prefsEnsayo.begin("probador", false);
  prefsEnsayo.putFloat((p+"nom").c_str(), cfgEnsayo[modo].tensionNominal);
  prefsEnsayo.putFloat((p+"tol").c_str(), cfgEnsayo[modo].toleranciaPct);
  prefsEnsayo.putFloat((p+"vmin").c_str(), cfgEnsayo[modo].tensionMin);
  prefsEnsayo.putFloat((p+"vmax").c_str(), cfgEnsayo[modo].tensionMax);
  prefsEnsayo.putFloat((p+"amin").c_str(), cfgEnsayo[modo].corrienteMin);
  prefsEnsayo.putFloat((p+"amax").c_str(), cfgEnsayo[modo].corrienteMax);
  prefsEnsayo.putUInt((p+"tt").c_str(), cfgEnsayo[modo].tiempoTotal);
  prefsEnsayo.putUInt((p+"on").c_str(), cfgEnsayo[modo].tiempoOn);
  prefsEnsayo.putUInt((p+"off").c_str(), cfgEnsayo[modo].tiempoOff);
  prefsEnsayo.putFloat((p+"temp").c_str(), cfgEnsayo[modo].temperaturaMax);
  prefsEnsayo.putUInt((p+"log").c_str(), cfgEnsayo[modo].intervaloRegistro);
  prefsEnsayo.end();
}

static String formatoTiempo(uint32_t s) {
  char b[16];
  snprintf(b, sizeof(b), "%02lu:%02lu:%02lu",
    (unsigned long)(s/3600UL),
    (unsigned long)((s%3600UL)/60UL),
    (unsigned long)(s%60UL));
  return String(b);
}

static byte decimalesDePaso(float paso) {
  byte decimales = 0;
  float escalado = paso;
  while (decimales < 4 && fabsf(escalado - roundf(escalado)) > 0.00001f) {
    escalado *= 10.0f;
    decimales++;
  }
  return decimales;
}

static float editarDecimal(const char* titulo, float actual,
                           float paso, float maximo, const char* unidad) {
  float valor = actual;
  if (!isfinite(valor) || valor < 0.0f) valor = 0.0f;
  if (!isfinite(paso) || paso <= 0.0f) paso = 0.01f;
  if (!isfinite(maximo) || maximo < 0.0f) maximo = 0.0f;
  if (valor > maximo) valor = maximo;

  const byte decimales = decimalesDePaso(paso);
  byte digitosEnteros = 1;
  float techo = maximo;
  while (techo >= 10.0f && digitosEnteros < 7) {
    techo /= 10.0f;
    digitosEnteros++;
  }
  const byte totalDigitos = digitosEnteros + decimales;
  int digitoSeleccionado = totalDigitos - 1;
  bool redibujar = true;

  while (true) {
    atenderServidorWeb();
    if (redibujar) {
      String numero = String(valor, (unsigned int)decimales);
      int punto = numero.indexOf('.');
      byte enterosActuales = (punto >= 0) ? (byte)punto : (byte)numero.length();
      while (enterosActuales < digitosEnteros) {
        numero = "0" + numero;
        enterosActuales++;
      }

      escribirLinea(0, titulo);
      escribirLinea(1, "VALOR: " + numero + " " + unidad);
      escribirLinea(2, "IZQ/DER: DIGITO");
      escribirLinea(3, "ARR/ABA: +/- SW: OK");

      if (lcdOK && lcd != nullptr) {
        int columna = 7 + digitoSeleccionado;
        if (digitoSeleccionado >= digitosEnteros) columna++;
        if (columna > 19) columna = 19;
        lcd->setCursor(columna, 1);
        lcd->blink();
      }
      redibujar = false;
    }

    int x = analogRead(PIN_VRX);
    int y = analogRead(PIN_VRY);
    if (x < 1100 && digitoSeleccionado > 0) {
      digitoSeleccionado--;
      redibujar = true;
      delay(170);
    } else if (x > 3000 && digitoSeleccionado < totalDigitos - 1) {
      digitoSeleccionado++;
      redibujar = true;
      delay(170);
    }

    if (y < 1100 || y > 3000) {
      int potencia = (int)digitosEnteros - 1 - digitoSeleccionado;
      float incremento = paso * powf(10.0f, (float)(potencia + decimales));
      if (y < 1100) valor += incremento;
      else valor -= incremento;
      if (valor > maximo) valor = maximo;
      if (valor < 0.0f) valor = 0.0f;
      float escala = powf(10.0f, decimales);
      valor = roundf(valor * escala) / escala;
      redibujar = true;
      delay(170);
    }

    if (digitalRead(PIN_SW) == LOW) {
      delay(40);
      while (digitalRead(PIN_SW) == LOW) { atenderServidorWeb(); delay(5); }
      if (lcdOK && lcd != nullptr) lcd->noBlink();
      return valor;
    }
  }
}

static uint32_t editarTiempo(const char* titulo, uint32_t actual) {
  uint32_t valor = actual > 86400UL ? 86400UL : actual;
  byte campo = 2;
  bool redibujar = true;

  while (true) {
    atenderServidorWeb();
    if (redibujar) {
      escribirLinea(0, titulo);
      escribirLinea(1, formatoTiempo(valor));
      escribirLinea(2, "IZQ/DER: HORA MIN SEG");
      escribirLinea(3, "ARR/ABA: +/- 1 CAMPO");
      if (lcdOK && lcd != nullptr) {
        const byte columnas[] = {0, 3, 6};
        lcd->setCursor(columnas[campo], 1);
        lcd->blink();
      }
      redibujar = false;
    }

    int x = analogRead(PIN_VRX);
    int y = analogRead(PIN_VRY);
    if (x < 1100 && campo > 0) {
      campo--;
      redibujar = true;
      delay(170);
    } else if (x > 3000 && campo < 2) {
      campo++;
      redibujar = true;
      delay(170);
    }

    if (y < 1100 || y > 3000) {
      uint32_t incremento = (campo == 0) ? 3600UL : ((campo == 1) ? 60UL : 1UL);
      if (y < 1100) {
        if (valor <= 86400UL - incremento) valor += incremento;
        else valor = 86400UL;
      } else {
        valor = (valor >= incremento) ? valor - incremento : 0UL;
      }
      redibujar = true;
      delay(170);
    }

    if (digitalRead(PIN_SW) == LOW) {
      delay(40);
      while (digitalRead(PIN_SW) == LOW) { atenderServidorWeb(); delay(5); }
      if (lcdOK && lcd != nullptr) lcd->noBlink();
      return valor;
    }
  }
}

static bool validarConfigModo(byte modo, String& motivo) {
  const ConfigModoEnsayo& c = cfgEnsayo[modo];
  const float lim = limiteTensionActual();
  if (modo == 0) {
    if (!isfinite(c.tensionNominal) || c.tensionNominal <= 0 ||
        !isfinite(c.toleranciaPct) || c.toleranciaPct < 0 || c.toleranciaPct > 50) {
      motivo = "NOMINAL/TOL INVALIDA"; return false;
    }
    float vmin = c.tensionNominal * (1.0f-c.toleranciaPct/100.0f);
    float vmax = c.tensionNominal * (1.0f+c.toleranciaPct/100.0f);
    if (vmin <= 0 || vmax > lim) { motivo = "TENSION MAXIMA SUPERA EL LIMITE"; return false; }
  } else {
    if (!isfinite(c.tensionMin) || !isfinite(c.tensionMax) ||
        c.tensionMin <= 0 || c.tensionMax <= c.tensionMin) {
      motivo = "RANGO DE TENSION INVALIDO"; return false;
    }
    float vmax = c.tensionMax;
    if (modo == 1) {
      if (!isfinite(c.toleranciaPct) || c.toleranciaPct < 0 || c.toleranciaPct > 50) {
        motivo = "TOLERANCIA INVALIDA"; return false;
      }
      vmax *= (1.0f+c.toleranciaPct/100.0f);
    }
    if (vmax > lim) { motivo = "TENSION MAXIMA SUPERA EL LIMITE"; return false; }
  }
  if (modo == 0) {
    if (!isfinite(c.corrienteMax) || c.corrienteMax <= 0.0f ||
        c.corrienteMax > LIMITE_CORRIENTE_ENSAYO_A) {
      motivo = "CORRIENTE MAXIMA INVALIDA"; return false;
    }
  } else {
    if (!isfinite(c.corrienteMin) || !isfinite(c.corrienteMax) ||
        c.corrienteMin < 0 || c.corrienteMax <= c.corrienteMin ||
        c.corrienteMax > LIMITE_CORRIENTE_ENSAYO_A) {
      motivo = "RANGO CORRIENTE INVALIDO"; return false;
    }
  }
  if (modo >= 2) {
    if (c.temperaturaMax != 0 && !isfinite(leerTemperaturaC())) {
      motivo = "TEMP. NO DISPONIBLE"; return false;
    }
    if (c.tiempoTotal == 0 || (modo == 2 && (c.tiempoOn == 0 || c.tiempoOn+c.tiempoOff == 0))) {
      motivo = "TIEMPOS INVALIDOS"; return false;
    }
    if (c.temperaturaMax != 0 &&
        (c.temperaturaMax < 10.0f || c.temperaturaMax > 120.0f)) {
      motivo = "TEMPERATURA INVALIDA"; return false;
    }
  }
  return true;
}

static void rangoEsperadoModo(byte modo, float& vmin, float& vmax) {
  const ConfigModoEnsayo& c=cfgEnsayo[modo];
  if (modo==0) {
    vmin=c.tensionNominal*(1.0f-c.toleranciaPct/100.0f);
    vmax=c.tensionNominal*(1.0f+c.toleranciaPct/100.0f);
  } else if (modo==1) {
    vmin=c.tensionMin*(1.0f-c.toleranciaPct/100.0f);
    vmax=c.tensionMax*(1.0f+c.toleranciaPct/100.0f);
  } else {
    vmin=c.tensionMin;
    vmax=c.tensionMax;
  }
}

static void configurarModo(byte modo) {
  cargarConfigModo(modo);
  ConfigModoEnsayo respaldo = cfgEnsayo[modo];
  while (true) {
    const char* const autoOp[]={"TENSION NOMINAL","TOLERANCIA (%)","CORRIENTE MAXIMA","AJUSTE CERO DC","AJUSTE CERO AC","GUARDAR","VOLVER"};
    const char* const manualOp[]={"TENSION MINIMA","TENSION MAXIMA","TOLERANCIA (%)","CORRIENTE MINIMA","CORRIENTE MAXIMA","AJUSTE CERO DC","AJUSTE CERO AC","GUARDAR","VOLVER"};
    const char* const ciclicoOp[]={"TIEMPO TOTAL","TIEMPO ON","TIEMPO OFF","TENSION MINIMA","TENSION MAXIMA","CORRIENTE MINIMA","CORRIENTE MAXIMA","TEMPERATURA MAX.","INTERVALO REGISTRO","AJUSTE CERO DC","AJUSTE CERO AC","GUARDAR","VOLVER"};
    const char* const directoOp[]={"TIEMPO TOTAL","TENSION MINIMA","TENSION MAXIMA","CORRIENTE MINIMA","CORRIENTE MAXIMA","TEMPERATURA MAX.","INTERVALO REGISTRO","AJUSTE CERO DC","AJUSTE CERO AC","GUARDAR","VOLVER"};
    int n=-1;
    if(modo==0)n=menuLista("CONFIG. AUTOMATICO",autoOp,7);
    if(modo==1)n=menuLista("CONFIG. MANUAL",manualOp,9);
    if(modo==2)n=menuLista("CONFIG. CICLICO",ciclicoOp,13);
    if(modo==3)n=menuLista("CONFIG. DIRECTO",directoOp,11);

    bool guardar=false, volver=false;
    bool ejecutarCeroDC=false, ejecutarCeroAC=false;
    if(modo==0){
      if(n==0)cfgEnsayo[modo].tensionNominal=editarDecimal("TENSION NOMINAL",cfgEnsayo[modo].tensionNominal,0.01f,limiteTensionActual(),"V");
      else if(n==1)cfgEnsayo[modo].toleranciaPct=editarDecimal("TOLERANCIA (%)",cfgEnsayo[modo].toleranciaPct,0.5f,50.0f,"%");
      else if(n==2)cfgEnsayo[modo].corrienteMax=editarDecimal("CORRIENTE MAXIMA",cfgEnsayo[modo].corrienteMax,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==3)ejecutarCeroDC=true; else if(n==4)ejecutarCeroAC=true;
      else if(n==5)guardar=true; else if(n==6)volver=true;
    } else if(modo==1){
      if(n==0)cfgEnsayo[modo].tensionMin=editarDecimal("TENSION MINIMA",cfgEnsayo[modo].tensionMin,0.01f,limiteTensionActual(),"V");
      else if(n==1)cfgEnsayo[modo].tensionMax=editarDecimal("TENSION MAXIMA",cfgEnsayo[modo].tensionMax,0.01f,limiteTensionActual(),"V");
      else if(n==2)cfgEnsayo[modo].toleranciaPct=editarDecimal("TOLERANCIA (%)",cfgEnsayo[modo].toleranciaPct,0.5f,50.0f,"%");
      else if(n==3)cfgEnsayo[modo].corrienteMin=editarDecimal("CORRIENTE MINIMA",cfgEnsayo[modo].corrienteMin,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==4)cfgEnsayo[modo].corrienteMax=editarDecimal("CORRIENTE MAXIMA",cfgEnsayo[modo].corrienteMax,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==5)ejecutarCeroDC=true; else if(n==6)ejecutarCeroAC=true;
      else if(n==7)guardar=true; else if(n==8)volver=true;
    } else if(modo==2){
      if(n==0)cfgEnsayo[modo].tiempoTotal=editarTiempo("TIEMPO TOTAL",cfgEnsayo[modo].tiempoTotal);
      else if(n==1)cfgEnsayo[modo].tiempoOn=editarTiempo("TIEMPO ON",cfgEnsayo[modo].tiempoOn);
      else if(n==2)cfgEnsayo[modo].tiempoOff=editarTiempo("TIEMPO OFF",cfgEnsayo[modo].tiempoOff);
      else if(n==3)cfgEnsayo[modo].tensionMin=editarDecimal("TENSION MINIMA",cfgEnsayo[modo].tensionMin,0.01f,limiteTensionActual(),"V");
      else if(n==4)cfgEnsayo[modo].tensionMax=editarDecimal("TENSION MAXIMA",cfgEnsayo[modo].tensionMax,0.01f,limiteTensionActual(),"V");
      else if(n==5)cfgEnsayo[modo].corrienteMin=editarDecimal("CORRIENTE MINIMA",cfgEnsayo[modo].corrienteMin,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==6)cfgEnsayo[modo].corrienteMax=editarDecimal("CORRIENTE MAXIMA",cfgEnsayo[modo].corrienteMax,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==7)cfgEnsayo[modo].temperaturaMax=editarDecimal("TEMP. MAX (0=OFF)",cfgEnsayo[modo].temperaturaMax,1.0f,120.0f,"C");
      else if(n==8)cfgEnsayo[modo].intervaloRegistro=editarTiempo("INTERVALO REGISTRO",cfgEnsayo[modo].intervaloRegistro);
      else if(n==9)ejecutarCeroDC=true; else if(n==10)ejecutarCeroAC=true;
      else if(n==11)guardar=true; else if(n==12)volver=true;
    } else {
      if(n==0)cfgEnsayo[modo].tiempoTotal=editarTiempo("TIEMPO TOTAL",cfgEnsayo[modo].tiempoTotal);
      else if(n==1)cfgEnsayo[modo].tensionMin=editarDecimal("TENSION MINIMA",cfgEnsayo[modo].tensionMin,0.01f,limiteTensionActual(),"V");
      else if(n==2)cfgEnsayo[modo].tensionMax=editarDecimal("TENSION MAXIMA",cfgEnsayo[modo].tensionMax,0.01f,limiteTensionActual(),"V");
      else if(n==3)cfgEnsayo[modo].corrienteMin=editarDecimal("CORRIENTE MINIMA",cfgEnsayo[modo].corrienteMin,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==4)cfgEnsayo[modo].corrienteMax=editarDecimal("CORRIENTE MAXIMA",cfgEnsayo[modo].corrienteMax,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==5)cfgEnsayo[modo].temperaturaMax=editarDecimal("TEMP. MAX (0=OFF)",cfgEnsayo[modo].temperaturaMax,1.0f,120.0f,"C");
      else if(n==6)cfgEnsayo[modo].intervaloRegistro=editarTiempo("INTERVALO REGISTRO",cfgEnsayo[modo].intervaloRegistro);
      else if(n==7)ejecutarCeroDC=true; else if(n==8)ejecutarCeroAC=true;
      else if(n==9)guardar=true; else if(n==10)volver=true;
    }

    // El mismo cero fisico del ACS712 se comparte entre AC/DC y los cuatro modos.
    // La captura guarda la media de offset y el ruido RMS para las dos mediciones.
    if(ejecutarCeroDC || ejecutarCeroAC) {
      if(ejecutarCeroDC) mensaje("AJUSTE CERO DC","RETIRAR CORRIENTE");
      else mensaje("AJUSTE CERO AC","RETIRAR CORRIENTE");
      if(calibrarCeroACS()) mensaje("CERO ACS712","GUARDADO EN ESP32");
      else mensaje("CERO ACS712","ERROR ADS1115");
    }

    if(volver){cfgEnsayo[modo]=respaldo;return;}
    if(guardar){
      String motivo;
      if(!validarConfigModo(modo,motivo)){
        cfgEnsayo[modo]=respaldo;
        mensaje("CONFIG. RECHAZADA",motivo.c_str());
        continue;
      }
      guardarConfigModo(modo);
      respaldo=cfgEnsayo[modo];
      mensaje("CAMBIOS GUARDADOS","CORRECTAMENTE");
      continue;
    }
  }
}

static String textoTensionActual() {
  float v=leerTensionActualV();
  if(!isfinite(v))return "NO DISPONIBLE";
  return String(v,2)+" V";
}
static String textoCorrienteActual() {
  float a=leerCorrienteACS_A();
  if(!isfinite(a))return (tipoMedicion=="AC")?"NO DISP. (AC)":"NO DISPONIBLE";
  return String(a,3)+" A";
}
static void actualizarLineaTension() {
  escribirLinea(1,String("TENSION: ")+textoTensionActual());
}
static void actualizarLineaCorriente() {
  escribirLinea(2,String("CORRIENTE: ")+textoCorrienteActual());
}

// Control real de los reles de carga.
// R1 activo LOW: puentea la lampara serie.
// R2 activo LOW: conecta la carga.
// Secuencia de arranque: lampara insertada -> conectar carga -> puentear lampara.
// Secuencia de parada: desconectar carga -> reinsertar lampara.
static void activarRelesCarga(bool activar) {
  if (activar) {
    digitalWrite(PIN_RELE_1, RELES_OFF); // Lampara insertada.
    digitalWrite(PIN_RELE_2, RELES_OFF); // Primero carga desconectada.
    delay(150);
    digitalWrite(PIN_RELE_2, LOW);       // Conecta carga a traves de lampara.
    delay(700);
    digitalWrite(PIN_RELE_1, LOW);       // Puentea lampara tras precarga.
  } else {
    digitalWrite(PIN_RELE_2, RELES_OFF); // Primero abre carga.
    delay(100);
    digitalWrite(PIN_RELE_1, RELES_OFF); // Vuelve a insertar lampara.
  }
}

static bool solicitarParadaPorJoystick() {
  if (digitalRead(PIN_SW) != LOW) return false;
  delay(35);
  if (digitalRead(PIN_SW) != LOW) return false;
  while (digitalRead(PIN_SW) == LOW) { atenderServidorWeb(); delay(5); }
  delay(120);
  return true;
}

// Espera INICIO. En MANUAL se conserva la pulsacion: debe mantenerse
// presionado durante la prueba. En los demas modos basta una pulsacion breve.
static bool esperarPulsacionInicio(byte modo) {
  escribirLinea(0, "ENSAYO PREPARADO");
  escribirLinea(1, modo == 1 ? "MANTENGA INICIO" : "PULSE BOTON INICIO");
  escribirLinea(2, modo == 1 ? "SOLTAR: DETENER" : "");
  escribirLinea(3, "SW: CANCELAR");

  while (true) {
    atenderServidorWeb();
    if (digitalRead(PIN_SW) == LOW) {
      delay(35);
      if (digitalRead(PIN_SW) == LOW) {
        while (digitalRead(PIN_SW) == LOW) { atenderServidorWeb(); delay(5); }
        delay(120);
        return false;
      }
    }
    if (digitalRead(PIN_PULSADOR_INICIO) == LOW) {
      delay(35);
      if (digitalRead(PIN_PULSADOR_INICIO) == LOW) {
        if (modo != 1) {
          while (digitalRead(PIN_PULSADOR_INICIO) == LOW) {
            atenderServidorWeb(); delay(5);
          }
        }
        return true;
      }
    }
    delay(5);
  }
}

static bool esperarRepetirOSalir(byte modo) {
  // Conserva en pantalla el resultado recien mostrado; solo espera INICIO o SW.
  while (true) {
    atenderServidorWeb();
    if (digitalRead(PIN_SW) == LOW) {
      delay(35);
      if (digitalRead(PIN_SW) == LOW) {
        while (digitalRead(PIN_SW) == LOW) { atenderServidorWeb(); delay(5); }
        return false;
      }
    }
    if (digitalRead(PIN_PULSADOR_INICIO) == LOW) {
      delay(35);
      if (digitalRead(PIN_PULSADOR_INICIO) == LOW) {
        if (modo != 1) {
          while (digitalRead(PIN_PULSADOR_INICIO) == LOW) {
            atenderServidorWeb(); delay(5);
          }
        }
        return true;
      }
    }
    delay(5);
  }
}

static void cerrarSesionEnsayoSD(byte modo) {
  registrarSD(String(nombresModo[modo]), "CIERRE", "OFF", 0, "CIERRE DE SESION");
  archivoEnsayoSD = "";
  modoArchivoSD = "";
}

static void mostrarResultadoEnsayo(byte modo, uint32_t numero, const String& resultado) {
  escribirLinea(0, String(nombresModo[modo]) + " - RESULTADO");
  escribirLinea(1, resultado);
  escribirLinea(2, String("PRUEBA N: ") + numero);
  escribirLinea(3, "SW SALIR INICIO REP");
}

static bool comprobarProtecciones(byte modo, bool cargaActiva, float &v, float &a, float &t, String &motivo) {
  v = leerTensionActualV();
  a = leerCorrienteACS_A();
  t = (modo >= 2 && cfgEnsayo[modo].temperaturaMax > 0.0f) ? leerTemperaturaC() : NAN;

  if (!isfinite(v)) { motivo = "TENSION NO DISP."; return false; }
  if (v > limiteTensionActual()) { motivo = "SOBRETENSION"; return false; }
  if (!isfinite(a)) { motivo = "ACS SIN CALIBRAR"; return false; }
  if (a > LIMITE_CORRIENTE_ENSAYO_A) { motivo = "SOBRECORRIENTE"; return false; }
  if (modo != 0 && (modo == 1 || cargaActiva) && (a < cfgEnsayo[modo].corrienteMin || a > cfgEnsayo[modo].corrienteMax)) {
    motivo = "CORRIENTE FUERA RANGO"; return false;
  }
  if (modo >= 2 && cfgEnsayo[modo].temperaturaMax > 0.0f) {
    if (!isfinite(t)) { motivo = "FALLO SENSOR LM35"; return false; }
    if (t >= cfgEnsayo[modo].temperaturaMax) { motivo = "CORTE TEMPERATURA"; return false; }
  }
  return true;
}

static void mostrarLecturasEnsayo(float v, float a, float t, byte modo,
                                  uint32_t transcurrido, bool cargaActiva) {
  escribirLinea(0, String(nombresModo[modo]) + (cargaActiva ? " - CARGA ON" : " - CARGA OFF"));
  escribirLinea(1, isfinite(v) ? "V: " + String(v, 2) + " V" : "V: NO DISP.");
  escribirLinea(2, isfinite(a) ? "I: " + String(a, 3) + " A" : "I: NO DISP.");
  if (modo >= 2) {
    String s = isfinite(t) ? "T: " + String(t, 1) + " C" : "T: NO DISP.";
    s += " " + formatoTiempo(transcurrido / 1000UL);
    escribirLinea(3, s);
  } else {
    escribirLinea(3, "SW: DETENER");
  }
}

static void finalizarEnsayo(byte modo, const String &resultado, uint32_t inicio,
                             uint32_t numeroPrueba) {
  activarRelesCarga(false);
  registrarSD(String(nombresModo[modo]), "FIN_PRUEBA", "OFF",
              (millis() - inicio) / 1000UL,
              String("PRUEBA ") + numeroPrueba + ": " + resultado);
  modoActualWeb = "SIN ENSAYO";
  mostrarResultadoEnsayo(modo, numeroPrueba, resultado);
}

static bool ejecutarEnsayoAutomatico(uint32_t numeroPrueba) {
  const ConfigModoEnsayo &c = cfgEnsayo[0];
  modoActualWeb = "AUTOMATICO";
  byte aprobados = 0;
  registrarSD("AUTOMATICO", "INICIO_PRUEBA", "OFF", 0,
              String("PRUEBA ") + numeroPrueba);
  for (byte prueba = 1; prueba <= 3; prueba++) {
    activarRelesCarga(true);
    unsigned long inicio = millis();
    while (millis() - inicio < 1200UL) {
      atenderServidorWeb();
      if (solicitarParadaPorJoystick()) {
        activarRelesCarga(false);
        registrarSD("AUTOMATICO", "CANCELADA", "OFF", prueba,
                    String("PRUEBA ") + numeroPrueba + " CANCELADA");
        modoActualWeb = "SIN ENSAYO";
        return false;
      }
      delay(20);
    }
    float v=leerTensionActualV();
    float a=leerCorrienteACS_A();
    float vmin=c.tensionNominal*(1.0f-c.toleranciaPct/100.0f);
    float vmax=c.tensionNominal*(1.0f+c.toleranciaPct/100.0f);
    bool aprobado=isfinite(v)&&v>=vmin&&v<=vmax&&
                  v<=limiteTensionActual();
    if (aprobado) aprobados++;
    activarRelesCarga(false);
    registrarSD("AUTOMATICO","MEDICION","OFF",prueba,
                String("PRUEBA ")+numeroPrueba+";MEDICION "+prueba+
                (aprobado?";OK":";FUERA DE RANGO"));
    escribirLinea(0, String("AUTOMATICO ") + prueba + "/3");
    escribirLinea(1, isfinite(v) ? "V: "+String(v,2)+" V" : "V: NO DISP.");
    escribirLinea(2, isfinite(a) ? "I: "+String(a,3)+" A" : "I: NO DISP.");
    escribirLinea(3, String("APROBADOS: ")+aprobados);
    delay(700);
    if (prueba==2 && (aprobados==2 || aprobados==0)) break;
  }
  String resultado = aprobados >= 2 ? "MAYORIA: APROBADO" : "MAYORIA: NO APROBADO";
  registrarSD("AUTOMATICO","RESULTADO","OFF",aprobados,
              String("PRUEBA ")+numeroPrueba+";"+resultado);
  modoActualWeb = "SIN ENSAYO";
  registrarSD("AUTOMATICO","FIN_PRUEBA","OFF",aprobados,
              String("PRUEBA ")+numeroPrueba+": "+resultado);
  mostrarResultadoEnsayo(0, numeroPrueba, resultado);
  return true;
}

static bool ejecutarEnsayoContinuo(byte modo, uint32_t numeroPrueba) {
  const ConfigModoEnsayo &c=cfgEnsayo[modo];
  uint32_t inicio=millis(), ultimoTick=inicio;
  uint32_t tiempoActivo=0, ultimaMuestra=0, ultimoRegistro=0;
  bool cargaActiva=false, pausado=false, inicioBloqueado=false;
  String motivo="DETENIDO POR USUARIO";
  registrarSD(String(nombresModo[modo]),"INICIO_PRUEBA","OFF",0,
              String("PRUEBA ")+numeroPrueba);
  modoActualWeb=String(nombresModo[modo]);

  if (modo==1 || modo==3) {
    activarRelesCarga(true);
    cargaActiva=true;
  }

  while (true) {
    atenderServidorWeb();
    uint32_t ahora=millis();
    uint32_t delta=ahora-ultimoTick;
    ultimoTick=ahora;

    if (solicitarParadaPorJoystick()) {
      motivo="CANCELADO POR USUARIO";
      break;
    }

    if (modo==1) {
      // MANUAL: la carga permanece activa mientras INICIO siga presionado.
      if (digitalRead(PIN_PULSADOR_INICIO)==HIGH) {
        motivo="MANUAL DETENIDO AL SOLTAR INICIO";
        break;
      }
    } else {
      // CICLICO/DIRECTO: cada nueva pulsacion alterna PAUSA/REANUDAR.
      bool botonBajo=(digitalRead(PIN_PULSADOR_INICIO)==LOW);
      if (botonBajo && !inicioBloqueado) {
        delay(35);
        if (digitalRead(PIN_PULSADOR_INICIO)==LOW) {
          pausado=!pausado;
          inicioBloqueado=true;
          if (pausado) {
            activarRelesCarga(false);
            cargaActiva=false;
            escribirLinea(0, String(nombresModo[modo]) + " - PAUSADO");
            escribirLinea(1, "INICIO: REANUDAR");
            escribirLinea(2, "SW: CANCELAR");
            registrarSD(String(nombresModo[modo]),"PAUSA","OFF",
                        tiempoActivo/1000UL,"PAUSA POR INICIO");
          } else {
            if (modo==3) {
              activarRelesCarga(true);
              cargaActiva=true;
            }
            registrarSD(String(nombresModo[modo]),"REANUDAR",
                        cargaActiva?"ON":"OFF",tiempoActivo/1000UL,
                        "REANUDACION POR INICIO");
          }
        }
      }
      if (!botonBajo) inicioBloqueado=false;
      if (pausado) { delay(10); continue; }
    }

    tiempoActivo+=delta;
    uint32_t transcurrido=tiempoActivo;
    if (modo>=2 && transcurrido >= c.tiempoTotal*1000UL) {
      motivo="TIEMPO COMPLETADO";
      break;
    }

    if (modo==2) {
      uint32_t periodo=c.tiempoOn+c.tiempoOff;
      bool debeActivar=(periodo>0 && (transcurrido/1000UL)%periodo < c.tiempoOn);
      if (debeActivar != cargaActiva) {
        activarRelesCarga(debeActivar);
        cargaActiva=debeActivar;
        registrarSD("CICLICO",debeActivar?"CARGA_ON":"CARGA_OFF",
                    debeActivar?"ON":"OFF",transcurrido/1000UL,
                    String("PRUEBA ")+numeroPrueba+";CAMBIO DE CICLO");
      }
    }

    if (ahora-ultimaMuestra>=500UL) {
      ultimaMuestra=ahora;
      float v=NAN,a=NAN,t=NAN;
      if (!comprobarProtecciones(modo,cargaActiva,v,a,t,motivo)) break;
      if (modo==1) {
        float vmin=c.tensionMin*(1.0f-c.toleranciaPct/100.0f);
        float vmax=c.tensionMax*(1.0f+c.toleranciaPct/100.0f);
        if (v<vmin || v>vmax) { motivo="TENSION FUERA RANGO"; break; }
      } else if (modo>=2) {
        if (v<c.tensionMin || v>c.tensionMax) {
          motivo="TENSION FUERA RANGO"; break;
        }
      }
      mostrarLecturasEnsayo(v,a,t,modo,transcurrido,cargaActiva);
      if (pausado) escribirLinea(0,String(nombresModo[modo])+" - PAUSADO");
    }

    if (c.intervaloRegistro>0 && ahora-ultimoRegistro>=c.intervaloRegistro*1000UL) {
      ultimoRegistro=ahora;
      registrarSD(String(nombresModo[modo]),"MUESTRA",
                  cargaActiva?"ON":"OFF",transcurrido/1000UL,
                  String("PRUEBA ")+numeroPrueba+";REGISTRO PERIODICO");
    }
    delay(20);
  }

  finalizarEnsayo(modo,motivo,inicio,numeroPrueba);
  return motivo!="CANCELADO POR USUARIO";
}

static void mostrarBloqueoEnsayo(byte modo,const String& motivo) {
  activarRelesCarga(false);
  registrarSD(String(nombresModo[modo]),"BLOQUEADO","OFF",0,motivo);
  mensaje("ENSAYO NO INICIADO",motivo.c_str());
}

void menuEnsayos(byte modoInicial) {
  if (modoInicial>3) modoInicial=0;
  byte modo=modoInicial;
  uint32_t contadorPruebas=0;
  bool sesionAbierta=false;

  while (true) {
    cargarConfigModo(modo);
    modoActualWeb=String(nombresModo[modo]);
    const char* const op[]={"INICIAR","CONFIGURACION","VOLVER"};
    String titulo="MODO "+String(nombresModo[modo]);
    int n=menuLista(titulo.c_str(),op,3);
    if (n==2) {
      activarRelesCarga(false);
      if (sesionAbierta) cerrarSesionEnsayoSD(modo);
      modoActualWeb="SIN ENSAYO";
      return;
    }
    if (n==1) { configurarModo(modo); continue; }

    String motivo;
    if (!validarConfigModo(modo,motivo)) { mostrarBloqueoEnsayo(modo,motivo); continue; }
    float esperadoMin,esperadoMax;
    rangoEsperadoModo(modo,esperadoMin,esperadoMax);
    if (tipoMedicion=="AC") {
      if (esperadoMax>LIMITE_TENSION_AC || !ads1115OK ||
          !seleccionarRangoAC(esperadoMin,esperadoMax)) {
        mostrarBloqueoEnsayo(modo,"RANGO ZMPT NO DISP."); continue;
      }
    } else if (esperadoMax>LIMITE_TENSION_DC || !ina219OK) {
      mostrarBloqueoEnsayo(modo,"INA219 / LIMITE DC"); continue;
    }

    float v=leerTensionActualV();
    if (!isfinite(v) || v <= 0.0f) {
      mostrarBloqueoEnsayo(modo,"TENSION NO DISPONIBLE"); continue;
    }
    if (v > limiteTensionActual()) {
      mostrarBloqueoEnsayo(modo,"SOBRETENSION"); continue;
    }
    if (!isfinite(leerCorrienteACS_A())) {
      mostrarBloqueoEnsayo(modo,"ACS SIN CALIBRAR"); continue;
    }
    if (modo>=2 && cfgEnsayo[modo].temperaturaMax>0) {
      float t=leerTemperaturaC();
      if (!isfinite(t)) { mostrarBloqueoEnsayo(modo,"TEMP. NO DISPONIBLE"); continue; }
    }

    if (!esperarPulsacionInicio(modo)) {
      modoActualWeb="SIN ENSAYO";
      continue;
    }

    if (!sesionAbierta) {
      contadorPruebas=0;
      registrarSD(String(nombresModo[modo]),"APERTURA_SESION","OFF",0,
                  "SESION DE ENSAYOS");
      sesionAbierta=true;
    }

    bool repetir=true;
    bool resultadoCompleto=true;
    while (repetir) {
      contadorPruebas++;
      if (modo==0) {
        resultadoCompleto=ejecutarEnsayoAutomatico(contadorPruebas);
      } else {
        resultadoCompleto=ejecutarEnsayoContinuo(modo,contadorPruebas);
      }
      activarRelesCarga(false);
      modoActualWeb="SIN ENSAYO";

      if (!resultadoCompleto) break;
      repetir=esperarRepetirOSalir(modo);
    }

    if (!repetir || !resultadoCompleto) {
      cerrarSesionEnsayoSD(modo);
      sesionAbierta=false;
      contadorPruebas=0;
    }
  }
}


/* ================= 04_MENU_WIFI.ino ================= */

#include <Preferences.h>
#include <string.h>

static const byte WIFI_MAX_GUARDADAS = 5;
static const char WIFI_AP_SSID[] = "PROBADOR_DC_V4";
static const char WIFI_AP_CLAVE[] = "12345678";
static Preferences wifiPrefs;

static bool wifiLevantarAP() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  bool iniciado=WiFi.softAP(WIFI_AP_SSID,WIFI_AP_CLAVE);
  delay(300);
  if(iniciado) {
    Serial.println("AP DE EMERGENCIA ACTIVO");
    Serial.print("RED: ");Serial.println(WIFI_AP_SSID);
    Serial.print("CLAVE: ");Serial.println(WIFI_AP_CLAVE);
    Serial.print("PANEL WEB: http://");Serial.println(WiFi.softAPIP());
  }
  return iniciado;
}

static bool wifiIniciarAPEmergencia() {
  // Levanta el punto de acceso local sin desconectar la red STA.
  bool iniciado = wifiLevantarAP();

  if (!iniciado) {
    Serial.println("ERROR: NO SE PUDO INICIAR AP DE EMERGENCIA");
    mensaje("ERROR AL INICIAR AP", "REINTENTE");
    return false;
  }

  IPAddress ipAP = WiFi.softAPIP();
  Serial.println("PUNTO DE ACCESO DE EMERGENCIA ACTIVO");
  Serial.print("RED: "); Serial.println(WIFI_AP_SSID);
  Serial.print("CLAVE: "); Serial.println(WIFI_AP_CLAVE);
  Serial.print("PANEL WEB: http://"); Serial.println(ipAP);

  if (lcdOK) lcd->clear();
  escribirLinea(0, "AP EMERGENCIA ACTIVO");
  escribirLinea(1, WIFI_AP_SSID);
  escribirLinea(2, "CLAVE: 12345678");
  escribirLinea(3, "IP: 192.168.4.1");
  while (digitalRead(PIN_SW) == LOW) delay(10);
  while (digitalRead(PIN_SW) == HIGH) {
    atenderServidorWeb();
    delay(10);
  }
  delay(180);
  return true;
}

static String wifiLeerSSID(byte indice) {
  wifiPrefs.begin("wifi_cfg", true);
  String valor = wifiPrefs.getString((String("ssid") + indice).c_str(), "");
  wifiPrefs.end();
  return valor;
}

static String wifiLeerClave(byte indice) {
  wifiPrefs.begin("wifi_cfg", true);
  String valor = wifiPrefs.getString((String("pass") + indice).c_str(), "");
  wifiPrefs.end();
  return valor;
}

static int wifiCantidadGuardadas() {
  int cantidad = 0;
  for (byte i = 0; i < WIFI_MAX_GUARDADAS; i++) {
    if (wifiLeerSSID(i).length() > 0) cantidad++;
  }
  return cantidad;
}

static bool wifiGuardarDatos(const String& ssid, const String& clave) {
  int destino = -1;

  for (byte i = 0; i < WIFI_MAX_GUARDADAS; i++) {
    String existente = wifiLeerSSID(i);
    if (existente == ssid) {
      destino = i;
      break;
    }
    if (destino < 0 && existente.length() == 0) destino = i;
  }

  if (destino < 0) return false;

  wifiPrefs.begin("wifi_cfg", false);
  wifiPrefs.putString((String("ssid") + destino).c_str(), ssid);
  wifiPrefs.putString((String("pass") + destino).c_str(), clave);
  wifiPrefs.end();
  return true;
}

static void wifiEliminarGuardada(byte indice) {
  if (indice >= WIFI_MAX_GUARDADAS) return;

  wifiPrefs.begin("wifi_cfg", false);
  for (byte i = indice; i < WIFI_MAX_GUARDADAS - 1; i++) {
    String siguienteSSID = wifiPrefs.getString((String("ssid") + (i + 1)).c_str(), "");
    String siguientePass = wifiPrefs.getString((String("pass") + (i + 1)).c_str(), "");
    wifiPrefs.putString((String("ssid") + i).c_str(), siguienteSSID);
    wifiPrefs.putString((String("pass") + i).c_str(), siguientePass);
  }
  wifiPrefs.remove((String("ssid") + (WIFI_MAX_GUARDADAS - 1)).c_str());
  wifiPrefs.remove((String("pass") + (WIFI_MAX_GUARDADAS - 1)).c_str());
  wifiPrefs.end();
}

static void dibujarListaRedes(int total, int elegido) {
  if (!lcdOK) {
    Serial.println("REDES ENCONTRADAS:");
    int inicio = elegido - 1;
    if (inicio < 0) inicio = 0;
    if (inicio > total - 3) inicio = (total > 3) ? total - 3 : 0;
    for (int fila = 0; fila < 3 && inicio + fila < total; fila++) {
      int i = inicio + fila;
      String linea = (i == elegido) ? "> " : "  ";
      linea += WiFi.SSID(i);
      linea += " ";
      linea += String(WiFi.RSSI(i));
      Serial.println(linea);
    }
    return;
  }

  escribirLinea(0, "REDES ENCONTRADAS");
  int inicio = elegido - 1;
  if (inicio < 0) inicio = 0;
  if (inicio > total - 3) inicio = (total > 3) ? total - 3 : 0;

  for (int fila = 0; fila < 3; fila++) {
    int i = inicio + fila;
    if (i < total) {
      String linea = (i == elegido) ? ">" : " ";
      linea += WiFi.SSID(i);
      linea += " ";
      linea += String(WiFi.RSSI(i));
      escribirLinea(fila + 1, linea);
    } else {
      escribirLinea(fila + 1, "");
    }
  }
}

static int elegirRedEscaneada(int total) {
  if (total <= 0) return -1;
  int elegido = 0;
  dibujarListaRedes(total, elegido);

  while (true) {
    int y = analogRead(PIN_VRY);
    if (y < 1100) {
      elegido = (elegido + total - 1) % total;
      dibujarListaRedes(total, elegido);
      delay(190);
    } else if (y > 3000) {
      elegido = (elegido + 1) % total;
      dibujarListaRedes(total, elegido);
      delay(190);
    }

    if (digitalRead(PIN_SW) == LOW) {
      delay(180);
      while (digitalRead(PIN_SW) == LOW) delay(10);
      return elegido;
    }
  }
}

// Joystick: arriba/abajo cambia caracter; izquierda/derecha mueve cursor.
// Pulsacion corta escribe; pulsacion larga termina. La clave se ve completa.
static bool wifiIngresarClave(String& clave) {
  const char* caracteres = " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!@#$%&*()-_=+.,:;";
  const int cantidadCaracteres = strlen(caracteres);
  const int indiceBorrar = cantidadCaracteres;
  int seleccionado = 1;
  int cursor = 0;
  clave = "";

  if (lcdOK) lcd->clear();
  escribirLinea(0, "CLAVE WIFI VISIBLE");
  escribirLinea(3, "CLICK=LETRA HOLD=OK");

  while (true) {
    String vista = clave;
    if (cursor == vista.length()) vista += caracteres[seleccionado < cantidadCaracteres ? seleccionado : 0];

    int inicio = 0;
    if (cursor >= 19) inicio = cursor - 18;
    String linea = vista.substring(inicio, inicio + 20);
    escribirLinea(1, linea);

    String estado = "POS:";
    estado += String(cursor + 1);
    estado += " ";
    estado += (seleccionado == indiceBorrar) ? "BORRAR" : String(caracteres[seleccionado]);
    escribirLinea(2, estado);

    int y = analogRead(PIN_VRY);
    int x = analogRead(PIN_VRX);

    if (y < 1100) {
      seleccionado = (seleccionado + 1) % (cantidadCaracteres + 1);
      delay(180);
    } else if (y > 3000) {
      seleccionado--;
      if (seleccionado < 0) seleccionado = cantidadCaracteres;
      delay(180);
    }

    if (x < 1100) {
      if (cursor > 0) cursor--;
      delay(180);
    } else if (x > 3000) {
      if (cursor < (int)clave.length()) cursor++;
      delay(180);
    }

    if (digitalRead(PIN_SW) == LOW) {
      unsigned long inicioPulsacion = millis();
      while (digitalRead(PIN_SW) == LOW) delay(10);
      unsigned long duracion = millis() - inicioPulsacion;

      if (duracion >= 900) {
        // Se admite clave vacia para redes abiertas.
        if (clave.length() > 0 && (clave.length() < 8 || clave.length() > 63)) {
          mensaje("CLAVE INVALIDA", "USE 8 A 63");
          if (lcdOK) lcd->clear();
          escribirLinea(0, "CLAVE WIFI VISIBLE");
          escribirLinea(3, "CLICK=LETRA HOLD=OK");
          continue;
        }
        return true;
      }

      if (seleccionado == indiceBorrar) {
        if (cursor > 0 && clave.length() > 0) {
          clave.remove(cursor - 1, 1);
          cursor--;
        }
      } else {
        char c = caracteres[seleccionado];
        if (cursor < (int)clave.length()) {
          clave.setCharAt(cursor, c);
        } else if (clave.length() < 63) {
          clave += c;
        }
        if (cursor < 63) cursor++;
      }
      delay(160);
    }
  }
}

static void menuRedesGuardadas() {
  int cantidad = wifiCantidadGuardadas();
  if (cantidad == 0) {
    mensaje("SIN REDES GUARDADAS", "");
    return;
  }

  String nombres[WIFI_MAX_GUARDADAS];
  const char* opciones[WIFI_MAX_GUARDADAS];
  int mapa[WIFI_MAX_GUARDADAS];
  int usados = 0;

  for (byte i = 0; i < WIFI_MAX_GUARDADAS; i++) {
    nombres[usados] = wifiLeerSSID(i);
    if (nombres[usados].length() > 0) {
      mapa[usados] = i;
      opciones[usados] = nombres[usados].c_str();
      usados++;
    }
  }

  int elegido = menuLista("REDES GUARDADAS", opciones, usados);
  if (elegido < 0 || elegido >= usados) return;

  const char* acciones[] = {"ELIMINAR RED", "VOLVER"};
  int accion = menuLista("RED SELECCIONADA", acciones, 2);
  if (accion == 0) {
    wifiEliminarGuardada(mapa[elegido]);
    mensaje("RED ELIMINADA", "CORRECTAMENTE");
  }
}


bool wifiConectarGuardadas() {
  if (wifiCantidadGuardadas() == 0) {
    if (lcdOK) lcd->clear();
    escribirLinea(0, "WIFI SIN CONFIGURAR");
    escribirLinea(1, "GUARDE UNA RED");
    delay(1800);
    return false;
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.disconnect(false, false);
  delay(200);

  if (lcdOK) lcd->clear();
  escribirLinea(0, "BUSCANDO RED WIFI");
  escribirLinea(1, "REDES GUARDADAS");

  int total = WiFi.scanNetworks();
  if (total <= 0) {
    if (lcdOK) lcd->clear();
    escribirLinea(0, "NO HAY REDES");
    escribirLinea(1, "WIFI DISPONIBLES");
    WiFi.scanDelete();
    delay(1800);
    return false;
  }

  // El escaneo ESP32 ordena normalmente por señal; se prueban primero
  // las redes guardadas que aparecen disponibles con mejor señal.
  for (int red = 0; red < total; red++) {
    String ssidDetectado = WiFi.SSID(red);

    for (byte i = 0; i < WIFI_MAX_GUARDADAS; i++) {
      String ssidGuardado = wifiLeerSSID(i);
      if (ssidGuardado.length() == 0 || ssidGuardado != ssidDetectado) continue;

      String clave = wifiLeerClave(i);
      if (lcdOK) lcd->clear();
      escribirLinea(0, "CONECTANDO WIFI");
      String nombre = ssidGuardado;
      if (nombre.length() > 20) nombre = nombre.substring(0, 20);
      escribirLinea(1, nombre);

      WiFi.begin(ssidGuardado.c_str(), clave.c_str());
      unsigned long inicio = millis();

      while (WiFi.status() != WL_CONNECTED && millis() - inicio < 12000) {
        delay(200);
      }

      if (WiFi.status() == WL_CONNECTED) {
        if (lcdOK) lcd->clear();
        escribirLinea(0, "WIFI CONECTADO");
        escribirLinea(1, nombre);
        escribirLinea(2, WiFi.localIP().toString());
        WiFi.scanDelete();
        delay(2200);
        return true;
      }

      WiFi.disconnect(false, false);
      delay(250);
    }
  }

  WiFi.scanDelete();
  if (lcdOK) lcd->clear();
  escribirLinea(0, "SIN CONEXION WIFI");
  escribirLinea(1, "REVISAR CLAVES");
  escribirLinea(2, "O AP EMERGENCIA");
  delay(2200);
  return false;
}

static void wifiMostrarEstado() {
  if (lcdOK) lcd->clear();

  if (WiFi.status() == WL_CONNECTED) {
    escribirLinea(0, "WIFI CONECTADO");
    escribirLinea(1, WiFi.SSID());
    escribirLinea(2, WiFi.localIP().toString());
  } else {
    escribirLinea(0, "WIFI DESCONECTADO");
    escribirLinea(1, "SIN DIRECCION IP");
  }

  escribirLinea(3, "SW: VOLVER");
  while (digitalRead(PIN_SW) == LOW) delay(10);
  while (digitalRead(PIN_SW) == HIGH) delay(10);
  delay(180);
}

void menuWifi() {
  const char* const op[] = {
    "ESCANEAR REDES",
    "REDES GUARDADAS",
    "CONECTAR REDES",
    "ESTADO WIFI",
    "MODO AP EMERGENCIA",
    "VOLVER"
  };

  int n = menuLista("WIFI", op, 6);

  if (n == 0) {
    WiFi.mode(WIFI_STA);
    mensaje("BUSCANDO REDES...", "ESPERE");
    int total = WiFi.scanNetworks();

    if (total < 0) {
      mensaje("ERROR DE ESCANEO", "REINTENTE");
    } else if (total == 0) {
      mensaje("SIN REDES", "DISPONIBLES");
    } else {
      int elegida = elegirRedEscaneada(total);
      if (elegida >= 0) {
        String ssid = WiFi.SSID(elegida);
        String clave;
        bool redAbierta = (WiFi.encryptionType(elegida) == WIFI_AUTH_OPEN);

        if (redAbierta) {
          clave = "";
        } else {
          if (!wifiIngresarClave(clave)) {
            WiFi.scanDelete();
            return;
          }
        }

        if (wifiGuardarDatos(ssid, clave)) {
          mensaje("RED GUARDADA", ssid.c_str());
        } else {
          mensaje("MEMORIA COMPLETA", "ELIMINE UNA RED");
        }
      }
    }
    WiFi.scanDelete();

  } else if (n == 1) {
    menuRedesGuardadas();

  } else if (n == 2) {
    wifiConectarGuardadas();

  } else if (n == 3) {
    wifiMostrarEstado();

  } else if (n == 4) {
    wifiIniciarAPEmergencia();
  }
}


/* ================= 05_MENU_CONFIGURACION.ino ================= */

void menuConfiguracion() {
  const char* const op[] = {"CALIBRACION", "CONFIG. GPIO", "DIAGNOSTICO", "CONFIG. TECNICA", "SISTEMA Y MEMORIA", "RESTAURAR AJUSTES", "INFORMACION TECNICA", "VOLVER"};
  int n = menuLista("CONFIGURACION", op, 8);
  switch (n) {
    case 0: menuCalibracion(); break;
    case 1: menuGPIO(); break;
    case 2: menuDiagnostico(); break;
    case 3: menuConfigTecnica(); break;
    case 4: menuMemoria(); break;
    case 5: menuRestaurar(); break;
    case 6: menuInfo(); break;
  }
}


/* ================= 06_MENU_CALIBRACION.ino ================= */

/*
  CALIBRACION INDEPENDIENTE DE TENSION Y CORRIENTE AC/DC.
  La opcion TEMPERATURA muestra la lectura habilitada (LM35 A2 y/o DS18B20 GPIO27).
*/
void menuCalibracion() {
  const char* const op[] = {
    "TENSION DC", "TENSION AC", "CORRIENTE DC",
    "CORRIENTE AC", "CERO ACS712", "CAL. CORRIENTE DC REAL", "CAL. CORRIENTE AC REAL", "TEMPERATURA", "VOLVER"
  };
  while (true) {
    int n=menuLista("CALIBRACION",op,9);
    if(n==8) return;
    if(n==0) {
      tensionDCFactor=editarDecimal("FACTOR TENSION DC",tensionDCFactor,0.001f,1.5f,"x");
      tensionDCOffset=editarDecimal("OFFSET TENSION DC",fabsf(tensionDCOffset),0.01f,5.0f,"V");
      // La correccion de offset puede ser positiva o negativa: se selecciona signo aparte.
      const char* const signo[]={"OFFSET POSITIVO","OFFSET NEGATIVO"};
      int s=menuLista("SIGNO OFFSET",signo,2);
      if(s==1) tensionDCOffset=-tensionDCOffset;
      guardarConfigAnalogica();
      mensaje("TENSION DC","CALIBRACION GUARDADA");
    } else if(n==1) {
      zmptAjusteFactor=editarDecimal("AJUSTE ZMPT",zmptAjusteFactor,0.001f,10.0f,"x");
      guardarConfigAnalogica();
      mensaje("TENSION AC","CALIBRACION GUARDADA");
    } else if(n==2) {
      acsSensDC_VA=editarDecimal("SENS ACS DC",acsSensDC_VA,0.001f,1.0f,"V/A");
      guardarConfigAnalogica();
      mensaje("CORRIENTE DC","FACTOR GUARDADO");
    } else if(n==3) {
      acsSensAC_VA=editarDecimal("SENS ACS AC",acsSensAC_VA,0.001f,1.0f,"V/A");
      guardarConfigAnalogica();
      mensaje("CORRIENTE AC","FACTOR GUARDADO");
    } else if(n==4) {
      mensaje("ACS712 SIN CORRIENTE","RETIRAR CORRIENTE");
      if(calibrarCeroACS()) mensaje("CERO ACS712","GUARDADO");
      else mensaje("CERO ACS712","ERROR ADS1115");
    } else if(n==5) {
      calibrarCorrienteReferencia(false);
    } else if(n==6) {
      calibrarCorrienteReferencia(true);
    } else if(n==7) {
      float t = leerTemperaturaC();
      if (isfinite(t)) {
        String valor = String(t, 1) + " C";
        mensaje("TEMPERATURA ACTUAL", valor.c_str());
      } else mensaje("TEMPERATURA", "SIN SENSOR HABILITADO");
    }
  }
}


/* ================= 07_MENU_GPIO_RELES.ino ================= */

/*
  CONFIGURACION Y PRUEBA DE RELES.
  R1=GPIO25 puente de lampara; R2=GPIO26 conexion de carga;
  R3=GPIO16 selector AC/DC; R4=GPIO17 reservado.
  Rele activo LOW. Las pruebas individuales permiten comprobar cada salida.
*/
static void apagarTodosLosReles() {
  digitalWrite(PIN_RELE_2, RELES_OFF);
  digitalWrite(PIN_RELE_1, RELES_OFF);
  digitalWrite(PIN_RELE_3, (tipoMedicion=="DC") ? LOW : HIGH);
  digitalWrite(PIN_RELE_4, RELES_OFF);
}

static void probarReleIndividual(byte numero) {
  const int pines[] = {PIN_RELE_1, PIN_RELE_2, PIN_RELE_3, PIN_RELE_4};
  if (numero < 1 || numero > 4) return;
  apagarTodosLosReles();
  String titulo = "PRUEBA RELE " + String(numero);
  escribirLinea(0, titulo);
  escribirLinea(1, "PULSO 500 ms");
  escribirLinea(2, "SALIDA INDIVIDUAL");
  escribirLinea(3, "ESPERE...");
  digitalWrite(pines[numero - 1], LOW);
  delay(500);
  digitalWrite(pines[numero - 1], RELES_OFF);
  apagarTodosLosReles();
  String resultado = "RELE " + String(numero);
  mensaje(resultado.c_str(), "PULSO COMPLETADO");
}

void menuGPIO() {
  const char* const op[] = {
    "MAPA R1:25 R2:26",
    "PROBAR RELE 1",
    "PROBAR RELE 2",
    "PROBAR RELE 3",
    "PROBAR RELE 4",
    "APAGAR TODOS",
    "VOLVER"
  };
  while (true) {
    int n = menuLista("CONFIGURACION GPIO", op, 7);
    if (n == 6) { apagarTodosLosReles(); return; }
    if (n == 0) {
      apagarTodosLosReles();
      mensaje("R1:25 R2:26", "R3:16 R4:17");
    } else if (n >= 1 && n <= 4) {
      probarReleIndividual((byte)n);
    } else if (n == 5) {
      apagarTodosLosReles();
      mensaje("R1/R2/R4 APAGADOS", tipoMedicion=="DC" ? "R3: DC" : "R3: AC");
    }
  }
}


/* ================= 08_MENU_DIAGNOSTICO.ino ================= */

void menuDiagnostico() {
  const char* const op[] = {
    "ESP32", "INA219 TENSION", "ADS1115", "ACS712",
    "TEMPERATURA A2", "TEMPERATURA GPIO27", "RELES", "MICRO SD", "WIFI",
    "REPETIR DIAGNOSTICO", "VOLVER"
  };
  int n=menuLista("DIAGNOSTICO",op,11);
  if(n==0) mensaje("ESP32 WROOM-32","INICIADO");
  else if(n==1) mensaje("INA219 TENSION DC",ina219OK?"DETECTADO":"NO DISPONIBLE");
  else if(n==2) mensaje("ADS A0/A1/A2",ads1115OK?"0x48 DETECTADO":"NO DISPONIBLE");
  else if(n==3) {
    if(!ads1115OK) mensaje("ACS712","ADS1115 NO DISP.");
    else if(!acsCeroValido) mensaje("ACS712","CALIBRAR CERO");
    else if(!acsDivisorValidado) mensaje("ACS712","CONFIGURAR DIVISOR");
    else mensaje("ACS712","CONFIGURADO");
  } else if(n==4) {
    float t=leerTemperaturaLM35C();
    if(isfinite(t)){String s=String(t,1)+" C - A2";mensaje("LM35 DETECTADO",s.c_str());}
    else mensaje("LM35 A2","NO DISPONIBLE / OFF");
  } else if(n==5) {
    float t=leerTemperaturaDS18B20C();
    if(isfinite(t)){String s=String(t,1)+" C - GPIO27";mensaje("DS18B20 DETECTADO",s.c_str());}
    else mensaje("DS18B20 GPIO27","NO DISPONIBLE / OFF");
  } else if(n==6) mensaje("R1:25 R2:26","R3:16 R4:17");
  else if(n==7) mensaje("MICRO SD",sdOK?"DETECTADA":"NO DISPONIBLE");
  else if(n==8) mensaje("WIFI",WiFi.status()==WL_CONNECTED?"CONECTADO":"DESCONECTADO");
  else if(n==9) {
    bool fallo=false;
    if(!lcdOK) fallo=true;
    if(!ina219OK) fallo=true;
    if(!ads1115OK) fallo=true;
    if(!sdOK) fallo=true;
    if(fallo) mensaje("DIAGNOSTICO","REVISAR MODULOS");
    else mensaje("DIAGNOSTICO","SISTEMAS OK");
  }
}

/* ================= 09_MENU_CONFIG_TECNICA.ino ================= */

/*
  CONFIGURACION TECNICA ANALOGICA.
  El factor divisor ACS debe corresponder a la relacion REAL del acondicionador
  instalado entre OUT del ACS712 y A0 del ADS1115.
*/
void menuConfigTecnica() {
  const char* const op[] = {
    "FACTOR DIVISOR ACS",
    "FILTRO CORRIENTE",
    "MUESTRAS ACS712", "MUESTRAS ZMPT",
    "VELOCIDAD ADS1115",
    "AJUSTE ZMPT",
    "LECTURA LM35 A2",
    "LECTURA DS18B20 GPIO27",
    "GUARDAR",
    "VOLVER"
  };
  while(true) {
    int n=menuLista("CONFIG. TECNICA",op,10);
    if(n==9) return;
    if(n==0) {
      mensaje("FACTOR DIVISOR ACS","USE RELACION REAL");
      acsFactorDivisor=editarDecimal("FACTOR DIVISOR",acsFactorDivisor,0.01f,20.0f,"x");
      // Solo se habilita la conversion ACS tras la confirmacion explicita
      // del valor del divisor por parte del usuario en esta pantalla.
      if(acsFactorDivisor<=1.0f) {
        acsDivisorValidado=false;
        guardarConfigAnalogica();
        mensaje("FACTOR NO VALIDO","DEBE SER MAYOR A 1");
      } else {
        acsDivisorValidado=true;
        guardarConfigAnalogica();
        mensaje("DIVISOR ACS","VALOR GUARDADO");
      }
    } else if(n==1) {
      acsFiltroAlpha=editarDecimal("FILTRO ALPHA",acsFiltroAlpha,0.05f,1.0f,"");
      guardarConfigAnalogica();
      mensaje("FILTRO","GUARDADO");
    } else if(n==2) {
      acsMuestras=(uint16_t)editarDecimal("MUESTRAS ACS",(float)acsMuestras,1.0f,1000.0f,"");
      if(acsMuestras<16) acsMuestras=16;
      guardarConfigAnalogica();
      mensaje("MUESTRAS ACS","GUARDADAS");
    } else if(n==3) {
      zmptMuestras=(uint16_t)editarDecimal("MUESTRAS ZMPT",(float)zmptMuestras,1.0f,1000.0f,"");
      if(zmptMuestras<16) zmptMuestras=16;
      guardarConfigAnalogica();
      mensaje("MUESTRAS ZMPT","GUARDADAS");
    } else if(n==4) {
      const char* const tasas[]={"128 SPS","250 SPS","475 SPS","860 SPS"};
      int t=menuLista("ADS1115 SPS",tasas,4);
      if(t>=0 && t<=3) {
        const uint16_t valores[]={128,250,475,860};
        adsSPS=valores[t];
        if(ads1115OK) aplicarVelocidadADS();
        guardarConfigAnalogica();
        mensaje("VELOCIDAD ADS1115","GUARDADA");
      }
    } else if(n==5) {
      zmptAjusteFactor=editarDecimal("AJUSTE ZMPT",zmptAjusteFactor,0.001f,10.0f,"x");
      guardarConfigAnalogica();
      mensaje("AJUSTE ZMPT","GUARDADO");
    } else if(n==6) {
      lm35Habilitado = !lm35Habilitado;
      guardarConfigAnalogica();
      mensaje("LECTURA LM35 A2",lm35Habilitado?"HABILITADA":"DESHABILITADA");
    } else if(n==7) {
      ds18b20Habilitado = !ds18b20Habilitado;
      guardarConfigAnalogica();
      mensaje("DS18B20 GPIO27",ds18b20Habilitado?"HABILITADO":"DESHABILITADO");
    } else if(n==8) {
      guardarConfigAnalogica();
      mensaje("CONFIG. TECNICA","CAMBIOS GUARDADOS");
    }
  }
}


/* ================= 10_MENU_MEMORIA_SD.ino ================= */

// SISTEMA Y MEMORIA SD: estado, listado, descarga web, borrado y respaldo de CSV.
static String memoriaEnKB(uint32_t bytes) { return String(bytes/1024)+" KB"; }
static String memoriaEnMB(uint32_t bytes) { return String(bytes/(1024UL*1024UL))+" MB"; }

static void mostrarPaginaMemoriaESP32(byte pagina) {
  if(!lcdOK) {
    Serial.printf("RAM libre:%u RAM minima:%u FLASH:%u PROGRAMA:%u LIBRE:%u PSRAM:%u SD:%s\n",
      ESP.getFreeHeap(),ESP.getMinFreeHeap(),ESP.getFlashChipSize(),ESP.getSketchSize(),
      ESP.getFreeSketchSpace(),ESP.getPsramSize(),sdOK?"OK":"NO");
    return;
  }
  lcd->clear();
  escribirLinea(0,"MEMORIA DEL ESP32");
  if(pagina==0) {
    escribirLinea(1,"RAM LIBRE: "+memoriaEnKB(ESP.getFreeHeap()));
    escribirLinea(2,"RAM MINIMA: "+memoriaEnKB(ESP.getMinFreeHeap()));
    escribirLinea(3,"SW: SIGUIENTE");
  } else if(pagina==1) {
    escribirLinea(1,"FLASH: "+memoriaEnMB(ESP.getFlashChipSize()));
    escribirLinea(2,"PROGRAMA: "+memoriaEnKB(ESP.getSketchSize()));
    escribirLinea(3,"LIBRE OTA: "+memoriaEnKB(ESP.getFreeSketchSpace()));
  } else {
    uint32_t psram=ESP.getPsramSize();
    escribirLinea(1,psram?"PSRAM: "+memoriaEnKB(psram):"PSRAM: NO DISP.");
    escribirLinea(2,sdOK?"MICRO SD: DETECTADA":"MICRO SD: NO DISP.");
    escribirLinea(3,"SW: VOLVER");
  }
  while(digitalRead(PIN_SW)==LOW) delay(10);
  while(true) {
    atenderServidorWeb();
    if(digitalRead(PIN_SW)==LOW) {
      delay(160); while(digitalRead(PIN_SW)==LOW) delay(10);
      if(pagina>=2) return;
      mostrarPaginaMemoriaESP32(pagina+1); return;
    }
    delay(10);
  }
}

static String rutaCarpetaRegistro(byte modo) {
  const char* const rutas[]={"/REGISTROS/AUTOMATICO","/REGISTROS/MANUAL","/REGISTROS/CICLICO","/REGISTROS/DIRECTO"};
  return modo<4?String(rutas[modo]):String("");
}

static void administrarCarpetaSD(byte modo) {
  if(!sdOK){mensaje("MICRO SD","NO DISPONIBLE");return;}
  String carpeta=rutaCarpetaRegistro(modo);
  String nombres[20]; const char* opciones[21]; byte cantidad=0;
  File dir=SD.open(carpeta.c_str());
  if(dir && dir.isDirectory()) {
    File f=dir.openNextFile();
    while(f && cantidad<20) {
      if(!f.isDirectory()) {
        String nombre=String(f.name()); int p=nombre.lastIndexOf('/');
        if(p>=0) nombre=nombre.substring(p+1);
        if(nombre.endsWith(".csv")) nombres[cantidad++]=nombre;
      }
      f.close(); f=dir.openNextFile();
    }
    dir.close();
  }
  if(cantidad==0){mensaje("SIN REGISTROS","CARPETA VACIA");return;}
  for(byte i=0;i<cantidad;i++) opciones[i]=nombres[i].c_str();
  opciones[cantidad]="VOLVER";
  int n=menuLista("ARCHIVOS CSV",opciones,cantidad+1);
  if(n<0 || n>=cantidad) return;
  String ruta=carpeta+"/"+nombres[n];
  File f=SD.open(ruta.c_str(),FILE_READ);
  uint32_t bytes=f?f.size():0; if(f)f.close();
  String info=nombres[n]+" "+String(bytes)+" B";
  const char* const acciones[]={"ELIMINAR","VOLVER"};
  mensaje("ARCHIVO SELECCION",info.c_str());
  int a=menuLista("ADMINISTRAR ARCHIVO",acciones,2);
  if(a==0) {
    const char* const confirma[]={"CONFIRMAR BORRADO","CANCELAR"};
    if(menuLista("BORRAR ARCHIVO?",confirma,2)==0) {
      if(SD.remove(ruta.c_str())) mensaje("ARCHIVO","ELIMINADO");
      else mensaje("ERROR","NO SE PUDO BORRAR");
    }
  }
}

static bool copiarArchivoSD(const String& origen,const String& destino) {
  File in=SD.open(origen.c_str(),FILE_READ);
  if(!in)return false;
  File out=SD.open(destino.c_str(),FILE_WRITE);
  if(!out){in.close();return false;}
  uint8_t buffer[512]; bool ok=true;
  while(in.available()) {
    size_t n=in.read(buffer,sizeof(buffer));
    if(n==0)break;
    if(out.write(buffer,n)!=n){ok=false;break;}
    atenderServidorWeb();
  }
  out.flush();out.close();in.close();
  return ok;
}

static void crearCopiaSeguridadSD() {
  if(!sdOK){mensaje("MICRO SD","NO DISPONIBLE");return;}
  if(!SD.exists("/RESPALDO")) SD.mkdir("/RESPALDO");
  const char* const carpetas[]={"/REGISTROS/AUTOMATICO","/REGISTROS/MANUAL","/REGISTROS/CICLICO","/REGISTROS/DIRECTO"};
  uint16_t copiados=0, errores=0;
  String destinoBase="/RESPALDO/COPIA_"+String(millis());
  SD.mkdir(destinoBase.c_str());
  for(byte i=0;i<4;i++) {
    File dir=SD.open(carpetas[i]);
    if(!dir || !dir.isDirectory()){if(dir)dir.close();continue;}
    String sub=destinoBase+"/"+String(i);
    SD.mkdir(sub.c_str());
    File f=dir.openNextFile();
    while(f) {
      if(!f.isDirectory()) {
        String nombre=String(f.name());int p=nombre.lastIndexOf('/');
        if(p>=0)nombre=nombre.substring(p+1);
        if(nombre.endsWith(".csv")) {
          String origen=String(carpetas[i])+"/"+nombre;
          if(copiarArchivoSD(origen,sub+"/"+nombre))copiados++;else errores++;
        }
      }
      f.close();f=dir.openNextFile();
    }
    dir.close();
  }
  String resumen="OK:"+String(copiados)+" ERR:"+String(errores);
  mensaje("COPIA DE SEGURIDAD",resumen.c_str());
}

void menuMemoria() {
  const char* const op[]={"ESTADO SD","MEMORIA ESP32","REGISTROS AUTO","REGISTROS MANUAL","REGISTROS CICLICO","REGISTROS DIRECTO","COPIA DE SEGURIDAD","VOLVER"};
  int n=menuLista("SISTEMA Y MEMORIA",op,8);
  if(n==0) {
    if(!sdOK) mensaje("MICRO SD","NO DISPONIBLE");
    else {uint64_t total=SD.totalBytes(),usado=SD.usedBytes();String s=memoriaEnMB((uint32_t)usado)+"/"+memoriaEnMB((uint32_t)total);mensaje("MICRO SD OK",s.c_str());}
  } else if(n==1) mostrarPaginaMemoriaESP32(0);
  else if(n>=2 && n<=5) administrarCarpetaSD((byte)(n-2));
  else if(n==6) crearCopiaSeguridadSD();
}


/* ================= 11_MENU_RESTAURAR.ino ================= */

#include <Preferences.h>

// Restauracion de parametros guardados en NVS.
// La confirmacion evita borrar valores por una pulsacion accidental.
static bool confirmarRestauracion(const char* texto) {
  const char* const op[]={"CONFIRMAR","CANCELAR"};
  int n=menuLista(texto,op,2);
  return n==0;
}

static void restaurarNamespace(const char* espacio) {
  Preferences p;
  if (p.begin(espacio,false)) {
    p.clear();
    p.end();
  }
}

void menuRestaurar() {
  const char* const op[]={"CONFIG. ORIGINAL","CALIBRACIONES","TODO","VOLVER"};
  int n=menuLista("RESTAURAR AJUSTES",op,4);
  if (n==3) return;

  if (n==0) {
    if (!confirmarRestauracion("RESTAURAR CONFIG?")) return;
    restaurarNamespace("probador");
    mensaje("CONFIGURACION", "VALORES ORIGINALES");
  } else if (n==1) {
    if (!confirmarRestauracion("BORRAR CALIBRAC?")) return;
    restaurarNamespace("analogv4");
    mensaje("CALIBRACIONES", "RESTAURADAS");
  } else if (n==2) {
    if (!confirmarRestauracion("RESTAURAR TODO?")) return;
    restaurarNamespace("probador");
    restaurarNamespace("analogv4");
    // La red Wi-Fi se conserva para no perder el acceso al panel.
    mensaje("RESTAURACION", "COMPLETADA");
  }
  ESP.restart();
}


/* ================= 12_MENU_INFO.ino ================= */

void menuInfo() {
  const char* const op[]={"VERSION FIRMWARE","ESTADO DEL SISTEMA","INFORMACION TECNICA","VOLVER"};
  int n=menuLista("INFO",op,4);
  if(n==0) mensaje("PROBADOR AC/DC","VERSION V4 UNIFICADO");
  else if(n==1) {
    String s1=String("INA219:")+(ina219OK?"OK":"NO DISP.");
    String s2=String("A2 LM35:")+(lm35Habilitado?"ON":"OFF")+String(" DS27:")+(ds18b20Habilitado?"ON":"OFF");
    mensaje(s1.c_str(),s2.c_str());
  } else if(n==2) {
    mensaje("A0 ACS A1 ZMPT","A2 LM35 / DS18 GPIO27");
  }
}


/* ================= 13_SERVIDOR_WEB.ino ================= */

/*
  PROBADOR AC/DC V4.0.1 - MODULO 13
  SERVIDOR WEB LIVIANO - DOS PAGINAS
  1) MONITOR: tipo, modo, tension, corriente y temperatura.
  2) REGISTROS: carpetas por modo, descarga y borrado.
  Solo visualizacion/administracion de archivos. No controla ensayos ni reles.
*/

#include <WebServer.h>

static WebServer servidorWeb(80);

static bool servidorWebIniciado = false;
static bool otaActualizacionEnCurso = false;
static bool otaActualizacionCorrecta = false;
static String otaMensajeError = "";

static const char paginaActualizar[] PROGMEM = R"rawliteral(
<!doctype html><html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Actualizar PROBADOR AC/DC V5</title>
<style>body{font:16px Arial;background:#101820;color:#e7edf2;margin:0;padding:20px}
main{max-width:520px;margin:25px auto;background:#172633;padding:20px;border-radius:10px}
input,button{width:100%;padding:12px;margin:10px 0;box-sizing:border-box}
button{background:#087f8c;color:white;border:0;border-radius:6px;font-weight:bold}
small{color:#b8c7d0}</style></head><body><main>
<h2>ACTUALIZAR FIRMWARE V5</h2>
<p>Seleccioná el archivo .bin compilado para ESP32.</p>
<form method="POST" action="/update" enctype="multipart/form-data">
<input type="file" name="firmware" accept=".bin" required>
<button type="submit">INSTALAR ACTUALIZACION</button></form>
<small>No desconectes la alimentación durante la actualización. El equipo se reiniciará al terminar.
Si falla, el firmware actual debería permanecer disponible. No actualices durante un ensayo.</small>
<p><a href="/" style="color:#56d7e8">Volver al monitor</a></p></main></body></html>
)rawliteral";

static void webPaginaActualizar() {
  servidorWeb.send_P(200, "text/html; charset=utf-8", paginaActualizar);
}

static void webActualizarFirmware() {
  HTTPUpload& upload = servidorWeb.upload();
  if (upload.status == UPLOAD_FILE_START) {
    otaActualizacionEnCurso = true;
    otaActualizacionCorrecta = false;
    otaMensajeError = "";
    if (modoActualWeb != "SIN ENSAYO") {
      otaMensajeError = "ACTUALIZACION BLOQUEADA: HAY UN ENSAYO ACTIVO";
      otaActualizacionEnCurso = false;
      return;
    }
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      otaMensajeError = "NO HAY ESPACIO OTA O ERROR AL INICIAR";
      otaActualizacionEnCurso = false;
      Update.printError(Serial);
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (otaActualizacionEnCurso) {
      size_t escritos = Update.write(upload.buf, upload.currentSize);
      if (escritos != upload.currentSize) {
        otaMensajeError = "ERROR ESCRIBIENDO FIRMWARE";
        otaActualizacionEnCurso = false;
        Update.printError(Serial);
      }
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (otaActualizacionEnCurso) {
      if (Update.end(true)) {
        otaActualizacionCorrecta = true;
      } else {
        otaMensajeError = "ERROR AL FINALIZAR OTA";
        Update.printError(Serial);
      }
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    otaActualizacionEnCurso = false;
    otaMensajeError = "ACTUALIZACION CANCELADA";
  }
}

static void webResultadoActualizacion() {
  if (otaActualizacionCorrecta) {
    servidorWeb.send(200, "text/html; charset=utf-8",
      "<html><meta charset='utf-8'><body><h2>Actualizacion correcta</h2><p>El ESP32 se reiniciara.</p></body></html>");
    delay(1200);
    ESP.restart();
  } else {
    String msg = otaMensajeError.length() ? otaMensajeError : "No se pudo actualizar.";
    servidorWeb.send(500, "text/plain; charset=utf-8", msg);
  }
}


extern String modoActualWeb;

static const char paginaWeb[] PROGMEM = R"rawliteral(
<!doctype html><html lang="es"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#101820"><title>PROBADOR AC/DC V4.0.1</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#101820;color:#e7edf2;font:15px Arial,sans-serif}
header{padding:17px;text-align:center;background:#172633;color:#56d7e8;font-weight:bold;font-size:21px}
nav{display:flex;gap:8px;padding:12px;max-width:900px;margin:auto}
button,.btn{border:1px solid #34505e;background:#1b2b37;color:#e7edf2;padding:11px 14px;border-radius:7px;cursor:pointer}
button.sel{background:#087f8c;border-color:#16b8c5}main{max-width:900px;margin:auto;padding:0 12px 20px}
.panel{background:#172633;border:1px solid #2b414e;border-radius:9px;padding:15px;margin-bottom:12px}
.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.metric{background:#101c25;border-radius:7px;padding:15px;min-width:0}
small,.muted{color:#9db0bc}.value{font-size:clamp(25px,6vw,39px);font-weight:bold;margin-top:8px;overflow-wrap:anywhere}
.unit{font-size:15px;color:#9db0bc}.cyan{color:#56d7e8}.green{color:#68e0a3}
.folder{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:13px;background:#101c25;border-radius:7px;margin:8px 0;cursor:pointer}
.file{display:flex;justify-content:space-between;align-items:center;gap:8px;border-top:1px solid #2b414e;padding:12px 2px;flex-wrap:wrap}
.file button{padding:8px 10px}.danger{border-color:#9d4545;color:#ffaaaa}.hidden{display:none}
#lista{margin-top:12px}.actions{display:flex;gap:7px;flex-wrap:wrap}.empty{padding:18px;text-align:center;color:#9db0bc}
@media(max-width:430px){nav button{flex:1;padding:10px 6px}.grid{gap:7px}.panel{padding:11px}.metric{padding:11px}}
</style></head><body>
<header>PROBADOR AC/DC V4.0.1</header>
<nav><button id="btnMonitor" class="sel" onclick="pagina('monitor')">MONITOR</button><button id="btnRegistros" onclick="pagina('registros')">REGISTROS</button></nav>
<main>
<section id="monitor">
 <div class="panel"><small>TIPO DE ENSAYO</small><div class="value cyan" id="tipo">--</div><small>MODO</small><div class="value" id="modo">--</div></div>
 <div class="grid">
  <div class="panel metric"><small>TENSIÓN</small><div class="value green" id="tension">--</div><span class="unit">V</span></div>
  <div class="panel metric"><small>CORRIENTE</small><div class="value cyan" id="corriente">NO DISP.</div><span class="unit">A</span></div>
  <div class="panel metric"><small>TEMPERATURA</small><div class="value" id="temperatura">NO DISP.</div><span class="unit">°C</span></div>
 </div>
 <p class="muted" id="actualizacion">Esperando mediciones...</p>
</section>
<section id="registros" class="hidden">
 <div class="panel"><b>REGISTROS DE ENSAYOS</b><p class="muted">Cada ensayo se guarda en un CSV independiente.</p>
  <div id="sdNoDisponible" class="empty hidden">MICROSD: NO DISPONIBLE</div>
  <div id="carpetas">
   <div class="folder" onclick="abrirCarpeta('AUTOMATICO')">📁 AUTOMÁTICO <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('MANUAL')">📁 MANUAL <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('CICLICO')">📁 CÍCLICO <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('DIRECTO')">📁 DIRECTO <span>›</span></div>
  </div>
  <div id="contenidoCarpeta" class="hidden">
   <div class="actions"><button onclick="volverCarpetas()">← CARPETAS</button><button class="danger" onclick="borrarTodos()">BORRAR CARPETA</button></div>
   <h3 id="tituloCarpeta"></h3><div id="lista"></div>
  </div>
 </div>
</section>
</main>
<script>
let carpetaActual='';
function pagina(p){document.getElementById('monitor').classList.toggle('hidden',p!=='monitor');document.getElementById('registros').classList.toggle('hidden',p!=='registros');document.getElementById('btnMonitor').classList.toggle('sel',p==='monitor');document.getElementById('btnRegistros').classList.toggle('sel',p==='registros');if(p==='registros')verificarSD();}
async function verificarSD(){try{let r=await fetch('/api/sd',{cache:'no-store'});let d=await r.json();let ok=!!d.disponible;document.getElementById('sdNoDisponible').classList.toggle('hidden',ok);document.getElementById('carpetas').classList.toggle('hidden',!ok);document.getElementById('contenidoCarpeta').classList.add('hidden');}catch(e){document.getElementById('sdNoDisponible').classList.remove('hidden');document.getElementById('carpetas').classList.add('hidden');}}
async function actualizar(){try{let r=await fetch('/api/estado',{cache:'no-store'});if(!r.ok)throw 0;let d=await r.json();document.getElementById('tipo').textContent=d.tipo||'--';document.getElementById('modo').textContent=d.modo||'SIN ENSAYO';document.getElementById('tension').textContent=d.tension===null?'NO DISP.':Number(d.tension).toFixed(2);document.getElementById('corriente').textContent=d.corriente===null?'NO DISP.':Number(d.corriente).toFixed(3);document.getElementById('temperatura').textContent=d.temperatura===null?'NO DISP.':Number(d.temperatura).toFixed(1);document.getElementById('actualizacion').textContent='Actualización en tiempo real';}catch(e){document.getElementById('actualizacion').textContent='Sin comunicación con el ESP32';}}
async function abrirCarpeta(m){carpetaActual=m;document.getElementById('carpetas').classList.add('hidden');document.getElementById('contenidoCarpeta').classList.remove('hidden');document.getElementById('tituloCarpeta').textContent=m;await cargarLista()}
function volverCarpetas(){document.getElementById('carpetas').classList.remove('hidden');document.getElementById('contenidoCarpeta').classList.add('hidden')}
async function cargarLista(){let box=document.getElementById('lista');box.innerHTML='Cargando...';try{let r=await fetch('/api/registros?modo='+encodeURIComponent(carpetaActual));let d=await r.json();if(!d.archivos||!d.archivos.length){box.innerHTML='<div class="empty">No hay registros guardados</div>';return}box.innerHTML='';d.archivos.forEach(n=>{let row=document.createElement('div');row.className='file';let name=document.createElement('span');name.textContent=n.nombre+' ('+n.bytes+' bytes)';let actions=document.createElement('div');actions.className='actions';let dl=document.createElement('button');dl.textContent='DESCARGAR';dl.onclick=()=>location.href='/descargar?modo='+encodeURIComponent(carpetaActual)+'&archivo='+encodeURIComponent(n.nombre);let del=document.createElement('button');del.textContent='BORRAR';del.className='danger';del.onclick=()=>borrarArchivo(n.nombre);actions.append(dl,del);row.append(name,actions);box.append(row)})}catch(e){box.textContent='Error leyendo la microSD'}}
async function borrarArchivo(n){if(!confirm('¿Borrar '+n+'?'))return;let r=await fetch('/api/borrar?modo='+encodeURIComponent(carpetaActual)+'&archivo='+encodeURIComponent(n),{method:'POST'});if(r.ok)cargarLista();else alert('No se pudo borrar el archivo')}

async function borrarTodos(){if(!confirm('¿Borrar TODOS los registros de '+carpetaActual+'? Esta acción no se puede deshacer.'))return;let r=await fetch('/api/borrar-todos?modo='+encodeURIComponent(carpetaActual),{method:'POST'});if(r.ok)cargarLista();else alert('No se pudo borrar la carpeta')}
actualizar();setInterval(actualizar,1000);
</script></body></html>
)rawliteral";

static String webEscaparJSON(const String& s) {
  String o; o.reserve(s.length()+8);
  for (size_t i=0;i<s.length();i++) {
    char c=s[i];
    if(c=='"'||c=='\\'){o+='\\';o+=c;}
    else if(c=='\n')o+="\\n";
    else if(c=='\r')o+="\\r";
    else if((uint8_t)c>=0x20)o+=c;
  }
  return o;
}

static String webCarpeta(const String& modo) {
  if(modo=="AUTOMATICO") return "/REGISTROS/AUTOMATICO";
  if(modo=="MANUAL") return "/REGISTROS/MANUAL";
  if(modo=="CICLICO") return "/REGISTROS/CICLICO";
  if(modo=="DIRECTO") return "/REGISTROS/DIRECTO";
  return "";
}

static bool webNombreValido(const String& n) {
  return n.startsWith("ENSAYO_") && n.endsWith(".csv") &&
         n.indexOf('/')<0 && n.indexOf('\\')<0 && n.indexOf("..")<0;
}

static void webEnviarEstado() {
  float v = NAN;
  if (tipoMedicion == "DC" && ina219OK) v = leerTensionDC();
  else if (tipoMedicion == "AC" && ads1115OK) v = leerTensionAC();
  float a = leerCorrienteACS_A();
  float t = leerTemperaturaC();
  String j="{\"tipo\":\""+webEscaparJSON(tipoMedicion)+"\",";
  j+="\"modo\":\""+webEscaparJSON(modoActualWeb)+"\",";
  j+="\"tension\":";
  if(isfinite(v)) j+=String(v,3); else j+="null";
  j+=",\"corriente\":";
  if(isfinite(a)) j+=String(a,4); else j+="null";
  j+=",\"temperatura\":";
  if(isfinite(t)) j+=String(t,2); else j+="null";
  j+="}";
  servidorWeb.send(200,"application/json; charset=utf-8",j);
}

static void webListarRegistros() {
  if (!sdOK) { servidorWeb.send(200,"application/json","{\"disponible\":false,\"archivos\":[]}"); return; }
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  if(carpeta.length()==0){servidorWeb.send(400,"application/json","{\"error\":\"modo invalido\"}");return;}
  String j="{\"archivos\":[";
  File dir=SD.open(carpeta.c_str());
  bool primero=true;
  if(dir && dir.isDirectory()){
    File f=dir.openNextFile();
    while(f){
      if(!f.isDirectory()){
        String nombre=String(f.name());
        int p=nombre.lastIndexOf('/');if(p>=0)nombre=nombre.substring(p+1);
        if(webNombreValido(nombre)){
          if(!primero)j+=",";
          j+="{\"nombre\":\""+webEscaparJSON(nombre)+"\",\"bytes\":"+String((unsigned long)f.size())+"}";
          primero=false;
        }
      }
      f.close();f=dir.openNextFile();
    }
    dir.close();
  }
  j+="]}";
  servidorWeb.send(200,"application/json; charset=utf-8",j);
}

static void webDescargar() {
  if (!sdOK) { servidorWeb.send(503,"text/plain","MICROSD NO DISPONIBLE"); return; }
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  String nombre=servidorWeb.arg("archivo");
  if(carpeta.length()==0||!webNombreValido(nombre)){servidorWeb.send(400,"text/plain","Solicitud invalida");return;}
  String ruta=carpeta+"/"+nombre;
  if(!SD.exists(ruta.c_str())){servidorWeb.send(404,"text/plain","Archivo no encontrado");return;}
  File f=SD.open(ruta.c_str(),FILE_READ);
  if(!f){servidorWeb.send(500,"text/plain","No se pudo abrir");return;}
  servidorWeb.sendHeader("Content-Disposition","attachment; filename="+nombre);
  servidorWeb.streamFile(f,"text/csv");
  f.close();
}

static void webBorrarArchivo() {
  if (!sdOK) { servidorWeb.send(503,"text/plain","MICROSD NO DISPONIBLE"); return; }
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  String nombre=servidorWeb.arg("archivo");
  if(carpeta.length()==0||!webNombreValido(nombre)){servidorWeb.send(400,"text/plain","Solicitud invalida");return;}
  String ruta=carpeta+"/"+nombre;
  if(!SD.exists(ruta.c_str())||!SD.remove(ruta.c_str())){servidorWeb.send(404,"text/plain","No se pudo borrar");return;}
  servidorWeb.send(200,"text/plain","OK");
}

static void webBorrarTodos() {
  if (!sdOK) { servidorWeb.send(503,"text/plain","MICROSD NO DISPONIBLE"); return; }
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  if(carpeta.length()==0){servidorWeb.send(400,"text/plain","Modo invalido");return;}
  File dir=SD.open(carpeta.c_str());
  if(dir&&dir.isDirectory()){
    File f=dir.openNextFile();
    while(f){
      String nombre=String(f.name());int p=nombre.lastIndexOf('/');if(p>=0)nombre=nombre.substring(p+1);
      f.close();
      if(webNombreValido(nombre))SD.remove((carpeta+"/"+nombre).c_str());
      f=dir.openNextFile();
    }
    dir.close();
  }
  servidorWeb.send(200,"text/plain","OK");
}

void iniciarServidorWeb() {
  servidorWeb.on("/",HTTP_GET,[](){servidorWeb.send_P(200,"text/html; charset=utf-8",paginaWeb);});
  servidorWeb.on("/actualizar", HTTP_GET, webPaginaActualizar);
  servidorWeb.on("/update", HTTP_POST, webResultadoActualizacion, webActualizarFirmware);
  servidorWeb.on("/api/estado",HTTP_GET,webEnviarEstado);
  servidorWeb.on("/api/sd",HTTP_GET,[](){servidorWeb.send(200,"application/json",sdOK ? "{\"disponible\":true}" : "{\"disponible\":false}");});
  servidorWeb.on("/api/registros",HTTP_GET,webListarRegistros);
  servidorWeb.on("/descargar",HTTP_GET,webDescargar);
  servidorWeb.on("/api/borrar",HTTP_POST,webBorrarArchivo);
  servidorWeb.on("/api/borrar-todos",HTTP_POST,webBorrarTodos);
  servidorWeb.onNotFound([](){servidorWeb.send(404,"text/plain","No encontrado");});
  servidorWeb.begin();servidorWebIniciado=true;
  Serial.println("SERVIDOR WEB LIVIANO INICIADO");
  if(WiFi.status()==WL_CONNECTED){Serial.print("PANEL WEB: http://");Serial.println(WiFi.localIP());}
}

void atenderServidorWeb() {
  if(servidorWebIniciado)servidorWeb.handleClient();
}


/* ================= 14_MODULO_ZMPT_ADS1115.ino ================= */

/*
  MODULO 14 - ADS1115: ACS712 + ZMPT101B UNICO DE RANGO BAJO
  ESP32 DevKit V1. Bus I2C compartido, ADS1115 0x48.
  A0 = ACS712 acondicionado/dividido. A1 = ZMPT101B bajo.
  INA219 queda exclusivamente para tension DC (modulo principal).
  A2 = LM35 opcional. GPIO27 = DS18B20. Ambos sensores se habilitan desde CONFIG. TECNICA.
*/
#include <Adafruit_ADS1X15.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>
#include <math.h>

static Adafruit_ADS1115 ads1115;
static Preferences prefsAnalog;
static const byte PIN_DS18B20 = 27;
static OneWire busTemperatura(PIN_DS18B20);
static DallasTemperature sensorDS18B20(&busTemperatura);
static bool ds18b20Inicializado = false;
static bool conversionDS18Pendiente = false;
static uint32_t inicioConversionDS18 = 0;
static uint32_t ultimaLecturaDS18 = 0;
static float ultimaTemperaturaDS18 = NAN;

static const byte ADS_ADDR = 0x48;
static const byte ACS_CHANNEL = 0;   // A0
static const byte ZMPT_CHANNEL = 1;  // A1
static const byte LM35_CHANNEL = 2;   // A2
static const uint16_t ACS_MUESTRAS_DEF = 112;
static const uint16_t ZMPT_MUESTRAS_DEF = 430;
static const float ACS_SENS_DC_DEF = 0.068f; // V/A experimental, OUT del sensor.
static const float ACS_SENS_AC_DEF = 0.064f; // V/A provisional.
static const float ZMPT_MIN_EXPERIMENTAL = 2.6f;
static const float ZMPT_MAX_EXPERIMENTAL = 57.1f;

struct PuntoZmpt { float voltios; float factor; };
static const PuntoZmpt tablaZmpt[] = {
  {2.6f,63.0f},{5.2f,75.0f},{6.4f,73.0f},{12.4f,79.0f},
  {18.9f,80.0f},{25.4f,81.0f},{29.8f,81.0f},{36.0f,81.0f},
  {48.4f,82.0f},{57.1f,82.0f}
};

static float acsCeroAdc_V = 0.0f;
static float acsRuidoAdc_V = 0.0f;
float acsSensDC_VA = ACS_SENS_DC_DEF;
float acsSensAC_VA = ACS_SENS_AC_DEF;
float acsFactorDivisor = 1.0f; // Debe ajustarse a la relacion real del divisor.
float acsFiltroAlpha = 0.35f;
static float acsCorrienteDCFiltrada = NAN;
static float acsCorrienteACFiltrada = NAN;
float zmptAjusteFactor = 1.0f;
float tensionDCFactor = 1.0f;
float tensionDCOffset = 0.0f;
uint16_t acsMuestras = ACS_MUESTRAS_DEF;
uint16_t zmptMuestras = ZMPT_MUESTRAS_DEF;
uint16_t adsSPS = 860;
bool acsCeroValido = false;
bool acsDivisorValidado = false;
static float acsMediaActual_V = NAN;
static float acsRmsActual_V = NAN;
static float zmptRmsActual_V = NAN;
static float zmptTensionActual_V = NAN;
static float zmptFactorActual = NAN;
extern bool lm35OK;
extern bool ds18b20OK;
extern bool temperaturaOK;
bool lm35Habilitado = true;
bool ds18b20Habilitado = false;

void aplicarVelocidadADS() {
  switch (adsSPS) {
    case 128: ads1115.setDataRate(RATE_ADS1115_128SPS); break;
    case 250: ads1115.setDataRate(RATE_ADS1115_250SPS); break;
    case 475: ads1115.setDataRate(RATE_ADS1115_475SPS); break;
    default: adsSPS=860; ads1115.setDataRate(RATE_ADS1115_860SPS); break;
  }
}

static void cargarConfigAnalogica() {
  prefsAnalog.begin("analogv4", true);
  acsCeroAdc_V = prefsAnalog.getFloat("acero", 0.0f);
  acsRuidoAdc_V = prefsAnalog.getFloat("aruid", 0.0f);
  acsSensDC_VA = prefsAnalog.getFloat("asdc", ACS_SENS_DC_DEF);
  acsSensAC_VA = prefsAnalog.getFloat("asac", ACS_SENS_AC_DEF);
  acsFactorDivisor = prefsAnalog.getFloat("adiv", 1.0f);
  acsFiltroAlpha = prefsAnalog.getFloat("afilt", 0.35f);
  acsMuestras = prefsAnalog.getUShort("amues", ACS_MUESTRAS_DEF);
  zmptMuestras = prefsAnalog.getUShort("zmues", ZMPT_MUESTRAS_DEF);
  adsSPS = prefsAnalog.getUShort("asps", 860);
  zmptAjusteFactor = prefsAnalog.getFloat("zadj", 1.0f);
  tensionDCFactor = prefsAnalog.getFloat("vdfac", 1.0f);
  tensionDCOffset = prefsAnalog.getFloat("vdoff", 0.0f);
  acsCeroValido = prefsAnalog.getBool("azok", false);
  acsDivisorValidado = prefsAnalog.getBool("advok", false);
  lm35Habilitado = prefsAnalog.getBool("tLM35", true);
  ds18b20Habilitado = prefsAnalog.getBool("tDS18", false);
  prefsAnalog.end();

  if (!isfinite(acsSensDC_VA) || acsSensDC_VA < 0.001f || acsSensDC_VA > 1.0f) acsSensDC_VA=ACS_SENS_DC_DEF;
  if (!isfinite(acsSensAC_VA) || acsSensAC_VA < 0.001f || acsSensAC_VA > 1.0f) acsSensAC_VA=ACS_SENS_AC_DEF;
  if (!isfinite(acsFactorDivisor) || acsFactorDivisor < 1.0f || acsFactorDivisor > 20.0f) { acsFactorDivisor=1.0f; acsDivisorValidado=false; }
  if (!isfinite(acsFiltroAlpha) || acsFiltroAlpha < 0.05f || acsFiltroAlpha > 1.0f) acsFiltroAlpha=0.35f;
  if (acsMuestras < 16 || acsMuestras > 1000) acsMuestras=ACS_MUESTRAS_DEF;
  if (zmptMuestras < 16 || zmptMuestras > 1000) zmptMuestras=ZMPT_MUESTRAS_DEF;
  if (adsSPS!=128 && adsSPS!=250 && adsSPS!=475 && adsSPS!=860) adsSPS=860;
  if (!isfinite(zmptAjusteFactor) || zmptAjusteFactor<0.1f || zmptAjusteFactor>10.0f) zmptAjusteFactor=1.0f;
  if (!isfinite(tensionDCFactor) || tensionDCFactor<0.5f || tensionDCFactor>1.5f) tensionDCFactor=1.0f;
  if (!isfinite(tensionDCOffset) || fabsf(tensionDCOffset)>5.0f) tensionDCOffset=0.0f;
}

void guardarConfigAnalogica() {
  prefsAnalog.begin("analogv4", false);
  prefsAnalog.putFloat("acero",acsCeroAdc_V);
  prefsAnalog.putFloat("aruid",acsRuidoAdc_V);
  prefsAnalog.putFloat("asdc",acsSensDC_VA);
  prefsAnalog.putFloat("asac",acsSensAC_VA);
  prefsAnalog.putFloat("adiv",acsFactorDivisor);
  prefsAnalog.putFloat("afilt",acsFiltroAlpha);
   prefsAnalog.putUShort("amues",acsMuestras);
  prefsAnalog.putUShort("zmues",zmptMuestras);
  prefsAnalog.putUShort("asps",adsSPS);
  prefsAnalog.putFloat("zadj",zmptAjusteFactor);
  prefsAnalog.putFloat("vdfac",tensionDCFactor);
  prefsAnalog.putFloat("vdoff",tensionDCOffset);
  prefsAnalog.putBool("azok",acsCeroValido);
  prefsAnalog.putBool("advok",acsDivisorValidado);
  prefsAnalog.putBool("tLM35",lm35Habilitado);
  prefsAnalog.putBool("tDS18",ds18b20Habilitado);
  prefsAnalog.end();
}

void inicializarModuloZMPT() {
  cargarConfigAnalogica();
  ads1115OK = ads1115.begin(ADS_ADDR, &Wire);
  if (!ads1115OK) {
    Serial.println("ADS1115: NO DISPONIBLE EN 0x48");
    return;
  }
  ads1115.setGain(GAIN_ONE);
  aplicarVelocidadADS();
  Serial.println("ADS1115 OK: A0=ACS712 A1=ZMPT BAJO A2=LM35");
}


// LM35 conectado a ADS1115 A2. Se conserva la conversion original.
float leerTemperaturaLM35C() {
  if (!lm35Habilitado || !ads1115OK) {
    lm35OK = false;
    return NAN;
  }
  double sumaV = 0.0;
  const byte muestras = 8;
  for (byte i = 0; i < muestras; i++) {
    float v = ads1115.computeVolts(ads1115.readADC_SingleEnded(LM35_CHANNEL));
    if (!isfinite(v)) { lm35OK = false; return NAN; }
    sumaV += v;
    delay(2);
  }
  float tensionV = (float)(sumaV / muestras);
  if (tensionV < 0.02f || tensionV > 1.50f) { lm35OK = false; return NAN; }
  float temperaturaC = tensionV * 100.0f;
  if (!isfinite(temperaturaC) || temperaturaC < 2.0f || temperaturaC > 150.0f) {
    lm35OK = false; return NAN;
  }
  lm35OK = true;
  return temperaturaC;
}

// DS18B20 en GPIO27. Conversion asincronica a 10 bits para no bloquear
// el ciclo principal; se conserva la ultima lectura valida durante un maximo de 1 s.
void inicializarSensorTemperatura() {
  sensorDS18B20.begin();
  sensorDS18B20.setResolution(10);
  sensorDS18B20.setWaitForConversion(false);
  ds18b20Inicializado = (sensorDS18B20.getDeviceCount() > 0);
  ds18b20OK = false;
  ultimaTemperaturaDS18 = NAN;
  conversionDS18Pendiente = false;
  if (ds18b20Inicializado) {
    sensorDS18B20.requestTemperatures();
    conversionDS18Pendiente = true;
    inicioConversionDS18 = millis();
    Serial.println("DS18B20 DETECTADO EN GPIO27");
  } else {
    Serial.println("DS18B20 NO DETECTADO EN GPIO27");
  }
}

float leerTemperaturaDS18B20C() {
  if (!ds18b20Habilitado || !ds18b20Inicializado) {
    ds18b20OK = false;
    return NAN;
  }
  uint32_t ahora = millis();
  if (conversionDS18Pendiente &&
      (uint32_t)(ahora - inicioConversionDS18) >= 200UL) {
    float t = sensorDS18B20.getTempCByIndex(0);
    conversionDS18Pendiente = false;
    if (t == DEVICE_DISCONNECTED_C || !isfinite(t) || t < -20.0f || t > 125.0f) {
      ultimaTemperaturaDS18 = NAN;
      ds18b20OK = false;
    } else {
      ultimaTemperaturaDS18 = t;
      ultimaLecturaDS18 = ahora;
      ds18b20OK = true;
    }
  }
  if (!conversionDS18Pendiente) {
    sensorDS18B20.requestTemperatures();
    conversionDS18Pendiente = true;
    inicioConversionDS18 = ahora;
  }
  if (!isfinite(ultimaTemperaturaDS18) ||
      (uint32_t)(ahora - ultimaLecturaDS18) > 1000UL) {
    ds18b20OK = false;
    return NAN;
  }
  ds18b20OK = true;
  return ultimaTemperaturaDS18;
}

// Si ambos sensores estan habilitados y disponibles, se toma la temperatura
// mas alta para que la proteccion termica no ignore el punto mas caliente.
float leerTemperaturaC() {
  float tLM35 = leerTemperaturaLM35C();
  float tDS18 = leerTemperaturaDS18B20C();
  temperaturaOK = isfinite(tLM35) || isfinite(tDS18);
  if (isfinite(tLM35) && isfinite(tDS18)) return (tLM35 > tDS18) ? tLM35 : tDS18;
  if (isfinite(tLM35)) return tLM35;
  if (isfinite(tDS18)) return tDS18;
  return NAN;
}

static float leerADSV(uint8_t canal) {
  if (!ads1115OK || canal>3) return NAN;
  int16_t cuenta=ads1115.readADC_SingleEnded(canal);
  return ads1115.computeVolts(cuenta);
}

static bool adquirirMediaRMS(uint8_t canal, uint16_t cantidadMuestras, float &media, float &rmsAC) {
  if (!ads1115OK || canal>3 || cantidadMuestras<1) return false;
  double suma=0.0, suma2=0.0;
  for (uint16_t i=0;i<cantidadMuestras;i++) {
    float v=leerADSV(canal);
    if (!isfinite(v)) return false;
    suma+=v; suma2+=(double)v*(double)v;
    if ((i & 31)==0) atenderServidorWeb();
  }
  media=(float)(suma/cantidadMuestras);
  double var=suma2/cantidadMuestras-(double)media*media;
  if (var<0) var=0;
  rmsAC=sqrtf((float)var);
  return isfinite(media)&&isfinite(rmsAC);
}

// Ajuste compartido de cero ACS712 para DC y AC, disponible desde los cuatro modos.
// Se toman 100 lecturas; cada lectura es el promedio de 16 conversiones ADS1115.
// Total: 1.600 conversiones. El ruido se calcula sobre las conversiones individuales
// para que sea compatible con el RMS utilizado luego durante la medicion AC.
// Ejecutar solamente SIN corriente por el conductor primario.
bool calibrarCeroACS() {
  if (!ads1115OK) return false;

  const uint16_t LECTURAS_CERO = 100;
  const uint8_t CONVERSIONES_POR_LECTURA = 16;
  const uint32_t TOTAL_CONVERSIONES =
    (uint32_t)LECTURAS_CERO * CONVERSIONES_POR_LECTURA;

  double sumaPromedios = 0.0;
  double sumaCuadradosConversiones = 0.0;

  for (uint16_t lectura = 0; lectura < LECTURAS_CERO; lectura++) {
    double sumaLectura = 0.0;

    for (uint8_t conversion = 0; conversion < CONVERSIONES_POR_LECTURA; conversion++) {
      float v = leerADSV(ACS_CHANNEL);
      if (!isfinite(v)) return false;
      sumaLectura += v;
      sumaCuadradosConversiones += (double)v * (double)v;
    }

    float promedioLectura = (float)(sumaLectura / CONVERSIONES_POR_LECTURA);
    sumaPromedios += promedioLectura;

    if ((lectura % 10) == 0) atenderServidorWeb();
  }

  acsCeroAdc_V = (float)(sumaPromedios / LECTURAS_CERO);
  double varianza = sumaCuadradosConversiones / TOTAL_CONVERSIONES -
                    (double)acsCeroAdc_V * (double)acsCeroAdc_V;
  if (varianza < 0.0) varianza = 0.0;
  acsRuidoAdc_V = sqrtf((float)varianza);

  acsCeroValido = true;
  acsCorrienteDCFiltrada = 0.0f;
  acsCorrienteACFiltrada = 0.0f;
  guardarConfigAnalogica();
  return true;
}
// Calibración de escala usando un amperímetro externo como referencia.
// El usuario ingresa la corriente REAL aplicada; se calcula la sensibilidad del ACS712.
static bool calibrarCorrienteReferencia(bool esAC) {
  if (!ads1115OK || !acsCeroValido || !acsDivisorValidado) {
    mensaje("CALIBRACION ACS","REVISAR CERO/DIVISOR");
    return false;
  }

  float referencia = editarDecimal(esAC ? "CORRIENTE REAL AC" : "CORRIENTE REAL DC",
                                   0.500f, 0.001f, 30.0f, "A");
  if (!isfinite(referencia) || referencia < 0.01f) {
    mensaje("VALOR INVALIDO","CALIBRACION CANCELADA");
    return false;
  }

  float media=NAN, rms=NAN;
  if (!adquirirMediaRMS(ACS_CHANNEL, acsMuestras, media, rms)) {
    mensaje("ACS712","ERROR DE LECTURA");
    return false;
  }

  float sensibilidad=NAN;
  if (esAC) {
    float rmsSenal2 = rms*rms - acsRuidoAdc_V*acsRuidoAdc_V;
    if (rmsSenal2 <= 0.0000001f) {
      mensaje("SENAL AC BAJA","REVISAR CORRIENTE");
      return false;
    }
    sensibilidad = sqrtf(rmsSenal2) / referencia;
  } else {
    float delta = (acsCeroAdc_V - media);
    if (delta <= 0.00001f) {
      mensaje("SENAL DC INVALIDA","REVISAR POLARIDAD");
      return false;
    }
    sensibilidad = delta / referencia;
  }

  if (!isfinite(sensibilidad) || sensibilidad < 0.001f || sensibilidad > 1.0f) {
    mensaje("CALIBRACION FUERA","DEL RANGO VALIDO");
    return false;
  }

  if (esAC) acsSensAC_VA = sensibilidad;
  else acsSensDC_VA = sensibilidad;

  acsCorrienteDCFiltrada = NAN;
  acsCorrienteACFiltrada = NAN;
  guardarConfigAnalogica();

  mensaje(esAC ? "ESCALA AC GUARDADA" : "ESCALA DC GUARDADA",
          "CALIBRACION CORRECTA");
  return true;
}

static void reiniciarFiltrosACS() {
  acsCorrienteDCFiltrada = NAN;
  acsCorrienteACFiltrada = NAN;
}

float leerCorrienteACS_A() {
  if (!ads1115OK || !acsCeroValido || !acsDivisorValidado) return NAN;
  float media=NAN, rms=NAN;
  if (!adquirirMediaRMS(ACS_CHANNEL,acsMuestras,media,rms)) return NAN;
  acsMediaActual_V=media;
  acsRmsActual_V=rms;

  float deltaDC=(acsCeroAdc_V-media)*acsFactorDivisor;
  if (deltaDC<0) deltaDC=0; // Sentido DC experimental: OUT disminuye con la corriente.
  float dc=deltaDC/acsSensDC_VA;

  float rms2=rms*rms-acsRuidoAdc_V*acsRuidoAdc_V;
  if (rms2<0) rms2=0;
  float ac=sqrtf(rms2)*acsFactorDivisor/acsSensAC_VA;

  float *filtro=(tipoMedicion=="DC")?&acsCorrienteDCFiltrada:&acsCorrienteACFiltrada;
  float cruda=(tipoMedicion=="DC")?dc:ac;
  if (!isfinite(*filtro)) *filtro=cruda;
  else *filtro=acsFiltroAlpha*cruda+(1.0f-acsFiltroAlpha)*(*filtro);
  return *filtro;
}

static float factorBaseZMPT(float v) {
  const int n=sizeof(tablaZmpt)/sizeof(tablaZmpt[0]);
  // Interpolacion lineal entre los puntos medidos; sobre 57.1 VCA
  // se conserva el factor del ultimo punto hasta el limite de 60 VCA.
  if (v<=tablaZmpt[0].voltios) return tablaZmpt[0].factor;
  if (v>=tablaZmpt[n-1].voltios) return tablaZmpt[n-1].factor;
  for (int i=0;i<n-1;i++) {
    if (v>=tablaZmpt[i].voltios && v<=tablaZmpt[i+1].voltios) {
      float t=(v-tablaZmpt[i].voltios)/(tablaZmpt[i+1].voltios-tablaZmpt[i].voltios);
      return tablaZmpt[i].factor+t*(tablaZmpt[i+1].factor-tablaZmpt[i].factor);
    }
  }
  return tablaZmpt[n-1].factor;
}

static float leerRMSZmpt() {
  float media=NAN,rms=NAN;
  if (!adquirirMediaRMS(ZMPT_CHANNEL,zmptMuestras,media,rms)) return NAN;
  zmptRmsActual_V=rms;
  return rms;
}

static float leerTensionAC() {
  if (!ads1115OK) return NAN;
  float rms=leerRMSZmpt();
  if (!isfinite(rms) || rms<0.001f) return NAN;
  float estimada=rms*79.0f;
  float factor=NAN, tension=NAN;
  for (byte i=0;i<6;i++) {
    factor=factorBaseZMPT(estimada);
    if (!isfinite(factor)) return NAN;
    tension=rms*factor*zmptAjusteFactor;
    estimada=tension;
  }
  zmptFactorActual=factor*zmptAjusteFactor;
  zmptTensionActual_V=tension;
  if (tension<ZMPT_MIN_EXPERIMENTAL || tension>LIMITE_TENSION_AC) return NAN;
  return tension;
}

// El único ZMPT tiene calibración experimental registrada entre 2.6 y 57.1 VCA.
// Entre 57.1 y 60 VCA se conserva el factor del último punto medido.
static bool seleccionarRangoAC(float esperadoMin, float esperadoMax) {
  (void)esperadoMin;
  return isfinite(esperadoMax) && esperadoMax>0 &&
         esperadoMin>=ZMPT_MIN_EXPERIMENTAL &&
         esperadoMax<=LIMITE_TENSION_AC &&
         esperadoMax>esperadoMin && ads1115OK;
}

static float leerTensionDC() {
  if (!ina219OK) return NAN;
  float raw=ina219.getBusVoltage_V();
  if (!isfinite(raw)) return NAN;
  return raw*tensionDCFactor+tensionDCOffset;
}

static void mostrarEstadoACS() {
  if (!acsCeroValido) mensaje("ACS712","CALIBRAR CERO");
  else if (!acsDivisorValidado) mensaje("ACS712","FALTA FACTOR DIVISOR");
  else mensaje("ACS712","MEDICION DISPONIBLE");
}
