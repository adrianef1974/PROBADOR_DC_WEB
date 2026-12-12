/*
  PROBADOR AC/DC V4.0.1 - MODULO 03
  Configuracion de AUTOMATICO, MANUAL, CICLICO y DIRECTO.
  Integra limites absolutos AC/DC, tolerancias, INA219 solo para tension DC, ACS712 para corriente AC/DC
  y registro CSV. R1/R2 permanecen bloqueados por seguridad.
*/
#include <Preferences.h>
#include <math.h>

static const char* const nombresModo[] = {"AUTOMATICO","MANUAL","CICLICO","DIRECTO"};
static const float LIMITE_TENSION_AC = 12.4f;
static const float LIMITE_TENSION_DC = 26.0f;
static const float LIMITE_CORRIENTE_ENSAYO_A = 2.0f; // Limite inicial conservador; no representa el maximo del ACS712.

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

static void registrarSD(const String& modo, const String& evento,
                        const String& estadoCarga, uint32_t tiempoModoSeg,
                        const String& detalle = "") {
  if (!sdOK) return;
  String carpeta = carpetaModoSD(modo);
  if (!carpeta.length()) return;
  if (!SD.exists("/REGISTROS")) SD.mkdir("/REGISTROS");
  if (!SD.exists(carpeta.c_str())) SD.mkdir(carpeta.c_str());

  if (evento == "INICIO" || archivoEnsayoSD.length() == 0 || modoArchivoSD != modo) {
    archivoEnsayoSD = carpeta + "/ENSAYO_" + String(millis()) + ".csv";
    modoArchivoSD = modo;
  }

  File archivo = SD.open(archivoEnsayoSD.c_str(), FILE_APPEND);
  if (!archivo) {
    Serial.println("MICROSD: ERROR ABRIENDO ARCHIVO");
    sdOK = false;
    archivoEnsayoSD = "";
    modoArchivoSD = "";
    return;
  }
  if (archivo.size() == 0) {
    archivo.println("tiempo_ms,modo,evento,tipo,tension_V,corriente_A,temperatura_C,estado,tiempo_s,detalle");
  }

  float v = leerTensionActualV();
  float a = leerCorrienteACS_A();
  float t = leerTemperaturaLM35C();
  archivo.print(millis()); archivo.print(',');
  archivo.print(modo); archivo.print(',');
  archivo.print(evento); archivo.print(',');
  archivo.print(tipoMedicion); archivo.print(',');
  if (isfinite(v)) archivo.print(v, 3); else archivo.print("NO DISPONIBLE");
  archivo.print(',');
  if (isfinite(a)) archivo.print(a, 4); else archivo.print("NO DISPONIBLE");
  archivo.print(",");
  if (isfinite(t)) archivo.print(t, 2); else archivo.print("NO DISPONIBLE");
  archivo.print(",");
  archivo.print(estadoCarga); archivo.print(',');
  archivo.print(tiempoModoSeg); archivo.print(',');
  String d = detalle; d.replace(',', ';'); d.replace('\n', ' '); d.replace('\r', ' ');
  archivo.println(d);
  archivo.close();

  if (evento == "FIN") {
    archivoEnsayoSD = "";
    modoArchivoSD = "";
  }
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

static ConfigModoEnsayo valoresIniciales(byte modo) {
  ConfigModoEnsayo c = {};
  c.tensionNominal = 12.0f;
  c.toleranciaPct = (tipoMedicion == "AC") ? 3.0f : 5.0f;
  c.tensionMin = 10.0f;
  c.tensionMax = (tipoMedicion == "AC") ? LIMITE_TENSION_AC : LIMITE_TENSION_DC;
  c.corrienteMin = 0.0f;
  c.corrienteMax = 2.0f;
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
  return c;
}

static void cargarConfigModo(byte modo) {
  cfgEnsayo[modo] = valoresIniciales(modo);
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

static float editarDecimal(const char* titulo, float actual,
                           float paso, float maximo, const char* unidad) {
  float valor = actual;
  if (!isfinite(valor) || valor < 0) valor = 0;
  bool redibujar = true;
  while (true) {
    atenderServidorWeb();
    if (redibujar) {
      escribirLinea(0, titulo);
      escribirLinea(1, "VALOR: " + String(valor, 2) + " " + unidad);
      escribirLinea(2, "ARR/ABA: CAMBIAR");
      escribirLinea(3, "SW: GUARDAR");
      redibujar = false;
    }
    int y = analogRead(PIN_VRY);
    if (y < 1100) { valor += paso; if (valor > maximo) valor = maximo; redibujar=true; delay(160); }
    else if (y > 3000) { valor -= paso; if (valor < 0) valor=0; redibujar=true; delay(160); }
    if (digitalRead(PIN_SW) == LOW) {
      delay(40);
      while (digitalRead(PIN_SW) == LOW) { atenderServidorWeb(); delay(5); }
      return valor;
    }
  }
}

static uint32_t editarTiempo(const char* titulo, uint32_t actual) {
  uint32_t valor = actual;
  bool redibujar = true;
  while (true) {
    atenderServidorWeb();
    if (redibujar) {
      escribirLinea(0, titulo);
      escribirLinea(1, formatoTiempo(valor));
      escribirLinea(2, "ARR/ABA: +/- 1 SEG");
      escribirLinea(3, "SW: GUARDAR");
      redibujar = false;
    }
    int y=analogRead(PIN_VRY);
    if(y<1100){if(valor<86400UL)valor++;redibujar=true;delay(120);}
    else if(y>3000){if(valor>0)valor--;redibujar=true;delay(120);}
    if(digitalRead(PIN_SW)==LOW){
      delay(40);
      while(digitalRead(PIN_SW)==LOW){atenderServidorWeb();delay(5);}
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
  if (modo != 0) {
    if (!isfinite(c.corrienteMin) || !isfinite(c.corrienteMax) ||
        c.corrienteMin < 0 || c.corrienteMax <= c.corrienteMin ||
        c.corrienteMax > LIMITE_CORRIENTE_ENSAYO_A) {
      motivo = "RANGO CORRIENTE INVALIDO"; return false;
    }
  }
  if (modo >= 2) {
    if (c.temperaturaMax != 0 && !lm35OK) { motivo = "LM35 NO DISPONIBLE"; return false; }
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
    const char* const autoOp[]={"TENSION NOMINAL","TOLERANCIA (%)","GUARDAR","VOLVER"};
    const char* const manualOp[]={"TENSION MINIMA","TENSION MAXIMA","TOLERANCIA (%)","CORRIENTE MINIMA","CORRIENTE MAXIMA","GUARDAR","VOLVER"};
    const char* const ciclicoOp[]={"TIEMPO TOTAL","TIEMPO ON","TIEMPO OFF","TENSION MINIMA","TENSION MAXIMA","CORRIENTE MINIMA","CORRIENTE MAXIMA","TEMPERATURA MAX.","INTERVALO REGISTRO","GUARDAR","VOLVER"};
    const char* const directoOp[]={"TIEMPO TOTAL","TENSION MINIMA","TENSION MAXIMA","CORRIENTE MINIMA","CORRIENTE MAXIMA","TEMPERATURA MAX.","INTERVALO REGISTRO","GUARDAR","VOLVER"};
    int n=-1;
    if(modo==0)n=menuLista("CONFIG. AUTOMATICO",autoOp,4);
    if(modo==1)n=menuLista("CONFIG. MANUAL",manualOp,7);
    if(modo==2)n=menuLista("CONFIG. CICLICO",ciclicoOp,11);
    if(modo==3)n=menuLista("CONFIG. DIRECTO",directoOp,9);

    bool guardar=false, volver=false;
    if(modo==0){
      if(n==0)cfgEnsayo[modo].tensionNominal=editarDecimal("TENSION NOMINAL",cfgEnsayo[modo].tensionNominal,0.01f,limiteTensionActual(),"V");
      else if(n==1)cfgEnsayo[modo].toleranciaPct=editarDecimal("TOLERANCIA (%)",cfgEnsayo[modo].toleranciaPct,0.5f,50.0f,"%");
      else if(n==2)guardar=true; else if(n==3)volver=true;
    } else if(modo==1){
      if(n==0)cfgEnsayo[modo].tensionMin=editarDecimal("TENSION MINIMA",cfgEnsayo[modo].tensionMin,0.01f,limiteTensionActual(),"V");
      else if(n==1)cfgEnsayo[modo].tensionMax=editarDecimal("TENSION MAXIMA",cfgEnsayo[modo].tensionMax,0.01f,limiteTensionActual(),"V");
      else if(n==2)cfgEnsayo[modo].toleranciaPct=editarDecimal("TOLERANCIA (%)",cfgEnsayo[modo].toleranciaPct,0.5f,50.0f,"%");
      else if(n==3)cfgEnsayo[modo].corrienteMin=editarDecimal("CORRIENTE MINIMA",cfgEnsayo[modo].corrienteMin,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==4)cfgEnsayo[modo].corrienteMax=editarDecimal("CORRIENTE MAXIMA",cfgEnsayo[modo].corrienteMax,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==5)guardar=true; else if(n==6)volver=true;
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
      else if(n==9)guardar=true; else if(n==10)volver=true;
    } else {
      if(n==0)cfgEnsayo[modo].tiempoTotal=editarTiempo("TIEMPO TOTAL",cfgEnsayo[modo].tiempoTotal);
      else if(n==1)cfgEnsayo[modo].tensionMin=editarDecimal("TENSION MINIMA",cfgEnsayo[modo].tensionMin,0.01f,limiteTensionActual(),"V");
      else if(n==2)cfgEnsayo[modo].tensionMax=editarDecimal("TENSION MAXIMA",cfgEnsayo[modo].tensionMax,0.01f,limiteTensionActual(),"V");
      else if(n==3)cfgEnsayo[modo].corrienteMin=editarDecimal("CORRIENTE MINIMA",cfgEnsayo[modo].corrienteMin,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==4)cfgEnsayo[modo].corrienteMax=editarDecimal("CORRIENTE MAXIMA",cfgEnsayo[modo].corrienteMax,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==5)cfgEnsayo[modo].temperaturaMax=editarDecimal("TEMP. MAX (0=OFF)",cfgEnsayo[modo].temperaturaMax,1.0f,120.0f,"C");
      else if(n==6)cfgEnsayo[modo].intervaloRegistro=editarTiempo("INTERVALO REGISTRO",cfgEnsayo[modo].intervaloRegistro);
      else if(n==7)guardar=true; else if(n==8)volver=true;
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

// Bloqueo permanente de potencia hasta validar sensores, pulsador,
// cableado, lampara serie, relays y etapa de carga en banco.
static void activarRelesCarga(bool activar) {
  (void)activar;
  digitalWrite(PIN_RELE_1,RELES_OFF);
  digitalWrite(PIN_RELE_2,RELES_OFF);
}

static bool solicitarParadaPorJoystick() {
  if(digitalRead(PIN_SW)!=LOW)return false;
  delay(35);
  if(digitalRead(PIN_SW)!=LOW)return false;
  while(digitalRead(PIN_SW)==LOW){atenderServidorWeb();delay(5);}
  delay(120);
  return true;
}

static void mostrarBloqueoEnsayo(byte modo,const String& motivo) {
  activarRelesCarga(false);
  registrarSD(String(nombresModo[modo]),"BLOQUEADO","OFF",0,motivo);
  mensaje("ENSAYO BLOQUEADO",motivo.c_str());
  mensaje("R1/R2 DESACTIVADOS","VALIDAR HARDWARE");
}

void menuEnsayos(byte modoInicial) {
  if(modoInicial>3)modoInicial=0;
  byte modo=modoInicial;
  modoActualWeb=String(nombresModo[modo]);
  while(true){
    cargarConfigModo(modo);
    const char* const op[]={"INICIAR","CONFIGURACION","VOLVER"};
    String titulo="MODO "+String(nombresModo[modo]);
    int n=menuLista(titulo.c_str(),op,3);
    if(n==2){activarRelesCarga(false);modoActualWeb="SIN ENSAYO";return;}
    if(n==1){configurarModo(modo);continue;}

    String motivo;
    if(!validarConfigModo(modo,motivo)){mostrarBloqueoEnsayo(modo,motivo);continue;}
    float esperadoMin,esperadoMax;
    rangoEsperadoModo(modo,esperadoMin,esperadoMax);
    if(tipoMedicion=="AC"){
      if(esperadoMax>LIMITE_TENSION_AC){mostrarBloqueoEnsayo(modo,"MAXIMO ZMPT: 12.4 V");continue;}
      if(!ads1115OK){mostrarBloqueoEnsayo(modo,"ADS1115 NO DISP.");continue;}
      if(!seleccionarRangoAC(esperadoMin,esperadoMax)){mostrarBloqueoEnsayo(modo,"FUERA DE RANGO ZMPT");continue;}
    }else{
      if(esperadoMax>LIMITE_TENSION_DC){mostrarBloqueoEnsayo(modo,"MAXIMO DC: 26 V");continue;}
      if(!ina219OK){mostrarBloqueoEnsayo(modo,"INA219 NO DISP.");continue;}
    }

    // Comprobacion previa de la tension real de entrada. Es una validacion
    // de software, NO sustituye proteccion fisica frente a sobretension.
    float tensionEntrada=leerTensionActualV();
    if(!isfinite(tensionEntrada)){mostrarBloqueoEnsayo(modo,"MEDICION NO DISP.");continue;}
    if(tensionEntrada>limiteTensionActual()){
      mostrarBloqueoEnsayo(modo,(tipoMedicion=="AC")?"SUPERA 12.4 VCA":"SUPERA 26 VCC");
      continue;
    }
    if(tensionEntrada<esperadoMin || tensionEntrada>esperadoMax){
      mostrarBloqueoEnsayo(modo,"TENSION FUERA RANGO");
      continue;
    }
    if(modo==0 && tipoMedicion=="DC" && !ina219OK){mostrarBloqueoEnsayo(modo,"INA219 NO DISP.");continue;}

    float corrienteEntrada=leerCorrienteACS_A();
    if(!isfinite(corrienteEntrada)){mostrarBloqueoEnsayo(modo,"ACS712 SIN CALIBRAR");continue;}

    // Interbloqueo de potencia conservado hasta validar en banco divisor ACS,
    // contactos R1/R2/R3, pulsador de seguridad y etapa de carga.
    String detalle="SENSORES OK; POTENCIA BLOQUEADA; V="+textoTensionActual()+"; I="+textoCorrienteActual();
    mostrarBloqueoEnsayo(modo,detalle);
    activarRelesCarga(false);
  }
}
