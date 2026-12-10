void menuInfo() {
  const char* const op[] = {"VERSION FIRMWARE", "ESTADO DEL SISTEMA", "INFORMACION TECNICA", "VOLVER"};
  int n = menuLista("INFO", op, 4);
  if (n == 0) mensaje("EQUIPO PROBADOR", "DC V4 - BASE MODULAR");
  else if (n == 1) {
    String s1 = String("INA219: ") + (ina219OK ? "OK" : "NO DISP.");
    String s2 = String("SD: ") + (sdOK ? "OK" : "NO DISP.");
    mensaje(s1.c_str(), s2.c_str());
  } else if (n == 2) mensaje("ESP32 WROOM-32", "LCD 20x4 / INA219");
}
