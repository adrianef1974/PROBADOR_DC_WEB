void menuWifi() {
  const char* const op[] = {"ESCANEAR REDES", "REDES GUARDADAS", "MODO AP EMERGENCIA", "VOLVER"};
  int n = menuLista("WIFI", op, 4);
  if (n == 0) {
    WiFi.mode(WIFI_STA);
    int total = WiFi.scanNetworks();
    String s = total < 0 ? "ERROR DE ESCANEO" : String(total) + " RED(ES)";
    mensaje("ESCANEO TERMINADO", s.c_str());
    WiFi.scanDelete();
  } else if (n == 1) mensaje("REDES GUARDADAS", "PENDIENTE");
  else if (n == 2) mensaje("MODO AP EMERGENCIA", "PENDIENTE");
}
