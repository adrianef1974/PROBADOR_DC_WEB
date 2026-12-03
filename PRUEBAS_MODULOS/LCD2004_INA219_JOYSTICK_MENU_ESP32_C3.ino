/*
  PROBADOR DC V3
  PRUEBA LCD 2004 + INA219 + JOYSTICK
  Placa: ESP32-C3 Super Mini

  LCD 2004 I2C: SDA GPIO 8 / SCL GPIO 9
  INA219:       SDA GPIO 8 / SCL GPIO 9
  Joystick:    VRX GPIO 0 / VRY GPIO 1 / SW GPIO 2

  Alimentacion LCD: 3.3V para esta prueba
  Alimentacion INA219: 3.3V
  GND comun

  Bibliotecas:
  - LiquidCrystal_I2C by Frank de Brabander
  - Adafruit INA219
  - Adafruit BusIO

  Preferences viene incluido con ESP32.
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_INA219.h>
#include <Preferences.h>

// -------- PINES --------

#define SDA_PIN 8
#define SCL_PIN 9

#define JOY_X 0
#define JOY_Y 1
#define JOY_SW 2

// -------- MODULOS --------

// Direccion habitual LCD: 0x27
LiquidCrystal_I2C lcd(0x27, 20, 4);

Adafruit_INA219 ina219;
Preferences preferencias;

bool inaOK = false;

// -------- MEDICIONES --------

float tension = 0;
float corriente = 0;
float potencia = 0;

// -------- CONFIGURACION --------

float corrienteMaxima = 10.0;
bool tipoAC = false;

// -------- MENU --------

enum Pantalla {
  MENU_PRINCIPAL,
  MEDICIONES,
  MENU_CONFIG,
  EDITAR_CORRIENTE,
  EDITAR_TIPO,
  INFORMACION
};

Pantalla pantallaActual = MENU_PRINCIPAL;

int seleccionPrincipal = 0;
int seleccionConfig = 0;

const int totalPrincipal = 3;
const int totalConfig = 4;

// -------- JOYSTICK --------

int valorX = 0;
int valorY = 0;

bool botonAnterior = HIGH;
bool botonActual = HIGH;

unsigned long ultimoMovimiento = 0;
unsigned long ultimoBoton = 0;
unsigned long ultimaActualizacion = 0;

// -------- FUNCIONES LCD --------

void lineaLCD(int fila, String texto) {
  if (texto.length() > 20) {
    texto = texto.substring(0, 20);
  }

  while (texto.length() < 20) {
    texto += " ";
  }

  lcd.setCursor(0, fila);
  lcd.print(texto);
}

// -------- GUARDAR CONFIGURACION --------

void cargarConfiguracion() {
  preferencias.begin("probador", false);

  corrienteMaxima =
    preferencias.getFloat("imax", 10.0);

  tipoAC =
    preferencias.getBool("tipoac", false);
}

void guardarConfiguracion() {
  preferencias.putFloat("imax", corrienteMaxima);
  preferencias.putBool("tipoac", tipoAC);
}

// -------- LEER JOYSTICK --------

int leerMovimiento() {
  valorY = analogRead(JOY_Y);

  if (valorY < 1000) return -1;
  if (valorY > 3000) return 1;

  return 0;
}

bool leerBoton() {
  bool lectura = digitalRead(JOY_SW);

  if (lectura != botonAnterior) {
    ultimoBoton = millis();
    botonAnterior = lectura;
  }

  if ((millis() - ultimoBoton) > 40) {
    if (lectura == LOW && botonActual == HIGH) {
      botonActual = LOW;
      return true;
    }

    if (lectura == HIGH) {
      botonActual = HIGH;
    }
  }

  return false;
}

// -------- MENU PRINCIPAL --------

void mostrarMenuPrincipal() {
  lineaLCD(0, "PROBADOR DC V3");

  lineaLCD(1,
    seleccionPrincipal == 0 ?
    "> MEDICION" : "  MEDICION");

  lineaLCD(2,
    seleccionPrincipal == 1 ?
    "> CONFIGURACION" : "  CONFIGURACION");

  lineaLCD(3,
    seleccionPrincipal == 2 ?
    "> INFORMACION" : "  INFORMACION");
}

// -------- MEDICIONES --------

void actualizarMediciones() {
  if (inaOK) {
    tension = ina219.getBusVoltage_V();
    corriente = ina219.getCurrent_mA() / 1000.0;
    potencia = ina219.getPower_mW() / 1000.0;
  }
}

void mostrarMediciones() {
  char texto[21];

  lineaLCD(0, "MEDICIONES  < VOLVER");

  if (!inaOK) {
    lineaLCD(1, "INA219 NO DETECTADO");
    lineaLCD(2, "Revisar conexiones");
    lineaLCD(3, "Pulsar para volver");
    return;
  }

  snprintf(texto, sizeof(texto),
           "TENSION: %7.2f V", tension);
  lineaLCD(1, texto);

  snprintf(texto, sizeof(texto),
           "CORRIENTE: %6.3f A", corriente);
  lineaLCD(2, texto);

  snprintf(texto, sizeof(texto),
           "POTENCIA: %7.2f W", potencia);
  lineaLCD(3, texto);
}

// -------- MENU CONFIGURACION --------

void mostrarMenuConfig() {
  lineaLCD(0, "CONFIGURACION");

  lineaLCD(1,
    seleccionConfig == 0 ?
    "> CORRIENTE MAX" : "  CORRIENTE MAX");

  lineaLCD(2,
    seleccionConfig == 1 ?
    "> TIPO MEDICION" : "  TIPO MEDICION");

  lineaLCD(3,
    seleccionConfig == 2 ?
    "> GUARDAR / VOLVER" : "  GUARDAR / VOLVER");
}

// -------- EDITAR CORRIENTE --------

void mostrarEditarCorriente() {
  char texto[21];

  lineaLCD(0, "CORRIENTE MAXIMA");

  snprintf(texto, sizeof(texto),
           "     %5.1f A", corrienteMaxima);

  lineaLCD(1, texto);

  lineaLCD(2, "Arriba: +0.1 A");
  lineaLCD(3, "Abajo: -0.1  OK");
}

// -------- EDITAR TIPO --------

void mostrarEditarTipo() {
  lineaLCD(0, "TIPO DE MEDICION");

  lineaLCD(1,
    tipoAC ? "     > AC" : "     > DC");

  lineaLCD(2, "Mover para cambiar");
  lineaLCD(3, "Pulsar para aceptar");
}

// -------- INFORMACION --------

void mostrarInformacion() {
  lineaLCD(0, "PROBADOR DC V3");
  lineaLCD(1, "ESP32-C3 SUPER MINI");
  lineaLCD(2, inaOK ? "INA219: DETECTADO" :
                      "INA219: SIN CONEXION");
  lineaLCD(3, "Pulsar para volver");
}

// -------- ACTUALIZAR PANTALLA --------

void actualizarPantalla() {
  switch (pantallaActual) {

    case MENU_PRINCIPAL:
      mostrarMenuPrincipal();
      break;

    case MEDICIONES:
      mostrarMediciones();
      break;

    case MENU_CONFIG:
      mostrarMenuConfig();
      break;

    case EDITAR_CORRIENTE:
      mostrarEditarCorriente();
      break;

    case EDITAR_TIPO:
      mostrarEditarTipo();
      break;

    case INFORMACION:
      mostrarInformacion();
      break;
  }
}

// -------- CONTROL DEL MENU --------

void procesarJoystick() {

  int movimiento = leerMovimiento();
  bool pulsado = leerBoton();

  if (movimiento != 0 &&
      millis() - ultimoMovimiento > 220) {

    ultimoMovimiento = millis();

    switch (pantallaActual) {

      case MENU_PRINCIPAL:
        seleccionPrincipal += movimiento;

        if (seleccionPrincipal < 0)
          seleccionPrincipal = totalPrincipal - 1;

        if (seleccionPrincipal >= totalPrincipal)
          seleccionPrincipal = 0;
        break;

      case MENU_CONFIG:
        seleccionConfig += movimiento;

        if (seleccionConfig < 0)
          seleccionConfig = totalConfig - 1;

        if (seleccionConfig >= totalConfig)
          seleccionConfig = 0;
        break;

      case EDITAR_CORRIENTE:
        corrienteMaxima += movimiento * 0.1;

        if (corrienteMaxima < 0.1)
          corrienteMaxima = 0.1;

        if (corrienteMaxima > 20.0)
          corrienteMaxima = 20.0;
        break;

      case EDITAR_TIPO:
        tipoAC = !tipoAC;
        break;

      default:
        break;
    }
  }

  if (pulsado) {

    switch (pantallaActual) {

      case MENU_PRINCIPAL:

        if (seleccionPrincipal == 0)
          pantallaActual = MEDICIONES;

        if (seleccionPrincipal == 1)
          pantallaActual = MENU_CONFIG;

        if (seleccionPrincipal == 2)
          pantallaActual = INFORMACION;

        break;

      case MEDICIONES:
        pantallaActual = MENU_PRINCIPAL;
        break;

      case MENU_CONFIG:

        if (seleccionConfig == 0)
          pantallaActual = EDITAR_CORRIENTE;

        if (seleccionConfig == 1)
          pantallaActual = EDITAR_TIPO;

        if (seleccionConfig == 2) {
          guardarConfiguracion();
          pantallaActual = MENU_PRINCIPAL;
        }

        if (seleccionConfig == 3)
          pantallaActual = MENU_PRINCIPAL;

        break;

      case EDITAR_CORRIENTE:
      case EDITAR_TIPO:
        pantallaActual = MENU_CONFIG;
        break;

      case INFORMACION:
        pantallaActual = MENU_PRINCIPAL;
        break;
    }
  }
}

// -------- SETUP --------

void setup() {

  Serial.begin(115200);

  pinMode(JOY_SW, INPUT_PULLUP);

  analogReadResolution(12);

  Wire.begin(SDA_PIN, SCL_PIN);

  // Inicializar LCD
  lcd.init();
  lcd.backlight();
  lcd.clear();

  lineaLCD(0, "PROBADOR DC V3");
  lineaLCD(1, "INICIANDO...");
  lineaLCD(2, "LCD 2004 + INA219");
  lineaLCD(3, "ESP32-C3");

  // Configuracion guardada
  cargarConfiguracion();

  // Inicializar INA219
  inaOK = ina219.begin(&Wire);

  if (inaOK) {
    ina219.setCalibration_32V_2A();
  }

  delay(1200);

  lcd.clear();

  Serial.println("PROBADOR DC V3");
  Serial.println(inaOK ?
                 "INA219 DETECTADO" :
                 "INA219 NO DETECTADO");
}

// -------- LOOP --------

void loop() {

  procesarJoystick();

  if (millis() - ultimaActualizacion >= 300) {

    ultimaActualizacion = millis();

    actualizarMediciones();
    actualizarPantalla();
  }
}
