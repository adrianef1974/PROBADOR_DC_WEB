static void menuModo() {
  const char* const op[] = {"AUTOMATICO","MANUAL","CICLICO","DIRECTO","VOLVER"};
  int n = menuLista("MODO",op,5);
  if(n>=0 && n<=3) menuEnsayos((byte)n);
}

void menuPrincipal() {
  const char* const op[] = {"TIPO DE ENSAYO","MODO","WIFI","CONFIGURACION","INFO"};
  int n = menuLista("MENU PRINCIPAL",op,5);
  switch(n) {
    case 0: menuSeleccionACDC(); break;
    case 1: menuModo(); break;
    case 2: menuWifi(); break;
    case 3: menuConfiguracion(); break;
    case 4: menuInfo(); break;
  }
}
