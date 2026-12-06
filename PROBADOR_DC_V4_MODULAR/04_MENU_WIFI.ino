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

void menuWifi() {
  const char* const op[] = {"ESCANEAR REDES", "REDES GUARDADAS", "MODO AP EMERGENCIA", "VOLVER"};
  int n = menuLista("WIFI", op, 4);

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
        String detalle = ssid;
        if (detalle.length() > 20) detalle = detalle.substring(0, 20);
        mensaje("RED SELECCIONADA", detalle.c_str());
      }
    }
    WiFi.scanDelete();
  } else if (n == 1) {
    mensaje("REDES GUARDADAS", "PENDIENTE");
  } else if (n == 2) {
    mensaje("MODO AP EMERGENCIA", "PENDIENTE");
  }
}
