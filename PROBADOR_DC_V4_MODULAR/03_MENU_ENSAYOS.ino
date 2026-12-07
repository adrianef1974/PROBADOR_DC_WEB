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
  uint32_t tiempoTotal;
  uint32_t tiempoOn;
  uint32_t tiempoOff;
  float temperaturaMax;
  uint32_t intervaloRegistro;
};

static ConfigModoEnsayo cfgEnsayo[4];
static Preferences prefsEnsayo;

static const char* const nombresModo[] = {
  "AUTOMATICO", "MANUAL", "CICLICO", "DIRECTO"
};

static void cargarConfigModo(byte modo) {
  String espacio = "modo" + String(modo);
  prefsEnsayo.begin("probador", true);
  cfgEnsayo[modo].tensionMax = prefsEnsayo.getFloat((espacio + "v").c_str(), 0.0f);
  cfgEnsayo[modo].corrienteMax = prefsEnsayo.getFloat((espacio + "a").c_str(), 0.0f);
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
    const char* const op[] = {"TENSION MAXIMA", "CORRIENTE MAX.", "VOLVER"};
    while (true) {
      int n = menuLista("CONFIG. LIMITE", op, 3);
      if (n == 2) return;
      editarParametro(modo, (byte)n);
    }
  }

  if (modo == 2) {
    const char* const op[] = {
      "TIEMPO TOTAL", "TIEMPO ENCENDIDO", "TIEMPO APAGADO",
      "TEMPERATURA MAX.", "INTERVALO REGISTRO", "VOLVER"
    };
    while (true) {
      int n = menuLista("CONFIG. CICLICO", op, 6);
      if (n == 5) return;
      editarParametro(modo, (byte)n);
    }
  }

  if (modo == 3) {
    const char* const op[] = {
      "TIEMPO TOTAL", "TEMPERATURA MAX.", "INTERVALO REGISTRO", "VOLVER"
    };
    while (true) {
      int n = menuLista("CONFIG. DIRECTO", op, 4);
      if (n == 3) return;
      editarParametro(modo, (byte)n);
    }
  }
}

// Lectura continua y antirrebote del pulsador hombre muerto.
// Solo informa el estado: NO inicia ensayos ni activa potencia.
static void esperarPulsadorManual() {
  pinMode(PIN_PULSADOR_MANUAL, INPUT_PULLUP);

  int ultimaLectura = digitalRead(PIN_PULSADOR_MANUAL);
  int estadoEstable = ultimaLectura;
  unsigned long instanteCambio = millis();

  auto mostrarEstado = [](int estado) {
    if (estado == PULSADOR_ACTIVO) {
      escribirLinea(0, "ENSAYO BLOQUEADO");
      escribirLinea(1, "FALTA VALIDAR");
      escribirLinea(2, "SENSORES - POTENCIA OFF");
      Serial.println("HOMBRE MUERTO: PULSADO - ENSAYO BLOQUEADO");
    } else {
      escribirLinea(0, "MODO MANUAL");
      escribirLinea(1, "MANTENER PULSADOR");
      escribirLinea(2, "GPIO13: LIBERADO");
      Serial.println("HOMBRE MUERTO: LIBERADO");
    }
    escribirLinea(3, "SW: VOLVER");
  };

  // Mostrar el estado inicial sin esperar a que haya un cambio.
  mostrarEstado(estadoEstable);

  while (true) {
    atenderServidorWeb();

    int lectura = digitalRead(PIN_PULSADOR_MANUAL);
    if (lectura != ultimaLectura) {
      ultimaLectura = lectura;
      instanteCambio = millis();
    }

    // Aceptar el nuevo estado solo despues de 35 ms estables.
    if (lectura != estadoEstable &&
        (millis() - instanteCambio) >= 35UL) {
      estadoEstable = lectura;
      mostrarEstado(estadoEstable);
    }

    // El joystick SW permite salir aunque el pulsador este presionado.
    if (digitalRead(PIN_SW) == LOW) {
      delay(35);
      if (digitalRead(PIN_SW) == LOW) {
        while (digitalRead(PIN_SW) == LOW) {
          atenderServidorWeb();
          delay(5);
        }
        delay(120);
        return;
      }
    }

    delay(5);
  }
}

static void mostrarBloqueoEnsayo(byte modo) {
  if (modo == 1) {
    esperarPulsadorManual();
    return;
  }

  mensaje("ENSAYO BLOQUEADO", "FALTA VALIDAR SENSORES");
  mensaje("POTENCIA DESACTIVADA", "SIN CARGA / MOSFET");
}

void menuEnsayos(byte modoInicial) {
  if (modoInicial > 3) modoInicial = 0;
  byte modo = modoInicial;

  while (true) {
    cargarConfigModo(modo);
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

    // Al solicitar INICIAR se aplican unicamente los reles de seleccion:
    // R3 define AC/DC y R4 queda en rango alto. R1 y R2 permanecen OFF.
    // El ensayo real sigue bloqueado hasta validar todos los sensores.
    prepararRelesModo();
    mostrarBloqueoEnsayo(modo);
    detenerRelesSeguro();
  }
}
