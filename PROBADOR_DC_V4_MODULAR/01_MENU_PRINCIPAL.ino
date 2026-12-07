void menuPrincipal() {
  const char* const op[] = {"SELECCION AC/DC", "AUTOMATICO", "MANUAL", "CICLICO", "DIRECTO", "WIFI", "CONFIGURACION", "INFO"};
  int n = menuLista("MENU PRINCIPAL", op, 8);
  switch (n) {
    case 0: menuSeleccionACDC(); break;
    case 1: case 2: case 3: case 4: menuEnsayos((byte)(n - 1)); break;
    case 5: menuWifi(); break;
    case 6: menuConfiguracion(); break;
    case 7: menuInfo(); break;
  }
}
