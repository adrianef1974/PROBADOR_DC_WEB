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
