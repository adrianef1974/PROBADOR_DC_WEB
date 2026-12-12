void menuDiagnostico() {
  const char* const op[] = {
    "ESP32", "INA219 TENSION", "ADS1115", "ACS712",
    "TEMPERATURA", "RELES", "MICRO SD", "WIFI",
    "REPETIR DIAGNOSTICO", "VOLVER"
  };
  int n = menuLista("DIAGNOSTICO", op, 10);
  if (n == 0) mensaje("ESP32 WROOM-32", "INICIADO");
  else if (n == 1) mensaje("INA219: TENSION DC", ina219OK ? "DETECTADO" : "NO DISPONIBLE");
  else if (n == 2) mensaje("ADS A0 ACS / A1 ZMPT", ads1115OK ? "DETECTADO 0x48" : "NO DISPONIBLE");
  else if (n == 3) {
    if (!ads1115OK) mensaje("ACS712", "ADS1115 NO DISP.");
    else if (!acsCeroValido) mensaje("ACS712", "CALIBRAR CERO");
    else if (!acsDivisorValidado) mensaje("ACS712", "CONFIGURAR DIVISOR");
    else mensaje("ACS712", "CONFIGURADO");
  }
  else if (n == 4) {
    float t = leerTemperaturaLM35C();
    if (isfinite(t)) {
      String valor = String(t, 1) + " C - ADS A2";
      mensaje("LM35 DETECTADO", valor.c_str());
    } else mensaje("LM35", "NO DISPONIBLE A2");
  }
  else if (n == 5) mensaje("R1:25 R2:26", "R3:16 R4:17");
  else if (n == 6) mensaje("MICRO SD", sdOK ? "DETECTADA" : "NO DISPONIBLE");
  else if (n == 7) mensaje("WIFI", WiFi.status() == WL_CONNECTED ? "CONECTADO" : "DESCONECTADO");
  else if (n == 8) mensaje("DIAGNOSTICO", "REPETIR AL REINICIAR");
}
