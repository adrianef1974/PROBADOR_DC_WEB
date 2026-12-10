void menuConfiguracion() {
  const char* const op[] = {"CALIBRACION", "CONFIG. GPIO", "DIAGNOSTICO", "CONFIG. TECNICA", "SISTEMA Y MEMORIA", "RESTAURAR AJUSTES", "INFORMACION TECNICA", "VOLVER"};
  int n = menuLista("CONFIGURACION", op, 8);
  switch (n) {
    case 0: menuCalibracion(); break;
    case 1: menuGPIO(); break;
    case 2: menuDiagnostico(); break;
    case 3: menuConfigTecnica(); break;
    case 4: menuMemoria(); break;
    case 5: menuRestaurar(); break;
    case 6: menuInfo(); break;
  }
}
