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
    } else {
      mensaje("CONFIG. TECNICA", "PENDIENTE DE MODULO");
    }
  }
}
