void menuDiagnostico() {
  const char* const op[] = {"ESP32", "SENSORES", "ADS1115", "RELES", "MICRO SD", "WIFI", "REPETIR DIAGNOSTICO", "VOLVER"};
  int n = menuLista("DIAGNOSTICO", op, 8);
  if (n == 0) mensaje("ESP32 WROOM-32", "INICIADO");
  else if (n == 1) mensaje("INA219: TENSION DC", ina219OK ? "DETECTADO" : "NO DISPONIBLE");
  else if (n == 2) mensaje("ADS A0 ACS / A1 ZMPT", ads1115OK ? "DETECTADO 0x48" : "NO DISPONIBLE");
  else if (n == 3) mensaje("R1:25 R2:26", "R3:16 R4:17");
  else if (n == 4) mensaje("MICRO SD", sdOK ? "DETECTADA" : "NO DISPONIBLE");
  else if (n == 5) mensaje("WIFI", WiFi.status() == WL_CONNECTED ? "CONECTADO" : "DESCONECTADO");
  else if (n == 6) mensaje("DIAGNOSTICO", "REPETIR AL REINICIAR");
}
