#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_INA219.h>

// =====================================================
// PROBADOR DC V4 - LCD 20x4 + INA219 + microSD + 4 RELES
// ESP32 DevKit V1 WROOM-32
// Interfaz, lectura DC y prueba individual de reles.
// NO controla MOSFET ni carga de potencia.
// Reles activos en LOW: LOW=ON, HIGH=OFF.
// =====================================================

#define SDA_LCD 21
#define SCL_LCD 22
#define JOY_X 34
#define JOY_Y 35
#define JOY_SW 32

#define SD_CS 4
#define SD_SCK 18
#define SD_MISO 19
#define SD_MOSI 23

#define RELE1 16
#define RELE2 17
#define RELE3 26
#define RELE4 27

const uint8_t pinesRele[4] = {RELE1, RELE2, RELE3, RELE4};
bool estadoRele[4] = {false, false, false, false};

LiquidCrystal_I2C* lcd = nullptr;
Adafruit_INA219 ina219;
uint8_t lcdAddress = 0x27;

bool lcdDisponible = false;
bool inaDisponible = false;
bool sdDisponible = false;

float tensionDC = 0.0;
float corrienteDC = 0.0;
float potenciaDC = 0.0;
unsigned long ultimaLectura = 0;

bool botonAnterior = HIGH;
unsigned long ultimoMovimiento = 0;
unsigned long ultimoBoton = 0;

String tipoEnsayo = "DC";
String modoEnsayo = "AUTOMATICO";
bool ensayoActivo = false;
unsigned long inicioEnsayo = 0;

// Parametros reservados para los modos temporizados.
unsigned long tiempoTotalSegundos = 60;
unsigned long tiempoEncendidoSegundos = 5;
unsigned long tiempoApagadoSegundos = 5;

enum Pantalla {
  MENU_PRINCIPAL, MENU_TIPO, MENU_MODO, MENU_MODO_ACCION,
  MENU_AVANZADO, MENU_CALIBRACION, MENU_GPIO, MENU_DIAGNOSTICO,
  MENU_TECNICA, MENU_MEMORIA, MENU_RESTAURAR, MENU_INFO_TECNICA,
  MENU_INFO, MENU_RELES, PANTALLA_ENSAYO, PANTALLA_CONFIG,
  PANTALLA_DETALLE, PANTALLA_RESULTADO
};

Pantalla pantalla = MENU_PRINCIPAL;
Pantalla pantallaAnterior = MENU_PRINCIPAL;
int seleccion = 0;
int cantidadOpciones = 0;

const char* principal[] = {"TIPO DE ENSAYO","MODO","WIFI","CONFIGURACION","INFO"};
const char* tipo[] = {"DC","AC","VOLVER"};
const char* modos[] = {"AUTOMATICO","MANUAL","CICLICO","DIRECTO","VOLVER"};
const char* accionModo[] = {"INICIAR","CONFIGURACION","VOLVER"};
const char* avanzado[] = {"CALIBRACION","CONFIG. GPIO","DIAGNOSTICO","CONFIG. TECNICA","SISTEMA Y MEMORIA","RESTAURAR AJUSTES","INFORMACION TECNICA","VOLVER"};
const char* calibracion[] = {"TENSION DC","TENSION AC","CORRIENTE DC","CORRIENTE AC","TEMPERATURA","VOLVER"};
const char* gpio[] = {"ESTADO DE GPIO","CONFIGURAR SALIDAS","VOLVER"};
const char* diagnostico[] = {"ESP32","SENSORES","ADS1115","RELES","MICRO SD","WIFI","REPETIR DIAGNOSTICO","VOLVER"};
const char* tecnica[] = {"LIMITES DC","LIMITES AC","TEMPERATURA","TIEMPOS","REGISTRO SD","VOLVER"};
const char* memoria[] = {"ESTADO DE MEMORIA","REGISTROS","ADMINISTRAR SD","COPIA DE SEGURIDAD","VOLVER"};
const char* restaurar[] = {"CONFIG. ORIGINAL","CALIBRACIONES","RESTAURAR TODO","VOLVER"};
const char* infoTecnica[] = {"VERSION FIRMWARE","HARDWARE","SENSORES Y MODULOS","VOLVER"};
const char* info[] = {"EQUIPO","VERSION","ESTADO DEL SISTEMA","VOLVER"};
const char* menuReles[] = {"RELE 1","RELE 2","RELE 3","RELE 4","VOLVER"};

// ---------------- LCD ----------------
void limpiarLCD() { if (lcdDisponible) lcd->clear(); }

void escribirLinea(int fila, String texto) {
  if (!lcdDisponible) return;
  while (texto.length() < 20) texto += " ";
  lcd->setCursor(0, fila);
  lcd->print(texto.substring(0, 20));
}

void mostrarMensaje(String l1, String l2, String l3, String l4) {
  limpiarLCD();
  escribirLinea(0,l1); escribirLinea(1,l2);
  escribirLinea(2,l3); escribirLinea(3,l4);
}

// ---------------- RELES ----------------
// Inicializacion en reposo. Se mantienen desactivados durante ensayos.
void apagarTodosLosReles() {
  for (int i=0; i<4; i++) {
    estadoRele[i] = false;
    digitalWrite(pinesRele[i], HIGH);
  }
}

void iniciarReles() {
  for (int i=0; i<4; i++) {
    digitalWrite(pinesRele[i], HIGH);
    pinMode(pinesRele[i], OUTPUT);
    digitalWrite(pinesRele[i], HIGH);
    estadoRele[i] = false;
  }
  Serial.println("RELES inicializados: todos OFF");
}

void cambiarEstadoRele(int numero) {
  if (numero < 0 || numero > 3 || ensayoActivo) return;
  estadoRele[numero] = !estadoRele[numero];
  digitalWrite(pinesRele[numero], estadoRele[numero] ? LOW : HIGH);
  Serial.printf("RELE %d: %s\n", numero+1, estadoRele[numero] ? "ON" : "OFF");
}

// ---------------- INA219 ----------------
bool iniciarINA219() {
  inaDisponible = ina219.begin();
  if (inaDisponible) {
    ina219.setCalibration_32V_2A();
    Serial.println("INA219 detectado");
  } else {
    Serial.println("INA219 no detectado");
  }
  return inaDisponible;
}

void leerINA219() {
  if (!inaDisponible || millis()-ultimaLectura < 300) return;
  ultimaLectura = millis();
  tensionDC = ina219.getBusVoltage_V();
  corrienteDC = ina219.getCurrent_mA()/1000.0;
  potenciaDC = ina219.getPower_mW()/1000.0;
}

// ---------------- MICRO SD ----------------
bool iniciarMicroSD() {
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, SPI, 4000000) || SD.cardType()==CARD_NONE) {
    sdDisponible = false;
    Serial.println("MICRO SD no detectada");
    return false;
  }
  sdDisponible = true;
  Serial.println("MICRO SD detectada");
  return true;
}

bool probarEscrituraLecturaSD() {
  if (!sdDisponible) return false;
  const char* ruta="/PRUEBA_SD_V4.TXT";
  const char* marca="PROBADOR DC V4";
  File archivo=SD.open(ruta, FILE_WRITE);
  if (!archivo) return false;
  archivo.println(marca); archivo.close();
  archivo=SD.open(ruta, FILE_READ);
  if (!archivo) return false;
  bool encontrado=false;
  while (archivo.available()) {
    String linea=archivo.readStringUntil('\n');
    linea.trim();
    if (linea==marca) encontrado=true;
  }
  archivo.close();
  return encontrado;
}

// ---------------- DETECCION LCD ----------------
bool detectarLCD() {
  for (uint8_t d=1; d<127; d++) {
    Wire.beginTransmission(d);
    if (Wire.endTransmission()==0 && (d==0x27 || d==0x3F)) {
      lcdAddress=d;
      return true;
    }
  }
  return false;
}

// ---------------- MENUS ----------------
void mostrarMenu(const char* titulo, const char* opciones[], int cantidad) {
  limpiarLCD();
  escribirLinea(0,titulo);
  int inicio = seleccion>=3 ? seleccion-2 : 0;
  for (int fila=0; fila<3; fila++) {
    int pos=inicio+fila;
    if (pos<cantidad) {
      String t=(pos==seleccion) ? ">" : " ";
      t+=opciones[pos];
      escribirLinea(fila+1,t);
    } else escribirLinea(fila+1,"");
  }
}

void actualizarMenu() {
  switch (pantalla) {
    case MENU_PRINCIPAL: cantidadOpciones=5; mostrarMenu("MENU PRINCIPAL",principal,5); break;
    case MENU_TIPO: cantidadOpciones=3; mostrarMenu("TIPO DE ENSAYO",tipo,3); break;
    case MENU_MODO: cantidadOpciones=5; mostrarMenu("SELECCION DE MODO",modos,5); break;
    case MENU_MODO_ACCION: cantidadOpciones=3; mostrarMenu(modoEnsayo.c_str(),accionModo,3); break;
    case MENU_AVANZADO: cantidadOpciones=8; mostrarMenu("CONFIG. AVANZADAS",avanzado,8); break;
    case MENU_CALIBRACION: cantidadOpciones=6; mostrarMenu("CALIBRACION",calibracion,6); break;
    case MENU_GPIO: cantidadOpciones=3; mostrarMenu("CONFIG. GPIO",gpio,3); break;
    case MENU_DIAGNOSTICO: cantidadOpciones=8; mostrarMenu("DIAGNOSTICO",diagnostico,8); break;
    case MENU_TECNICA: cantidadOpciones=6; mostrarMenu("CONFIG. TECNICA",tecnica,6); break;
    case MENU_MEMORIA: cantidadOpciones=5; mostrarMenu("SISTEMA Y MEMORIA",memoria,5); break;
    case MENU_RESTAURAR: cantidadOpciones=4; mostrarMenu("RESTAURAR AJUSTES",restaurar,4); break;
    case MENU_INFO_TECNICA: cantidadOpciones=4; mostrarMenu("INFORMACION TECNICA",infoTecnica,4); break;
    case MENU_INFO: cantidadOpciones=4; mostrarMenu("INFO",info,4); break;
    case MENU_RELES: cantidadOpciones=5; mostrarMenu("PRUEBA DE RELES",menuReles,5); break;
    default: break;
  }
}

void entrarPantalla(Pantalla nueva) {
  pantallaAnterior=pantalla;
  pantalla=nueva;
  seleccion=0;
  actualizarMenu();
}

void volver() {
  if (ensayoActivo) {
    ensayoActivo=false;
    apagarTodosLosReles();
  }
  switch (pantalla) {
    case MENU_TIPO: case MENU_MODO: case MENU_INFO: case MENU_AVANZADO:
      pantalla=MENU_PRINCIPAL; break;
    case MENU_MODO_ACCION: pantalla=MENU_MODO; break;
    case MENU_CALIBRACION: case MENU_GPIO: case MENU_DIAGNOSTICO:
    case MENU_TECNICA: case MENU_MEMORIA: case MENU_RESTAURAR:
    case MENU_INFO_TECNICA: pantalla=MENU_AVANZADO; break;
    case MENU_RELES: pantalla=MENU_DIAGNOSTICO; break;
    case PANTALLA_CONFIG: case PANTALLA_ENSAYO: case PANTALLA_RESULTADO:
      pantalla=MENU_MODO_ACCION; break;
    case PANTALLA_DETALLE: pantalla=pantallaAnterior; break;
    default: pantalla=MENU_PRINCIPAL; break;
  }
  seleccion=0;
  actualizarMenu();
}

// ---------------- INFORMACION Y DIAGNOSTICO ----------------
void mostrarDetalle(String titulo) {
  pantallaAnterior=pantalla;
  pantalla=PANTALLA_DETALLE;
  mostrarMensaje(titulo,"FUNCION NO VALIDADA","REQUIERE CONFIGURACION","ENTER: VOLVER");
}

void mostrarEstadoSistema() {
  pantallaAnterior=MENU_INFO;
  pantalla=PANTALLA_DETALLE;
  mostrarMensaje("ESTADO DEL SISTEMA",
    String("INA219: ")+(inaDisponible?"OK":"NO DETECTADO"),
    String("MICRO SD: ")+(sdDisponible?"OK":"NO DETECTADA"),
    "ESP32: OK");
}

void mostrarEstadoSensores() {
  pantallaAnterior=MENU_DIAGNOSTICO;
  pantalla=PANTALLA_DETALLE;
  mostrarMensaje("ESTADO SENSORES",
    String("INA219: ")+(inaDisponible?"OK":"NO DETECTADO"),
    "ZMPT101B: PENDIENTE",
    "ACS712: PENDIENTE");
}

void mostrarEstadoRele() {
  int r=seleccion;
  if (r<0 || r>3) return;
  pantallaAnterior=MENU_RELES;
  pantalla=PANTALLA_DETALLE;
  mostrarMensaje("PRUEBA DE RELE",
    "RELE: "+String(r+1),
    estadoRele[r]?"ESTADO: ACTIVADO":"ESTADO: APAGADO",
    "ENTER: VOLVER");
}

// ---------------- ENSAYOS: SOLO VISUALIZACION ----------------
void iniciarEnsayo() {
  apagarTodosLosReles();
  ensayoActivo=true;
  inicioEnsayo=millis();
  pantalla=PANTALLA_ENSAYO;
  mostrarEnsayo();
}

void mostrarEnsayo() {
  limpiarLCD();
  escribirLinea(0,modoEnsayo+" "+tipoEnsayo);
  if (tipoEnsayo=="DC") {
    if (inaDisponible) {
      escribirLinea(1,"TENSION: "+String(tensionDC,2)+" V");
      escribirLinea(2,"CORRIENTE: "+String(corrienteDC,3)+" A");
    } else {
      escribirLinea(1,"INA219 NO DETECTADO");
      escribirLinea(2,"SIN MEDICION DC");
    }
  } else {
    escribirLinea(1,"MEDICION AC");
    escribirLinea(2,"ZMPT101B PENDIENTE");
  }
  if (modoEnsayo=="CICLICO" || modoEnsayo=="DIRECTO") {
    unsigned long s=(millis()-inicioEnsayo)/1000;
    char b[21];
    snprintf(b,sizeof(b),"TIEMPO %02lu:%02lu:%02lu",s/3600,(s%3600)/60,s%60);
    escribirLinea(3,b);
  } else escribirLinea(3,"ENTER: DETENER");
}

void detenerEnsayo() {
  ensayoActivo=false;
  apagarTodosLosReles();
  pantalla=PANTALLA_RESULTADO;
  if (tipoEnsayo=="DC" && inaDisponible) {
    mostrarMensaje("ENSAYO DETENIDO",
      "TENSION: "+String(tensionDC,2)+" V",
      "CORRIENTE: "+String(corrienteDC,3)+" A",
      "ENTER: VOLVER");
  } else {
    mostrarMensaje("ENSAYO DETENIDO","MEDICION NO VALIDADA",
      "SIN RESULTADO FINAL","ENTER: VOLVER");
  }
}

// ---------------- SELECCION ----------------
void seleccionar() {
  switch (pantalla) {
    case MENU_PRINCIPAL:
      switch (seleccion) {
        case 0: entrarPantalla(MENU_TIPO); break;
        case 1: entrarPantalla(MENU_MODO); break;
        case 2: mostrarDetalle("WIFI"); break;
        case 3: entrarPantalla(MENU_AVANZADO); break;
        case 4: entrarPantalla(MENU_INFO); break;
      } break;

    case MENU_TIPO:
      if (seleccion==2) volver();
      else { tipoEnsayo=tipo[seleccion]; entrarPantalla(MENU_MODO); }
      break;

    case MENU_MODO:
      if (seleccion==4) volver();
      else { modoEnsayo=modos[seleccion]; entrarPantalla(MENU_MODO_ACCION); }
      break;

    case MENU_MODO_ACCION:
      if (seleccion==0) iniciarEnsayo();
      else if (seleccion==1) {
        pantalla=PANTALLA_CONFIG;
        mostrarMensaje("CONFIG. "+modoEnsayo,"PARAMETROS DEL MODO",
          "EDICION PENDIENTE","ENTER: VOLVER");
      } else volver();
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
      } break;

    case MENU_CALIBRACION:
      if (seleccion==5) volver(); else mostrarDetalle(calibracion[seleccion]);
      break;

    case MENU_GPIO:
      if (seleccion==2) volver(); else mostrarDetalle(gpio[seleccion]);
      break;

    case MENU_DIAGNOSTICO:
      switch (seleccion) {
        case 0: mostrarDetalle("DIAGNOSTICO ESP32"); break;
        case 1: mostrarEstadoSensores(); break;
        case 2: mostrarDetalle("ADS1115"); break;
        case 3: entrarPantalla(MENU_RELES); break;
        case 4:
          pantallaAnterior=MENU_DIAGNOSTICO;
          pantalla=PANTALLA_DETALLE;
          if (!sdDisponible) mostrarMensaje("DIAGNOSTICO MICRO SD","NO DETECTADA","REVISAR CONEXIONES","ENTER: VOLVER");
          else mostrarMensaje("DIAGNOSTICO MICRO SD","TARJETA DETECTADA",
            probarEscrituraLecturaSD()?"LECTURA/ESCRITURA OK":"ERROR DE PRUEBA","ENTER: VOLVER");
          break;
        case 5: mostrarDetalle("DIAGNOSTICO WIFI"); break;
        case 6: iniciarMicroSD(); iniciarINA219(); mostrarEstadoSistema(); break;
        case 7: volver(); break;
      } break;

    case MENU_RELES:
      if (seleccion==4) { apagarTodosLosReles(); volver(); }
      else { cambiarEstadoRele(seleccion); mostrarEstadoRele(); }
      break;

    case MENU_TECNICA:
      if (seleccion==5) volver(); else mostrarDetalle(tecnica[seleccion]);
      break;

    case MENU_MEMORIA:
      if (seleccion==4) volver(); else mostrarDetalle(memoria[seleccion]);
      break;

    case MENU_RESTAURAR:
      if (seleccion==3) volver();
      else {
        pantallaAnterior=MENU_RESTAURAR;
        pantalla=PANTALLA_DETALLE;
        mostrarMensaje("RESTAURAR AJUSTES","FUNCION NO ACTIVADA",
          "PROTEGER CALIBRACION","ENTER: VOLVER");
      } break;

    case MENU_INFO_TECNICA:
      if (seleccion==3) volver(); else mostrarDetalle(infoTecnica[seleccion]);
      break;

    case MENU_INFO:
      if (seleccion==0) {
        pantallaAnterior=MENU_INFO; pantalla=PANTALLA_DETALLE;
        mostrarMensaje("PROBADOR DC V4","CONTROL: ESP32","LCD: 20X4 I2C","ENTER: VOLVER");
      } else if (seleccion==1) {
        pantallaAnterior=MENU_INFO; pantalla=PANTALLA_DETALLE;
        mostrarMensaje("PROBADOR DC V4","FIRMWARE: 4.0.0","ESP32 WROOM-32","ENTER: VOLVER");
      } else if (seleccion==2) mostrarEstadoSistema();
      else volver();
      break;

    case PANTALLA_ENSAYO: detenerEnsayo(); break;
    case PANTALLA_CONFIG: case PANTALLA_DETALLE: case PANTALLA_RESULTADO:
      volver(); break;
  }
}

// ---------------- JOYSTICK ----------------
void moverSeleccion(int direccion) {
  if (pantalla==PANTALLA_ENSAYO || pantalla==PANTALLA_CONFIG ||
      pantalla==PANTALLA_DETALLE || pantalla==PANTALLA_RESULTADO) return;

  seleccion+=direccion;
  if (seleccion<0) seleccion=cantidadOpciones-1;
  if (seleccion>=cantidadOpciones) seleccion=0;
  actualizarMenu();
}

void leerJoystick() {
  if (millis()-ultimoMovimiento>220) {
    int y=analogRead(JOY_Y);
    if (y<1000) { moverSeleccion(-1); ultimoMovimiento=millis(); }
    else if (y>3000) { moverSeleccion(1); ultimoMovimiento=millis(); }
  }

  bool boton=digitalRead(JOY_SW);
  if (boton==LOW && botonAnterior==HIGH && millis()-ultimoBoton>250) {
    ultimoBoton=millis();
    seleccionar();
  }
  botonAnterior=boton;
}

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);
  pinMode(JOY_SW,INPUT_PULLUP);
  analogReadResolution(12);

  iniciarReles();

  Wire.begin(SDA_LCD,SCL_LCD);
  delay(300);

  if (!detectarLCD()) {
    Serial.println("LCD NO DETECTADO");
    while (true) { apagarTodosLosReles(); delay(1000); }
  }

  lcd=new LiquidCrystal_I2C(lcdAddress,20,4);
  lcd->init();
  lcd->backlight();
  lcdDisponible=true;

  iniciarINA219();
  iniciarMicroSD();

  mostrarMensaje("PROBADOR DC V4","INICIANDO SISTEMA",
    "ESP32 WROOM-32","RELES: APAGADOS");
  delay(1800);

  pantalla=MENU_PRINCIPAL;
  seleccion=0;
  actualizarMenu();

  Serial.println("PROBADOR DC V4 INICIADO");
  Serial.printf("LCD I2C: 0x%02X\n",lcdAddress);
  Serial.println("GPIO RELES: 16,17,26,27");
}

// ---------------- LOOP ----------------
void loop() {
  leerJoystick();
  leerINA219();

  if (pantalla==PANTALLA_ENSAYO && ensayoActivo) {
    static unsigned long ultimaActualizacion=0;
    if (millis()-ultimaActualizacion>=500) {
      ultimaActualizacion=millis();
      mostrarEnsayo();
    }
    // Ningun rele se activa automaticamente durante ensayos.
  }
}
