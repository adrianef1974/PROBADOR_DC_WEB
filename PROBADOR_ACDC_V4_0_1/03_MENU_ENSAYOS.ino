/*
  PROBADOR DC V4 - MODOS DE ENSAYO
  Revision: 2026-12-07
  Este modulo implementa navegacion y configuracion persistente.
  La etapa de potencia permanece BLOQUEADA hasta validar sensores,
  pulsador de seguridad y circuito de carga.
*/

#include <Preferences.h>

static const int PIN_PULSADOR_MANUAL = 13; // GPIO13: pulsador NA a GND, INPUT_PULLUP.
static const int PULSADOR_ACTIVO = LOW;

struct ConfigModoEnsayo {
  float tensionMax;
  float corrienteMax;
  float tensionEsperadaMin;
  float tensionEsperadaMax;
  uint32_t tiempoTotal;
  uint32_t tiempoOn;
  uint32_t tiempoOff;
  float temperaturaMax;
  uint32_t intervaloRegistro;
};

static ConfigModoEnsayo cfgEnsayo[4];
static Preferences prefsEnsayo;

// ================= REGISTRO POR ENSAYO EN MICROSD =================
// Estructura: /REGISTROS/<MODO>/ENSAYO_<millis>.csv
// Corriente y temperatura permanecen NO DISPONIBLE hasta validar sensores.
static String archivoEnsayoSD = "";
static String modoArchivoSD = "";
String modoActualWeb = "SIN ENSAYO";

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
  if (carpeta.length() == 0) return;
  if (!SD.exists("/REGISTROS")) SD.mkdir("/REGISTROS");
  if (!SD.exists(carpeta.c_str())) SD.mkdir(carpeta.c_str());

  if (evento == "INICIO" || archivoEnsayoSD.length() == 0 || modoArchivoSD != modo) {
    archivoEnsayoSD = carpeta + "/ENSAYO_" + String(millis()) + ".csv";
    modoArchivoSD = modo;
  }

  File archivo = SD.open(archivoEnsayoSD.c_str(), FILE_APPEND);
  if (!archivo) {
    Serial.println("MICROSD: ERROR ABRIENDO ARCHIVO DE ENSAYO");
    sdOK = false;
    archivoEnsayoSD = "";
    modoArchivoSD = "";
    return;
  }

  if (archivo.size() == 0) {
    archivo.println("tiempo_arranque_ms,modo,evento,tipo_medicion,tension_V,corriente_A,temperatura_C,estado_carga,tiempo_modo_s,detalle");
  }

  String tension = "NO DISPONIBLE";
  if (tipoMedicion == "DC" && ina219OK) {
    float v = ina219.getBusVoltage_V();
    if (!isnan(v) && !isinf(v)) tension = String(v, 3);
    else tension = "LECTURA_INVALIDA";
  } else if (tipoMedicion == "AC") {
    float v = leerTensionAC();
    if (isfinite(v)) tension = String(v, 3);
    else tension = "NO_DISPONIBLE";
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
  String detalleSeguro = detalle;
  detalleSeguro.replace(',', ';');
  detalleSeguro.replace('\n', ' ');
  detalleSeguro.replace('\r', ' ');
  archivo.println(detalleSeguro);
  archivo.close();

  if (evento == "FIN") {
    archivoEnsayoSD = "";
    modoArchivoSD = "";
  }
}
// Crea la estructura de carpetas al arrancar, solo si SD.begin() fue correcto.
void inicializarCarpetasRegistrosSD() {
  if (!sdOK) {
    Serial.println("MICROSD: NO DISPONIBLE");
    return;
  }

  if (!SD.exists("/REGISTROS") && !SD.mkdir("/REGISTROS")) {
    Serial.println("MICROSD: ERROR CREANDO /REGISTROS");
    sdOK = false;
    return;
  }

  const char* carpetas[] = {
    "/REGISTROS/AUTOMATICO",
    "/REGISTROS/MANUAL",
    "/REGISTROS/CICLICO",
    "/REGISTROS/DIRECTO"
  };

  for (byte i = 0; i < 4; i++) {
    if (!SD.exists(carpetas[i]) && !SD.mkdir(carpetas[i])) {
      Serial.print("MICROSD: ERROR CREANDO ");
      Serial.println(carpetas[i]);
      sdOK = false;
      return;
    }
  }

  Serial.println("MICROSD: CARPETAS DE REGISTROS LISTAS");
}
// ==================================================================


static const char* const nombresModo[] = {
  "AUTOMATICO", "MANUAL", "CICLICO", "DIRECTO"
};

static void cargarConfigModo(byte modo) {
  String espacio = "modo" + String(modo);
  prefsEnsayo.begin("probador", true);
  cfgEnsayo[modo].tensionMax = prefsEnsayo.getFloat((espacio + "v").c_str(), 0.0f);
  cfgEnsayo[modo].corrienteMax = prefsEnsayo.getFloat((espacio + "a").c_str(), 0.0f);
  cfgEnsayo[modo].tensionEsperadaMin = prefsEnsayo.getFloat((espacio + "emin").c_str(), 3.0f);
  cfgEnsayo[modo].tensionEsperadaMax = prefsEnsayo.getFloat((espacio + "emax").c_str(), 48.0f);
  cfgEnsayo[modo].tiempoTotal = prefsEnsayo.getUInt((espacio + "tt").c_str(), 0);
  cfgEnsayo[modo].tiempoOn = prefsEnsayo.getUInt((espacio + "on").c_str(), 0);
  cfgEnsayo[modo].tiempoOff = prefsEnsayo.getUInt((espacio + "off").c_str(), 0);
  cfgEnsayo[modo].temperaturaMax = prefsEnsayo.getFloat((espacio + "temp").c_str(), 0.0f);
  cfgEnsayo[modo].intervaloRegistro = prefsEnsayo.getUInt((espacio + "log").c_str(), 0);
  prefsEnsayo.end();
}

static void guardarConfigModo(byte modo) {
  String espacio = "modo" + String(modo);
  prefsEnsayo.begin("probador", false);
  prefsEnsayo.putFloat((espacio + "v").c_str(), cfgEnsayo[modo].tensionMax);
  prefsEnsayo.putFloat((espacio + "a").c_str(), cfgEnsayo[modo].corrienteMax);
  prefsEnsayo.putFloat((espacio + "emin").c_str(), cfgEnsayo[modo].tensionEsperadaMin);
  prefsEnsayo.putFloat((espacio + "emax").c_str(), cfgEnsayo[modo].tensionEsperadaMax);
  prefsEnsayo.putUInt((espacio + "tt").c_str(), cfgEnsayo[modo].tiempoTotal);
  prefsEnsayo.putUInt((espacio + "on").c_str(), cfgEnsayo[modo].tiempoOn);
  prefsEnsayo.putUInt((espacio + "off").c_str(), cfgEnsayo[modo].tiempoOff);
  prefsEnsayo.putFloat((espacio + "temp").c_str(), cfgEnsayo[modo].temperaturaMax);
  prefsEnsayo.putUInt((espacio + "log").c_str(), cfgEnsayo[modo].intervaloRegistro);
  prefsEnsayo.end();
}

static String formatoTiempo(uint32_t segundos) {
  uint32_t h = segundos / 3600UL;
  uint32_t m = (segundos % 3600UL) / 60UL;
  uint32_t s = segundos % 60UL;
  char buffer[16];
  snprintf(buffer, sizeof(buffer), "%02lu:%02lu:%02lu",
           (unsigned long)h, (unsigned long)m, (unsigned long)s);
  return String(buffer);
}

static void mostrarEditor(const char* titulo, float valor, const char* unidad) {
  if (!lcdOK) return;
  escribirLinea(0, titulo);
  String linea = "VALOR: " + String(valor, 1) + " " + unidad;
  escribirLinea(1, linea);
  escribirLinea(2, "ARR/ABA: CAMBIAR");
  escribirLinea(3, "SW: GUARDAR");
}

static float editarDecimal(const char* titulo, float actual,
                           float paso, float maximo, const char* unidad) {
  float valor = actual;
  if (valor < 0) valor = 0;
  bool redibujar = true;
  while (true) {
    atenderServidorWeb();
    if (redibujar) {
      if (lcdOK) mostrarEditor(titulo, valor, unidad);
      else {
        Serial.printf("%s: %.1f %s\n", titulo, valor, unidad);
      }
      redibujar = false;
    }

    int y = analogRead(PIN_VRY);
    if (y < 1100) {
      valor += paso;
      if (valor > maximo) valor = maximo;
      redibujar = true;
      delay(160);
    } else if (y > 3000) {
      valor -= paso;
      if (valor < 0) valor = 0;
      redibujar = true;
      delay(160);
    }

    if (digitalRead(PIN_SW) == LOW) {
      delay(40);
      while (digitalRead(PIN_SW) == LOW) {
        atenderServidorWeb();
        delay(5);
      }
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
    int y = analogRead(PIN_VRY);
    if (y < 1100) {
      if (valor < 86400UL) valor++;
      redibujar = true;
      delay(120);
    } else if (y > 3000) {
      if (valor > 0) valor--;
      redibujar = true;
      delay(120);
    }
    if (digitalRead(PIN_SW) == LOW) {
      delay(40);
      while (digitalRead(PIN_SW) == LOW) {
        atenderServidorWeb();
        delay(5);
      }
      return valor;
    }
  }
}

static void editarParametro(byte modo, byte parametro) {
  ConfigModoEnsayo &c = cfgEnsayo[modo];
  switch (modo) {
    case 0: // AUTOMATICO
    case 1: // MANUAL
      if (parametro == 0) {
        c.tensionMax = editarDecimal("TENSION MAXIMA", c.tensionMax, 0.1f, 1000.0f, "V");
      } else {
        c.corrienteMax = editarDecimal("CORRIENTE MAX.", c.corrienteMax, 0.1f, 1000.0f, "A");
      }
      break;

    case 2: // CICLICO
      if (parametro == 0) c.tiempoTotal = editarTiempo("TIEMPO TOTAL", c.tiempoTotal);
      if (parametro == 1) c.tiempoOn = editarTiempo("TIEMPO ENCENDIDO", c.tiempoOn);
      if (parametro == 2) c.tiempoOff = editarTiempo("TIEMPO APAGADO", c.tiempoOff);
      if (parametro == 3) c.temperaturaMax = editarDecimal("TEMP. MAXIMA (0=OFF)", c.temperaturaMax, 1.0f, 120.0f, "C");
      if (parametro == 4) c.intervaloRegistro = editarTiempo("INTERVALO REGISTRO", c.intervaloRegistro);
      break;

    case 3: // DIRECTO
      if (parametro == 0) c.tiempoTotal = editarTiempo("TIEMPO TOTAL", c.tiempoTotal);
      if (parametro == 1) c.temperaturaMax = editarDecimal("TEMP. MAXIMA (0=OFF)", c.temperaturaMax, 1.0f, 120.0f, "C");
      if (parametro == 2) c.intervaloRegistro = editarTiempo("INTERVALO REGISTRO", c.intervaloRegistro);
      break;
  }
  guardarConfigModo(modo);
  mensaje("CONFIGURACION", "GUARDADA");
}

static void configurarModo(byte modo) {
  cargarConfigModo(modo);
  if (modo == 0 || modo == 1) {
    const char* const op[] = {"RANGO AC MIN/MAX", "TENSION MAXIMA", "CORRIENTE MAX.", "VOLVER"};
    while (true) {
      int n = menuLista("CONFIG. LIMITE", op, 4);
      if (n == 3) return;
      if (n == 0) {
        cfgEnsayo[modo].tensionEsperadaMin = editarDecimal("AC ESPERADA MIN.", cfgEnsayo[modo].tensionEsperadaMin, 0.5f, 1000.0f, "V");
        cfgEnsayo[modo].tensionEsperadaMax = editarDecimal("AC ESPERADA MAX.", cfgEnsayo[modo].tensionEsperadaMax, 0.5f, 1000.0f, "V");
        guardarConfigModo(modo);
      } else editarParametro(modo, (byte)(n - 1));
    }
  }

  if (modo == 2) {
    const char* const op[] = {
      "RANGO AC MIN/MAX", "TIEMPO TOTAL", "TIEMPO ENCENDIDO", "TIEMPO APAGADO",
      "TEMPERATURA MAX.", "INTERVALO REGISTRO", "VOLVER"
    };
    while (true) {
      int n = menuLista("CONFIG. CICLICO", op, 7);
      if (n == 6) return;
      if (n == 0) {
        cfgEnsayo[modo].tensionEsperadaMin = editarDecimal("AC ESPERADA MIN.", cfgEnsayo[modo].tensionEsperadaMin, 0.5f, 1000.0f, "V");
        cfgEnsayo[modo].tensionEsperadaMax = editarDecimal("AC ESPERADA MAX.", cfgEnsayo[modo].tensionEsperadaMax, 0.5f, 1000.0f, "V");
        guardarConfigModo(modo);
      } else editarParametro(modo, (byte)(n - 1));
    }
  }

  if (modo == 3) {
    const char* const op[] = {
      "RANGO AC MIN/MAX", "TIEMPO TOTAL", "TEMPERATURA MAX.", "INTERVALO REGISTRO", "VOLVER"
    };
    while (true) {
      int n = menuLista("CONFIG. DIRECTO", op, 5);
      if (n == 4) return;
      if (n == 0) {
        cfgEnsayo[modo].tensionEsperadaMin = editarDecimal("AC ESPERADA MIN.", cfgEnsayo[modo].tensionEsperadaMin, 0.5f, 1000.0f, "V");
        cfgEnsayo[modo].tensionEsperadaMax = editarDecimal("AC ESPERADA MAX.", cfgEnsayo[modo].tensionEsperadaMax, 0.5f, 1000.0f, "V");
        guardarConfigModo(modo);
      } else editarParametro(modo, (byte)(n - 1));
    }
  }
}

// Lectura real de tension para la pantalla.
// INA219 solo mide DC. En AC se informa claramente que no corresponde usarlo.
static String textoTensionINA219() {
  if (tipoMedicion == "AC") {
    float v = leerTensionAC();
    if (!isfinite(v)) return "NO DISPONIBLE";
    return String(v, 2) + " V";
  }
  if (!ina219OK) return "NO DISPONIBLE";
  float v = ina219.getBusVoltage_V();
  if (isnan(v) || isinf(v)) return "LECTURA INVALIDA";
  return String(v, 2) + " V";
}

static void actualizarLineaTension() {
  escribirLinea(1, String("TENSION: ") + textoTensionINA219());
}

// Control coordinado de los dos reles de carga.
// R1 y R2 son activos en LOW. Esta activacion es SOLO de logica:
// no conectar potencia, fuente de ensayo ni carga real.
static void activarRelesCarga(bool activar) {
  (void)activar;
  // BLOQUEO DE SEGURIDAD V4.0.1: no activar R1/R2 hasta validar la etapa de potencia.
  digitalWrite(PIN_RELE_1, RELES_OFF);
  digitalWrite(PIN_RELE_2, RELES_OFF);
}

static bool solicitarParadaPorJoystick() {
  if (digitalRead(PIN_SW) != LOW) return false;
  delay(35);
  if (digitalRead(PIN_SW) != LOW) return false;
  while (digitalRead(PIN_SW) == LOW) {
    atenderServidorWeb();
    delay(5);
  }
  delay(120);
  return true;
}

// MANUAL: R1 y R2 activos mientras se mantiene apretado GPIO13.
// La pantalla actualiza tension continuamente; corriente queda NO DISPONIBLE
// hasta validar los ACS712. No se inventa un resultado de ensayo.
static void esperarPulsadorManual() {
  pinMode(PIN_PULSADOR_MANUAL, INPUT_PULLUP);
  activarRelesCarga(false);

  int ultimaLectura = digitalRead(PIN_PULSADOR_MANUAL);
  int estadoEstable = ultimaLectura;
  unsigned long instanteCambio = millis();
  const unsigned long inicioManual = millis();
  unsigned long ultimaPantalla = 0;
  bool alternarInfo = false;

  auto mostrarEstado = [](int estado) {
    escribirLinea(0, "MODO MANUAL");
    actualizarLineaTension();
    escribirLinea(2, (estado == PULSADOR_ACTIVO)
      ? "ESTADO: CARGA ON"
      : "ESTADO: CARGA OFF");
    escribirLinea(3, "SW: VOLVER");
  };

  activarRelesCarga(estadoEstable == PULSADOR_ACTIVO);
  registrarSD("MANUAL", "INICIO", estadoEstable == PULSADOR_ACTIVO ? "ON" : "OFF", 0, "MODO_HOMBRE_MUERTO");
  mostrarEstado(estadoEstable);
  while (true) {
    atenderServidorWeb();

    int lectura = digitalRead(PIN_PULSADOR_MANUAL);
    if (lectura != ultimaLectura) {
      ultimaLectura = lectura;
      instanteCambio = millis();
    }

    if (lectura != estadoEstable &&
        (millis() - instanteCambio) >= 35UL) {
      estadoEstable = lectura;
      activarRelesCarga(estadoEstable == PULSADOR_ACTIVO);
      registrarSD("MANUAL", "CAMBIO_ESTADO", estadoEstable == PULSADOR_ACTIVO ? "ON" : "OFF", (millis() - inicioManual) / 1000UL, "PULSADOR");
      mostrarEstado(estadoEstable);
      Serial.println(estadoEstable == PULSADOR_ACTIVO
        ? "MANUAL: R1=ON R2=ON" : "MANUAL: R1=OFF R2=OFF");
      ultimaPantalla = millis();
    }

    if (millis() - ultimaPantalla >= 1000UL) {
      ultimaPantalla = millis();
      actualizarLineaTension();
      registrarSD("MANUAL", "MUESTRA", estadoEstable == PULSADOR_ACTIVO ? "ON" : "OFF", (millis() - inicioManual) / 1000UL, "REGISTRO_PERIODICO_1S");
      alternarInfo = !alternarInfo;
      if (alternarInfo) {
        escribirLinea(2, "CORRIENTE: NO DISP.");
      } else {
        escribirLinea(2, (estadoEstable == PULSADOR_ACTIVO)
          ? "ESTADO: CARGA ON" : "ESTADO: CARGA OFF");
      }
    }

    if (solicitarParadaPorJoystick()) {
      activarRelesCarga(false);
      registrarSD("MANUAL", "FIN", "OFF", (millis() - inicioManual) / 1000UL, "DETENIDO_POR_JOYSTICK");
      return;
    }
    delay(3);
  }
}

// CICLICO: conmuta R1 y R2 según los tiempos ON/OFF configurados.
static void ejecutarCiclico() {
  const uint32_t total = cfgEnsayo[2].tiempoTotal;
  const uint32_t tiempoOn = cfgEnsayo[2].tiempoOn;
  const uint32_t tiempoOff = cfgEnsayo[2].tiempoOff;
  const uint32_t ciclo = tiempoOn + tiempoOff;

  if (total == 0 || ciclo == 0 || tiempoOn == 0) {
    activarRelesCarga(false);
    mensaje("CONFIGURAR CICLICO", "TIEMPOS ON/OFF");
    return;
  }

  const unsigned long inicio = millis();
  unsigned long ultimaPantalla = 0;
  unsigned long ultimoRegistro = inicio;
  const uint32_t intervaloLog = cfgEnsayo[2].intervaloRegistro == 0 ? 1UL : cfgEnsayo[2].intervaloRegistro;
  bool mostrarAyuda = false;
  registrarSD("CICLICO", "INICIO", "OFF", 0, "REGISTRO_INICIADO");
  while ((millis() - inicio) < (unsigned long)total * 1000UL) {
    atenderServidorWeb();
    const uint32_t transcurrido = (uint32_t)((millis() - inicio) / 1000UL);
    const bool faseON = (transcurrido % ciclo) < tiempoOn;
    activarRelesCarga(faseON);
    if (millis() - ultimoRegistro >= (unsigned long)intervaloLog * 1000UL) {
      ultimoRegistro = millis();
      registrarSD("CICLICO", "MUESTRA", faseON ? "ON" : "OFF", transcurrido, "REGISTRO_PERIODICO");
    }

    if (millis() - ultimaPantalla >= 500UL) {
      ultimaPantalla = millis();
      escribirLinea(0, "MODO CICLICO");
      actualizarLineaTension();
      escribirLinea(2, faseON ? "ESTADO: CARGA ON" : "ESTADO: CARGA OFF");
      mostrarAyuda = !mostrarAyuda;
      escribirLinea(3, mostrarAyuda
        ? String("TIEMPO: ") + formatoTiempo(transcurrido)
        : "SW: DETENER");
    }

    if (solicitarParadaPorJoystick()) break;
    delay(10);
  }
  activarRelesCarga(false);
  registrarSD("CICLICO", "FIN", "OFF", (millis() - inicio) / 1000UL, "FIN_O_DETENCION");
}

// DIRECTO: mantiene R1 y R2 activos durante el tiempo configurado.
static void ejecutarDirecto() {
  const uint32_t total = cfgEnsayo[3].tiempoTotal;
  if (total == 0) {
    activarRelesCarga(false);
    mensaje("CONFIGURAR DIRECTO", "TIEMPO TOTAL");
    return;
  }

  const unsigned long inicio = millis();
  unsigned long ultimaPantalla = 0;
  unsigned long ultimoRegistro = inicio;
  const uint32_t intervaloLog = cfgEnsayo[3].intervaloRegistro == 0 ? 1UL : cfgEnsayo[3].intervaloRegistro;
  bool mostrarAyuda = false;
  activarRelesCarga(true);
  registrarSD("DIRECTO", "INICIO", "ON", 0, "REGISTRO_INICIADO");
  while ((millis() - inicio) < (unsigned long)total * 1000UL) {
    atenderServidorWeb();
    const uint32_t transcurridoRegistro = (uint32_t)((millis() - inicio) / 1000UL);
    if (millis() - ultimoRegistro >= (unsigned long)intervaloLog * 1000UL) {
      ultimoRegistro = millis();
      registrarSD("DIRECTO", "MUESTRA", "ON", transcurridoRegistro, "REGISTRO_PERIODICO");
    }

    if (millis() - ultimaPantalla >= 500UL) {
      ultimaPantalla = millis();
      const uint32_t transcurrido = (uint32_t)((millis() - inicio) / 1000UL);
      escribirLinea(0, "MODO DIRECTO");
      actualizarLineaTension();
      escribirLinea(2, "ESTADO: CARGA ON");
      mostrarAyuda = !mostrarAyuda;
      escribirLinea(3, mostrarAyuda
        ? String("TIEMPO: ") + formatoTiempo(transcurrido)
        : "SW: DETENER");
    }

    if (solicitarParadaPorJoystick()) break;
    delay(10);
  }
  activarRelesCarga(false);
  registrarSD("DIRECTO", "FIN", "OFF", (millis() - inicio) / 1000UL, "FIN_O_DETENCION");
}

static void mostrarBloqueoEnsayo(byte modo) {
  (void)modo;
  activarRelesCarga(false);
  registrarSD("AUTOMATICO", "BLOQUEADO", "OFF", 0, "FALTA_VALIDAR_SENSORES");
  mensaje("AUTOMATICO BLOQUEADO", "FALTA VALIDAR SENSORES");
  mensaje("POTENCIA DESACTIVADA", "SIN CARGA CONECTADA");
}

void menuEnsayos(byte modoInicial) {
  if (modoInicial > 3) modoInicial = 0;
  byte modo = modoInicial;
  modoActualWeb = String(nombresModo[modo]);

  while (true) {
    cargarConfigModo(modo);
    modoActualWeb = String(nombresModo[modo]);
    const char* const op[] = {"INICIAR", "CONFIGURACION", "VOLVER"};
    String titulo = "MODO " + String(nombresModo[modo]);
    int n = menuLista(titulo.c_str(), op, 3);

    if (n == 2) {
      detenerRelesSeguro();
      return;
    }
    if (n == 1) {
      configurarModo(modo);
      continue;
    }

    // Seleccionar rango AC antes de iniciar. R1/R2 siguen bloqueados.
    prepararRelesModo();
    if (tipoMedicion == "AC") {
      if (!seleccionarRangoAC(cfgEnsayo[modo].tensionEsperadaMin, cfgEnsayo[modo].tensionEsperadaMax)) {
        mensaje("FUERA DE RANGO", "REVISAR CONFIG. AC");
        detenerRelesSeguro();
        continue;
      }
      if (!ads1115OK) {
        mensaje("ADS1115", "NO DISPONIBLE");
        detenerRelesSeguro();
        continue;
      }
    }

    // Las pruebas de potencia permanecen bloqueadas hasta validar hardware.
    if (modo == 0) {
      // AUTOMATICO sigue bloqueado hasta validar sensores.
      mostrarBloqueoEnsayo(modo);
    } else {
      activarRelesCarga(false);
      mensaje("ETAPA BLOQUEADA", "SIN ENSAYO DE CARGA");
    }

    detenerRelesSeguro();
  }
}
