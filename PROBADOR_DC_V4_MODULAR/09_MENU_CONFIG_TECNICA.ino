void menuConfigTecnica() {
  const char* const op[] = {"LIMITES TENSION DC", "LIMITES CORRIENTE DC", "LIMITES TENSION AC", "LIMITES CORRIENTE AC", "LIMITES TEMPERATURA", "TIEMPOS", "GUARDAR", "VOLVER"};
  int n = menuLista("CONFIG. TECNICA", op, 8);
  if (n != 7) mensaje("CONFIG. TECNICA", "PENDIENTE DE MODULO");
}
