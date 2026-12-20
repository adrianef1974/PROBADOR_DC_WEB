/*
  PROBADOR AC/DC V4.0.3 - MODULO 03
  Configuracion de AUTOMATICO, MANUAL, CICLICO y DIRECTO.
  Integra limites absolutos AC/DC, tolerancias, INA219 solo para tension DC, ACS712 para corriente AC/DC
  y registro CSV. R1/R2 operan mediante secuencia de relés configurada.
*/
#include <Preferences.h>
#include <math.h>

static const char* const nombresModo[] = {"AUTOMATICO","MANUAL","CICLICO","DIRECTO"};
static const float LIMITE_TENSION_AC = 60.0f; // Nuevo maximo permitido para ensayos AC (60 VCA).
static const float LIMITE_TENSION_DC = 26.0f;
static const float LIMITE_CORRIENTE_ENSAYO_A = 2.0f; // Limite inicial conservador; no representa el maximo del ACS712.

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

  // No volver a leer sensores desde el registrador: las lecturas se
  // actualizan en el ciclo de ensayo y se reutilizan para el CSV.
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
    const char* const autoOp[]={"TENSION NOMINAL","TOLERANCIA (%)","CORRIENTE MAXIMA","GUARDAR","VOLVER"};
    const char* const manualOp[]={"TENSION MINIMA","TENSION MAXIMA","TOLERANCIA (%)","CORRIENTE MINIMA","CORRIENTE MAXIMA","GUARDAR","VOLVER"};
    const char* const ciclicoOp[]={"TIEMPO TOTAL","TIEMPO ON","TIEMPO OFF","TENSION MINIMA","TENSION MAXIMA","CORRIENTE MINIMA","CORRIENTE MAXIMA","TEMPERATURA MAX.","INTERVALO REGISTRO","GUARDAR","VOLVER"};
    const char* const directoOp[]={"TIEMPO TOTAL","TENSION MINIMA","TENSION MAXIMA","CORRIENTE MINIMA","CORRIENTE MAXIMA","TEMPERATURA MAX.","INTERVALO REGISTRO","GUARDAR","VOLVER"};
    int n=-1;
    if(modo==0)n=menuLista("CONFIG. AUTOMATICO",autoOp,5);
    if(modo==1)n=menuLista("CONFIG. MANUAL",manualOp,7);
    if(modo==2)n=menuLista("CONFIG. CICLICO",ciclicoOp,11);
    if(modo==3)n=menuLista("CONFIG. DIRECTO",directoOp,9);

    bool guardar=false, volver=false;
    if(modo==0){
      if(n==0)cfgEnsayo[modo].tensionNominal=editarDecimal("TENSION NOMINAL",cfgEnsayo[modo].tensionNominal,0.01f,limiteTensionActual(),"V");
      else if(n==1)cfgEnsayo[modo].toleranciaPct=editarDecimal("TOLERANCIA (%)",cfgEnsayo[modo].toleranciaPct,0.5f,50.0f,"%");
      else if(n==2)cfgEnsayo[modo].corrienteMax=editarDecimal("CORRIENTE MAXIMA",cfgEnsayo[modo].corrienteMax,0.01f,LIMITE_CORRIENTE_ENSAYO_A,"A");
      else if(n==3)guardar=true; else if(n==4)volver=true;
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
  if (filaSD.activo) {
    if (isfinite(v)) filaSD.tension = v;
    if (isfinite(a)) filaSD.corriente = a;
    if (isfinite(t)) filaSD.temperatura = t;
  }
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
  if (modo >= 2 && filaSD.activo) {
    float tFinal = leerTemperaturaC();
    if (isfinite(tFinal)) filaSD.temperatura = tFinal;
  }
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
    // La corriente es una proteccion independiente, no un criterio de aprobacion.
    if (!isfinite(a) || a > c.corrienteMax || a > LIMITE_CORRIENTE_ENSAYO_A) {
      activarRelesCarga(false);
      registrarSD("AUTOMATICO","CANCELADA","OFF",prueba,
                  String("PRUEBA ")+numeroPrueba+
                  (isfinite(a) ? ";SOBRECORRIENTE" : ";FALLO ACS712"));
      modoActualWeb = "SIN ENSAYO";
      return false;
    }
    // AUTOMATICO decide exclusivamente por tension nominal y tolerancia.
    bool aprobado=isfinite(v)&&v>=vmin&&v<=vmax&&
                  v<=limiteTensionActual();
    if (aprobado) aprobados++;
    if (filaSD.activo) {
      if (isfinite(v)) filaSD.tension = v;
      if (isfinite(a)) filaSD.corriente = a;
    }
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
      if (modo >= 2 && filaSD.activo) {
        float tRegistro = leerTemperaturaC();
        if (isfinite(tRegistro)) filaSD.temperatura = tRegistro;
      }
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
