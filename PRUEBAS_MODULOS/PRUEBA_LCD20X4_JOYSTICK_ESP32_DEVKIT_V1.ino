/*
  PROBADOR DC V4 - PRUEBA VISUAL LCD 20x4 + JOYSTICK
  Placa: ESP32 DevKit V1 (ESP32-WROOM-32)
  Estado: PROTOTIPO DE INTERFAZ, NO ES FIRMWARE FINAL.

  IMPORTANTE:
  - No acciona relés ni salidas de potencia.
  - No mide tensión, corriente ni temperatura.
  - Los valores y estados mostrados son simulados.
  - El PIN avanzado, SD, sensores y Wi-Fi reales quedan pendientes.

  Conexiones:
  LCD I2C: SDA=21, SCL=22, VCC=5V, GND=GND
  Joystick: VRX=34, VRY=35, SW=32, VCC=3V3, GND=GND

  Biblioteca: LiquidCrystal_I2C
*/

#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

constexpr int PIN_SDA = 21;
constexpr int PIN_SCL = 22;
constexpr int PIN_JOY_X = 34;
constexpr int PIN_JOY_Y = 35;
constexpr int PIN_JOY_SW = 32;

LiquidCrystal_I2C* lcd = nullptr;

enum Screen : uint8_t {
  MAIN_MENU, TYPE_MENU, MODE_MENU, MODE_ACTION,
  ADV_MENU, CAL_MENU, GPIO_MENU, DIAG_MENU,
  TECH_MENU, MEMORY_MENU, RESTORE_MENU, TECHINFO_MENU,
  INFO_MENU, DETAIL_SCREEN, TEST_SCREEN, CONFIG_SCREEN,
  RESULT_SCREEN
};

struct MenuFrame { Screen screen; int index; };
MenuFrame history[8];
int historyTop = -1;

Screen screen = MAIN_MENU;
int selected = 0;
String testType = "DC";
String testMode = "AUTOMATICO";
String detailTitle = "";
bool testRunning = false;
unsigned long testStarted = 0;
unsigned long lastDraw = 0;
unsigned long lastMove = 0;
unsigned long lastButton = 0;
bool lastButtonState = HIGH;

const char* mainItems[] = {"TIPO DE ENSAYO","MODO","WIFI","CONFIGURACION","INFO"};
const char* typeItems[] = {"DC","AC","VOLVER"};
const char* modeItems[] = {"AUTOMATICO","MANUAL","CICLICO","DIRECTO","VOLVER"};
const char* actionItems[] = {"INICIAR","CONFIGURACION","VOLVER"};
const char* advItems[] = {"CALIBRACION","CONFIG. GPIO","DIAGNOSTICO","CONFIG. TECNICA","SISTEMA Y MEMORIA","RESTAURAR AJUSTES","INFORMACION TECNICA","VOLVER"};
const char* calItems[] = {"TENSION DC","TENSION AC","CORRIENTE DC","CORRIENTE AC","TEMPERATURA","VOLVER"};
const char* gpioItems[] = {"ESTADO DE GPIO","CONFIGURAR SALIDAS","VOLVER"};
const char* diagItems[] = {"ESP32","SENSORES","ADS1115","RELES","MICRO SD","WIFI","REPETIR DIAGNOSTICO","VOLVER"};
const char* techItems[] = {"LIMITES DC","LIMITES AC","TEMPERATURA","TIEMPOS","REGISTRO SD","VOLVER"};
const char* memoryItems[] = {"ESTADO DE MEMORIA","REGISTROS","ADMINISTRAR SD","COPIA DE SEGURIDAD","VOLVER"};
const char* restoreItems[] = {"CONFIG. ORIGINAL","CALIBRACIONES","RESTAURAR TODO","VOLVER"};
const char* techInfoItems[] = {"VERSION FIRMWARE","HARDWARE","SENSORES Y MODULOS","VOLVER"};
const char* infoItems[] = {"EQUIPO","VERSION","ESTADO DEL SISTEMA","VOLVER"};

void line(uint8_t row, String text) {
  if (!lcd) return;
  if (text.length() > 20) text.remove(20);
  while (text.length() < 20) text += ' ';
  lcd->setCursor(0, row);
  lcd->print(text);
}

void show4(String a, String b, String c, String d) {
  if (!lcd) return;
  lcd->clear();
  line(0, a); line(1, b); line(2, c); line(3, d);
}

void push(Screen next) {
  if (historyTop < 7) {
    history[++historyTop] = {screen, selected};
  }
  screen = next;
  selected = 0;
  draw();
}

void goBack() {
  if (testRunning) {
    testRunning = false; // detención simulada; no hay hardware de potencia conectado
  }
  if (historyTop >= 0) {
    MenuFrame f = history[historyTop--];
    screen = f.screen;
    selected = f.index;
  } else {
    screen = MAIN_MENU;
    selected = 0;
  }
  draw();
}

void menuData(const char*& title, const char**& items, int& count) {
  switch (screen) {
    case MAIN_MENU: title="MENU PRINCIPAL"; items=mainItems; count=5; break;
    case TYPE_MENU: title="TIPO DE ENSAYO"; items=typeItems; count=3; break;
    case MODE_MENU: title="SELECCION DE MODO"; items=modeItems; count=5; break;
    case MODE_ACTION: title=testMode.c_str(); items=actionItems; count=3; break;
    case ADV_MENU: title="CONFIG. AVANZADAS"; items=advItems; count=8; break;
    case CAL_MENU: title="CALIBRACION"; items=calItems; count=6; break;
    case GPIO_MENU: title="CONFIG. GPIO"; items=gpioItems; count=3; break;
    case DIAG_MENU: title="DIAGNOSTICO"; items=diagItems; count=8; break;
    case TECH_MENU: title="CONFIG. TECNICA"; items=techItems; count=6; break;
    case MEMORY_MENU: title="SISTEMA Y MEMORIA"; items=memoryItems; count=5; break;
    case RESTORE_MENU: title="RESTAURAR AJUSTES"; items=restoreItems; count=4; break;
    case TECHINFO_MENU: title="INFORMACION TECNICA"; items=techInfoItems; count=4; break;
    case INFO_MENU: title="INFO"; items=infoItems; count=4; break;
    default: title=""; items=nullptr; count=0; break;
  }
}

void drawMenu() {
  const char* title;
  const char** items;
  int count;
  menuData(title, items, count);
  if (!items) return;

  lcd->clear();
  line(0, title);
  int first = selected > 2 ? selected - 2 : 0;
  for (int row=0; row<3; row++) {
    int pos = first + row;
    if (pos < count) {
      String s = (pos == selected ? ">" : " ") + String(items[pos]);
      line(row+1, s);
    } else {
      line(row+1, "");
    }
  }
}

void drawDetail() {
  show4(detailTitle, "ESTADO: SIMULADO", "VALOR: --", "ENTER/VOLVER");
}

void drawTest() {
  unsigned long sec = (millis() - testStarted) / 1000;
  show4("MODO " + testMode + " " + testType,
        "TENSION: 12.15 V",
        "CORRIENTE: 2.50 A",
        "TIEMPO: " + String(sec) + " S");
}

void draw() {
  if (!lcd) return;
  switch (screen) {
    case DETAIL_SCREEN: drawDetail(); break;
    case TEST_SCREEN: drawTest(); break;
    case CONFIG_SCREEN:
      show4("CONFIG. " + testMode, "TENSION: 12.0 V", "CORRIENTE MAX: 10 A", "ENTER=GUARDAR"); break;
    case RESULT_SCREEN:
      show4("RESULTADO " + testMode, "ENSAYO 1: SIMULADO", "RESULTADO: SIMULADO", "ENTER/VOLVER"); break;
    default: drawMenu(); break;
  }
}

void detail(String title) {
  detailTitle = title;
  push(DETAIL_SCREEN);
}

void selectItem() {
  const char* title;
  const char** items;
  int count;
  menuData(title, items, count);
  if (!items || selected >= count) return;
  String choice = items[selected];

  switch (screen) {
    case MAIN_MENU:
      if (selected==0) push(TYPE_MENU);
      else if (selected==1) push(MODE_MENU);
      else if (selected==2) detail("WIFI");
      else if (selected==3) push(ADV_MENU);
      else push(INFO_MENU);
      break;

    case TYPE_MENU:
      if (choice=="VOLVER") goBack();
      else { testType=choice; push(MODE_MENU); }
      break;

    case MODE_MENU:
      if (choice=="VOLVER") goBack();
      else { testMode=choice; push(MODE_ACTION); }
      break;

    case MODE_ACTION:
      if (selected==0) {
        testRunning=true; testStarted=millis(); screen=TEST_SCREEN; draw();
      } else if (selected==1) {
        push(CONFIG_SCREEN);
      } else goBack();
      break;

    case ADV_MENU:
      if (selected==0) push(CAL_MENU);
      else if (selected==1) push(GPIO_MENU);
      else if (selected==2) push(DIAG_MENU);
      else if (selected==3) push(TECH_MENU);
      else if (selected==4) push(MEMORY_MENU);
      else if (selected==5) push(RESTORE_MENU);
      else if (selected==6) push(TECHINFO_MENU);
      else goBack();
      break;

    case CAL_MENU:
      if (choice=="VOLVER") goBack(); else detail(choice);
      break;
    case GPIO_MENU:
      if (choice=="VOLVER") goBack(); else detail(choice);
      break;
    case DIAG_MENU:
      if (choice=="VOLVER") goBack(); else detail(choice);
      break;
    case TECH_MENU:
      if (choice=="VOLVER") goBack(); else detail(choice);
      break;
    case MEMORY_MENU:
      if (choice=="VOLVER") goBack(); else detail(choice);
      break;
    case RESTORE_MENU:
      if (choice=="VOLVER") goBack();
      else detail("CONFIRMAR " + choice);
      break;
    case TECHINFO_MENU:
      if (choice=="VOLVER") goBack(); else detail(choice);
      break;

    case INFO_MENU:
      if (choice=="VOLVER") goBack();
      else if (choice=="EQUIPO") detail("PROBADOR DC V4 / ESP32");
      else if (choice=="VERSION") detail("VERSION 0.1.0*");
      else detail("ESTADO SIMULADO");
      break;

    case DETAIL_SCREEN:
      goBack();
      break;

    case CONFIG_SCREEN:
      show4("CAMBIOS GUARDADOS", "CORRECTAMENTE*", "SOLO SIMULACION", "ENTER/VOLVER");
      screen=DETAIL_SCREEN;
      detailTitle="GUARDADO SIMULADO";
      break;

    case TEST_SCREEN:
      testRunning=false;
      screen=RESULT_SCREEN;
      draw();
      break;

    case RESULT_SCREEN:
      goBack();
      break;

    default: break;
  }
}

void moveSelection(int direction) {
  const char* title;
  const char** items;
  int count;
  menuData(title, items, count);
  if (!items) return;
  selected += direction;
  if (selected < 0) selected = count-1;
  if (selected >= count) selected = 0;
  draw();
}

void readJoystick() {
  if (screen == TEST_SCREEN) {
    if (millis()-lastDraw >= 500) { lastDraw=millis(); drawTest(); }
  }

  if (millis()-lastMove >= 220) {
    int y = analogRead(PIN_JOY_Y);
    if (y < 900) { moveSelection(-1); lastMove=millis(); }
    else if (y > 3200) { moveSelection(1); lastMove=millis(); }
  }

  bool buttonState = digitalRead(PIN_JOY_SW);
  if (buttonState==LOW && lastButtonState==HIGH &&
      millis()-lastButton > 250) {
    lastButton=millis();
    selectItem();
  }
  lastButtonState=buttonState;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_JOY_SW, INPUT_PULLUP);
  analogReadResolution(12);
  Wire.begin(PIN_SDA, PIN_SCL);
  delay(250);

  uint8_t addressFound=0;
  for (uint8_t address=1; address<127; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission()==0 &&
        (address==0x27 || address==0x3F)) {
      addressFound=address;
      break;
    }
  }

  if (!addressFound) {
    Serial.println("LCD no detectado en 0x27 ni 0x3F.");
    while (true) delay(1000);
  }

  lcd = new LiquidCrystal_I2C(addressFound, 20, 4);
  lcd->init();
  lcd->backlight();

  show4("PROBADOR DC V4", "PRUEBA DE INTERFAZ", "ESP32 WROOM-32", "INICIANDO...");
  delay(1500);
  draw();

  Serial.print("LCD detectado en 0x");
  Serial.println(addressFound, HEX);
}

void loop() {
  readJoystick();
}
