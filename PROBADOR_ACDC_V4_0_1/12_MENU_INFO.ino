void menuInfo() {
  const char* const op[] = {"VERSION FIRMWARE", "ESTADO DEL SISTEMA", "INFORMACION TECNICA", "VOLVER"};
  int n = menuLista("INFO", op, 4);
  if (n == 0) mensaje("PROBADOR AC/DC", "VERSION 4.0.1");
  else if (n == 1) {
    String s1 = String("INA219 VDC: ") + (ina219OK ? "OK" : "NO DISP.");
    String s2 = String("ADS A0 ACS A1 ZMPT: ") + (ads1115OK ? "OK" : "NO DISP.");
    mensaje(s1.c_str(), s2.c_str());
  } else if (n == 2) mensaje("ESP32 WROOM-32", ads1115OK ? "R1-25 R2-26 R3-16 R4-17" : "ADS1115 NO DISP.");
}
