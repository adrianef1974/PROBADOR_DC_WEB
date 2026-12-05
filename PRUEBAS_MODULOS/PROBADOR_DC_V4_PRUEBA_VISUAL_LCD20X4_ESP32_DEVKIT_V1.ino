
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// =====================================================
// PROBADOR DC V4 - PRUEBA VISUAL DE INTERFAZ
// ESP32 DevKit V1 - WROOM-32
// LCD 20x4 I2C + Joystick
//
// SOLO INTERFAZ. NO CONTROLA RELES NI POTENCIA.
// =====================================================

// ---------- PINES ----------
#define SDA_LCD 21
#define SCL_LCD 22

#define JOY_X 34
#define JOY_Y 35
#define JOY_SW 32

// ---------- LCD ----------
LiquidCrystal_I2C* lcd = nullptr;

// ---------- DIRECCION I2C ----------
uint8_t lcdAddress = 0x27;

// ---------- JOYSTICK ----------
const int CENTRO = 2048;
const int UMBRAL = 1100;

bool botonAnterior = HIGH;
unsigned long ultimoMovimiento = 0;
unsigned long ultimoBoton = 0;

// ---------- NAVEGACION ----------
enum Pantalla {
  MENU_PRINCIPAL,
  MENU_TIPO,
  MENU_MODO,
  MENU_MODO_ACCION,
  MENU_AVANZADO,
  MENU_CALIBRACION,
  MENU_GPIO,
  MENU_DIAGNOSTICO,
  MENU_TECNICA,
  MENU_MEMORIA,
  MENU_RESTAURAR,
  MENU_INFO_TECNICA,
  MENU_INFO,
  PANTALLA_ENSAYO,
  PANTALLA_CONFIG,
  PANTALLA_DETALLE,
  PANTALLA_RESULTADO
};

Pantalla pantalla = MENU_PRINCIPAL;
Pantalla pantallaAnterior = MENU_PRINCIPAL;

int seleccion = 0;
int cantidadOpciones = 0;

String tipoEnsayo = "DC";
String modoEnsayo = "AUTOMATICO";
String tituloDetalle = "";

bool ensayoActivo = false;
bool cambiosSimulados = false;

unsigned long tiempoEnsayo = 0;

// ---------- OPCIONES DE MENUS ----------
const char* principal[] = {
  "TIPO DE ENSAYO",
  "MODO",
  "WIFI",
  "CONFIGURACION",
  "INFO"
};

const char* tipo[] = {
  "DC",
  "AC",
  "VOLVER"
};

const char* modos[] = {
  "AUTOMATICO",
  "MANUAL",
  "CICLICO",
  "DIRECTO",
  "VOLVER"
};

const char* accionModo[] = {
  "INICIAR",
  "CONFIGURACION",
  "VOLVER"
};

const char* avanzado[] = {
  "CALIBRACION",
  "CONFIG. GPIO",
  "DIAGNOSTICO",
  "CONFIG. TECNICA",
  "SISTEMA Y MEMORIA",
  "RESTAURAR AJUSTES",
  "INFORMACION TECNICA",
  "VOLVER"
};

const char* calibracion[] = {
  "TENSION DC",
  "TENSION AC",
  "CORRIENTE DC",
  "CORRIENTE AC",
  "TEMPERATURA",
  "VOLVER"
};

const char* gpio[] = {
  "ESTADO DE GPIO",
  "CONFIGURAR SALIDAS",
  "VOLVER"
};

const char* diagnostico[] = {
  "ESP32",
  "SENSORES",
  "ADS1115",
  "RELES",
  "MICRO SD",
  "WIFI",
  "REPETIR DIAGNOSTICO",
  "VOLVER"
};

const char* tecnica[] = {
  "LIMITES DC",
  "LIMITES AC",
  "TEMPERATURA",
  "TIEMPOS",
  "REGISTRO SD",
  "VOLVER"
};

const char* memoria[] = {
  "ESTADO DE MEMORIA",
  "REGISTROS",
  "ADMINISTRAR SD",
  "COPIA DE SEGURIDAD",
  "VOLVER"
};

const char* restaurar[] = {
  "CONFIG. ORIGINAL",
  "CALIBRACIONES",
  "RESTAURAR TODO",
  "VOLVER"
};

const char* infoTecnica[] = {
  "VERSION FIRMWARE",
  "HARDWARE",
  "SENSORES Y MODULOS",
  "VOLVER"
};

const char* info[] = {
  "EQUIPO",
  "VERSION",
  "ESTADO DEL SISTEMA",
  "VOLVER"
};

// =====================================================
// FUNCIONES AUXILIARES
// =====================================================

void limpiarLCD() {
  lcd->clear();
}

void escribirLinea(int fila, String texto) {
  lcd->setCursor(0, fila);

  while (texto.length() < 20) {
    texto += " ";
  }

  lcd->print(texto.substring(0, 20));
}

void mostrarTitulo(String titulo) {
  limpiarLCD();
  escribirLinea(0, titulo);
}

void mostrarMensaje(String l1, String l2,
                    String l3, String l4) {
  limpiarLCD();
  escribirLinea(0, l1);
  escribirLinea(1, l2);
  escribirLinea(2, l3);
  escribirLinea(3, l4);
}

// Escaneo I2C para detectar direccion LCD
bool detectarLCD() {
  for (uint8_t direccion = 1;
       direccion < 127; direccion++) {

    Wire.beginTransmission(direccion);

    if (Wire.endTransmission() == 0) {
      if (direccion == 0x27 ||
          direccion == 0x3F) {
        lcdAddress = direccion;
        return true;
      }
    }
  }

  return false;
}

// =====================================================
// MOSTRAR MENUS
// =====================================================

void mostrarMenu(const char* titulo,
                 const char* opciones[],
                 int cantidad) {

  limpiarLCD();
  escribirLinea(0, titulo);

  int inicio = 0;

  if (seleccion >= 3) {
    inicio = seleccion - 2;
  }

  for (int fila = 0; fila < 3; fila++) {
    int posicion = inicio + fila;

    if (posicion < cantidad) {
      String texto = "";

      if (posicion == seleccion) {
        texto = ">";
      } else {
        texto = " ";
      }

      texto += opciones[posicion];
      escribirLinea(fila + 1, texto);
    }
  }
}

// =====================================================
// OBTENER OPCIONES DE LA PANTALLA ACTUAL
// =====================================================

void actualizarMenu() {

  switch (pantalla) {

    case MENU_PRINCIPAL:
      cantidadOpciones = 5;
      mostrarMenu("MENU PRINCIPAL",
                  principal, cantidadOpciones);
      break;

    case MENU_TIPO:
      cantidadOpciones = 3;
      mostrarMenu("TIPO DE ENSAYO",
                  tipo, cantidadOpciones);
      break;

    case MENU_MODO:
      cantidadOpciones = 5;
      mostrarMenu("SELECCION DE MODO",
                  modos, cantidadOpciones);
      break;

    case MENU_MODO_ACCION:
      cantidadOpciones = 3;
      mostrarMenu(modoEnsayo.c_str(),
                  accionModo, cantidadOpciones);
      break;

    case MENU_AVANZADO:
      cantidadOpciones = 8;
      mostrarMenu("CONFIG. AVANZADAS",
                  avanzado, cantidadOpciones);
      break;

    case MENU_CALIBRACION:
      cantidadOpciones = 6;
      mostrarMenu("CALIBRACION",
                  calibracion, cantidadOpciones);
      break;

    case MENU_GPIO:
      cantidadOpciones = 3;
      mostrarMenu("CONFIG. GPIO",
                  gpio, cantidadOpciones);
      break;

    case MENU_DIAGNOSTICO:
      cantidadOpciones = 8;
      mostrarMenu("DIAGNOSTICO",
                  diagnostico, cantidadOpciones);
      break;

    case MENU_TECNICA:
      cantidadOpciones = 6;
      mostrarMenu("CONFIG. TECNICA",
                  tecnica, cantidadOpciones);
      break;

    case MENU_MEMORIA:
      cantidadOpciones = 5;
      mostrarMenu("SISTEMA Y MEMORIA",
                  memoria, cantidadOpciones);
      break;

    case MENU_RESTAURAR:
      cantidadOpciones = 4;
      mostrarMenu("RESTAURAR AJUSTES",
                  restaurar, cantidadOpciones);
      break;

    case MENU_INFO_TECNICA:
      cantidadOpciones = 4;
      mostrarMenu("INFORMACION TECNICA",
                  infoTecnica, cantidadOpciones);
      break;

    case MENU_INFO:
      cantidadOpciones = 4;
      mostrarMenu("INFO",
                  info, cantidadOpciones);
      break;

    default:
      break;
  }
}

// =====================================================
// NAVEGACION
// =====================================================

void entrarPantalla(Pantalla nueva) {
  pantallaAnterior = pantalla;
  pantalla = nueva;
  seleccion = 0;
  actualizarMenu();
}

void volver() {

  if (ensayoActivo) {
    ensayoActivo = false;
    tiempoEnsayo = 0;
  }

  switch (pantalla) {

    case MENU_TIPO:
    case MENU_MODO:
    case MENU_INFO:
    case MENU_AVANZADO:
      pantalla = MENU_PRINCIPAL;
      break;

    case MENU_MODO_ACCION:
      pantalla = MENU_MODO;
      break;

    case MENU_CALIBRACION:
    case MENU_GPIO:
    case MENU_DIAGNOSTICO:
    case MENU_TECNICA:
    case MENU_MEMORIA:
    case MENU_RESTAURAR:
    case MENU_INFO_TECNICA:
      pantalla = MENU_AVANZADO;
      break;

    case PANTALLA_CONFIG:
      pantalla = MENU_MODO_ACCION;
      break;

    case PANTALLA_ENSAYO:
    case PANTALLA_RESULTADO:
      pantalla = MENU_MODO_ACCION;
      break;

    case PANTALLA_DETALLE:
      pantalla = pantallaAnterior;
      break;

    default:
      pantalla = MENU_PRINCIPAL;
      break;
  }

  seleccion = 0;
  actualizarMenu();
}

// =====================================================
// PANTALLAS DE ENSAYO
// =====================================================

void iniciarEnsayo() {
  ensayoActivo = true;
  tiempoEnsayo = millis();
  pantalla = PANTALLA_ENSAYO;
  mostrarEnsayo();
}

void mostrarEnsayo() {

  unsigned long segundos =
    (millis() - tiempoEnsayo) / 1000;

  String tiempo = "TIEMPO: " +
                  String(segundos) + " S";

  limpiarLCD();

  escribirLinea(0, modoEnsayo + " " + tipoEnsayo);
  escribirLinea(1, "TENSION: 12.15 V");
  escribirLinea(2, "CORRIENTE: 2.50 A");
  escribirLinea(3, tiempo);
}

void detenerEnsayo() {
  ensayoActivo = false;
  pantalla = PANTALLA_RESULTADO;

  mostrarMensaje(
    "RESULTADO " + modoEnsayo,
    "ENSAYO 1: APROBADO",
    "RESULTADO: APROBADO",
    "ENTER / VOLVER"
  );
}

// =====================================================
// PANTALLAS DE INFORMACION
// =====================================================

void mostrarDetalle(String titulo) {

  pantallaAnterior = pantalla;
  pantalla = PANTALLA_DETALLE;
  tituloDetalle = titulo;

  mostrarMensaje(
    titulo,
    "ESTADO: SIMULADO",
    "LECTURA: --",
    "VOLVER"
  );
}

void mostrarInfoEquipo() {
  mostrarMensaje(
    "PROBADOR DC V4",
    "CONTROL: ESP32",
    "PANTALLA: LCD 20X4",
    "VOLVER"
  );
}

void mostrarVersion() {
  mostrarMensaje(
    "EQUIPO: PROBADOR DC V4",
    "VERSION: 4.0.0*",
    "ESTADO: SIMULADO",
    "VOLVER"
  );
}

void mostrarEstadoSistema() {
  mostrarMensaje(
    "ESTADO DEL SISTEMA",
    "ESP32: SIMULADO OK",
    "SENSORES: SIMULADO",
    "SD/WIFI: SIMULADO"
  );
}

// =====================================================
// SELECCION DE OPCIONES
// =====================================================

void seleccionar() {

  switch (pantalla) {

    case MENU_PRINCIPAL:

      switch (seleccion) {
        case 0:
          entrarPantalla(MENU_TIPO);
          break;

        case 1:
          entrarPantalla(MENU_MODO);
          break;

        case 2:
          mostrarDetalle("WIFI");
          break;

        case 3:
          entrarPantalla(MENU_AVANZADO);
          break;

        case 4:
          entrarPantalla(MENU_INFO);
          break;
      }
      break;

    case MENU_TIPO:

      if (seleccion == 2) {
        volver();
      } else {
        tipoEnsayo = tipo[seleccion];
        entrarPantalla(MENU_MODO);
      }
      break;

    case MENU_MODO:

      if (seleccion == 4) {
        volver();
      } else {
        modoEnsayo = modos[seleccion];
        entrarPantalla(MENU_MODO_ACCION);
      }
      break;

    case MENU_MODO_ACCION:

      if (seleccion == 0) {
        iniciarEnsayo();
      }

      else if (seleccion == 1) {
        pantalla = PANTALLA_CONFIG;
        mostrarMensaje(
          "CONFIG. " + modoEnsayo,
          "TENSION: 12.0 V",
          "CORRIENTE MAX: 10 A",
          "ENTER: GUARDAR"
        );
      }

      else {
        volver();
      }
      break;

    case MENU_AVANZADO:

      switch (seleccion) {
        case 0: entrarPantalla(MENU_CALIBRACION); break;
        case 1: entrarPantalla(MENU_GPIO); break;
        case 2: entrarPantalla(MENU_DIAGNOSTICO); break;
        case 3: entrarPantalla(MENU_TECNICA); break;
        case 4: entrarPantalla(MENU_MEMORIA); break;
        case 5: entrarPantalla(MENU_RESTAURAR); break;
        case 6: entrarPantalla(MENU_INFO_TECNICA); break;
        case 7: volver(); break;
      }
      break;

    case MENU_CALIBRACION:
      if (seleccion == 5) volver();
      else mostrarDetalle(calibracion[seleccion]);
      break;

    case MENU_GPIO:
      if (seleccion == 2) volver();
      else mostrarDetalle(gpio[seleccion]);
      break;

    case MENU_DIAGNOSTICO:
      if (seleccion == 7) volver();
      else mostrarDetalle(diagnostico[seleccion]);
      break;

    case MENU_TECNICA:
      if (seleccion == 5) volver();
      else mostrarDetalle(tecnica[seleccion]);
      break;

    case MENU_MEMORIA:
      if (seleccion == 4) volver();
      else mostrarDetalle(memoria[seleccion]);
      break;

    case MENU_RESTAURAR:
      if (seleccion == 3) volver();
      else {
        mostrarMensaje(
          "RESTAURAR AJUSTES?",
          "CONFIRMAR: ENTER",
          "CANCELAR: VOLVER",
          "SIMULACION"
        );
        pantalla = PANTALLA_DETALLE;
        pantallaAnterior = MENU_RESTAURAR;
      }
      break;

    case MENU_INFO_TECNICA:
      if (seleccion == 3) volver();
      else mostrarDetalle(infoTecnica[seleccion]);
      break;

    case MENU_INFO:

      switch (seleccion) {
        case 0: mostrarInfoEquipo(); pantalla = PANTALLA_DETALLE; pantallaAnterior = MENU_INFO; break;
        case 1: mostrarVersion(); pantalla = PANTALLA_DETALLE; pantallaAnterior = MENU_INFO; break;
        case 2: mostrarEstadoSistema(); pantalla = PANTALLA_DETALLE; pantallaAnterior = MENU_INFO; break;
        case 3: volver(); break;
      }
      break;

    case PANTALLA_ENSAYO:
      detenerEnsayo();
      break;

    case PANTALLA_CONFIG:
      cambiosSimulados = true;
      mostrarMensaje(
        "CAMBIOS GUARDADOS",
        "CORRECTAMENTE",
        "SIMULACION",
        "VOLVER"
      );
      pantalla = PANTALLA_DETALLE;
      pantallaAnterior = MENU_MODO_ACCION;
      break;

    case PANTALLA_RESULTADO:
      volver();
      break;

    case PANTALLA_DETALLE:
      volver();
      break;
  }
}

// =====================================================
// LECTURA DEL JOYSTICK
// =====================================================

void leerJoystick() {

  if (millis() - ultimoMovimiento > 220) {

    int x = analogRead(JOY_X);
    int y = analogRead(JOY_Y);

    if (y < 1000) {
      moverSeleccion(-1);
      ultimoMovimiento = millis();
    }

    else if (y > 3000) {
      moverSeleccion(1);
      ultimoMovimiento = millis();
    }

    // Movimiento horizontal reservado para ajustes.
    // No cambia menus durante esta primera prueba.
    if (x < 1000 || x > 3000) {
      ultimoMovimiento = millis();
    }
  }

  bool boton = digitalRead(JOY_SW);

  if (boton == LOW &&
      botonAnterior == HIGH &&
      millis() - ultimoBoton > 250) {

    ultimoBoton = millis();
    seleccionar();
  }

  botonAnterior = boton;
}

void moverSeleccion(int direccion) {

  if (pantalla == PANTALLA_ENSAYO ||
      pantalla == PANTALLA_CONFIG ||
      pantalla == PANTALLA_DETALLE ||
      pantalla == PANTALLA_RESULTADO) {
    return;
  }

  seleccion += direccion;

  if (seleccion < 0) {
    seleccion = cantidadOpciones - 1;
  }

  if (seleccion >= cantidadOpciones) {
    seleccion = 0;
  }

  actualizarMenu();
}

// =====================================================
// SETUP
// =====================================================

void setup() {

  Serial.begin(115200);

  pinMode(JOY_SW, INPUT_PULLUP);

  analogReadResolution(12);

  Wire.begin(SDA_LCD, SCL_LCD);

  delay(300);

  if (!detectarLCD()) {
    Serial.println("No se detecto LCD 20x4 en 0x27/0x3F");
    while (true) {
      delay(1000);
    }
  }

  lcd = new LiquidCrystal_I2C(lcdAddress, 20, 4);

  lcd->init();
  lcd->backlight();

  mostrarMensaje(
    "PROBADOR DC V4",
    "INICIANDO SISTEMA",
    "ESP32 WROOM-32",
    "PRUEBA VISUAL"
  );

  delay(1800);

  actualizarMenu();

  Serial.println("Interfaz PROBADOR DC V4 lista");
  Serial.print("LCD I2C: 0x");
  Serial.println(lcdAddress, HEX);
}

// =====================================================
// LOOP
// =====================================================

void loop() {

  leerJoystick();

  if (pantalla == PANTALLA_ENSAYO &&
      ensayoActivo) {

    static unsigned long ultimaActualizacion = 0;

    if (millis() - ultimaActualizacion >= 500) {
      ultimaActualizacion = millis();
      mostrarEnsayo();
    }
  }
}