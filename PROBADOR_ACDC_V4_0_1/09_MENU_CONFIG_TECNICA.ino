void menuConfigTecnica() {
  const char* const op[] = {
    "RANGOS Y FACTORES ZMPT",
    "LIMITES TENSION DC",
    "LIMITES CORRIENTE DC",
    "LIMITES TENSION AC",
    "LIMITES CORRIENTE AC",
    "LIMITES TEMPERATURA",
    "TIEMPOS",
    "GUARDAR",
    "VOLVER"
  };
  while (true) {
    int n = menuLista("CONFIG. TECNICA", op, 9);
    if (n == 8) return;
    if (n == 0) {
      menuConfigRangosZMPT();
    } else if (n == 7) {
      guardarConfigZmpt();
      mensaje("CONFIG. TECNICA", "CAMBIOS GUARDADOS");
    } else if (n == 1) {
      mensaje("LIMITE TENSION DC", "MAXIMO 26.00 V");
    } else if (n == 3) {
      mensaje("LIMITE TENSION AC", "MAXIMO 60.00 V");
    } else {
      mensaje("CONFIG. TECNICA", "PENDIENTE DE MODULO");
    }
  }
}
