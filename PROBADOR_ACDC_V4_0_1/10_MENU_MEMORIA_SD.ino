// SISTEMA Y MEMORIA - informacion de recursos del ESP32
// No modifica configuraciones ni activa salidas.

static String memoriaEnKB(uint32_t bytes) {
  return String(bytes / 1024) + " KB";
}

static String memoriaEnMB(uint32_t bytes) {
  return String(bytes / (1024UL * 1024UL)) + " MB";
}

static void mostrarPaginaMemoriaESP32(byte pagina) {
  if (lcdOK) {
    lcd->clear();
    escribirLinea(0, "MEMORIA DEL ESP32");

    if (pagina == 0) {
      escribirLinea(1, "RAM LIBRE: " + memoriaEnKB(ESP.getFreeHeap()));
      escribirLinea(2, "RAM MINIMA: " + memoriaEnKB(ESP.getMinFreeHeap()));
      escribirLinea(3, "SW: SIGUIENTE");
    } else if (pagina == 1) {
      escribirLinea(1, "FLASH: " + memoriaEnMB(ESP.getFlashChipSize()));
      escribirLinea(2, "PROGRAMA: " + memoriaEnKB(ESP.getSketchSize()));
      escribirLinea(3, "LIBRE OTA: " + memoriaEnKB(ESP.getFreeSketchSpace()));
    } else {
      uint32_t psram = ESP.getPsramSize();
      escribirLinea(1, psram ? "PSRAM: " + memoriaEnKB(psram) : "PSRAM: NO DISPONIBLE");
      escribirLinea(2, sdOK ? "MICRO SD: DETECTADA" : "MICRO SD: NO DISPONIBLE");
      escribirLinea(3, "SW: VOLVER");
    }
  } else {
    Serial.println("\n===== MEMORIA ESP32 =====");
    Serial.printf("RAM libre: %u bytes\n", ESP.getFreeHeap());
    Serial.printf("RAM minima libre: %u bytes\n", ESP.getMinFreeHeap());
    Serial.printf("Flash instalada: %u bytes\n", ESP.getFlashChipSize());
    Serial.printf("Programa: %u bytes\n", ESP.getSketchSize());
    Serial.printf("Espacio libre OTA: %u bytes\n", ESP.getFreeSketchSpace());
    Serial.printf("PSRAM: %u bytes\n", ESP.getPsramSize());
    Serial.printf("MicroSD: %s\n", sdOK ? "DETECTADA" : "NO DISPONIBLE");
    Serial.println("=========================\n");
    return;
  }

  while (digitalRead(PIN_SW) == LOW) delay(10);
  while (true) {
    atenderServidorWeb();
    if (digitalRead(PIN_SW) == LOW) {
      delay(180);
      while (digitalRead(PIN_SW) == LOW) delay(10);
      if (pagina >= 2) return;
      pagina++;
      mostrarPaginaMemoriaESP32(pagina);
      return;
    }
    delay(10);
  }
}

void menuMemoria() {
  const char* const op[] = {
    "ESTADO SD",
    "MEMORIA ESP32",
    "REGISTROS",
    "ADMINISTRAR SD",
    "COPIA DE SEGURIDAD",
    "VOLVER"
  };

  int n = menuLista("SISTEMA Y MEMORIA", op, 6);

  if (n == 0) {
    mensaje("MICRO SD", sdOK ? "DETECTADA" : "NO DISPONIBLE");
  } else if (n == 1) {
    mostrarPaginaMemoriaESP32(0);
  } else if (n != 5) {
    mensaje("SISTEMA Y MEMORIA", "PENDIENTE DE MODULO");
  }
}
