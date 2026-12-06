void menuMemoria() {
  const char* const op[] = {"ESTADO", "REGISTROS", "ADMINISTRAR SD", "COPIA DE SEGURIDAD", "VOLVER"};
  int n = menuLista("SISTEMA Y MEMORIA", op, 5);
  if (n == 0) mensaje("MICRO SD", sdOK ? "DETECTADA" : "NO DISPONIBLE");
  else if (n != 4) mensaje("SISTEMA Y MEMORIA", "PENDIENTE DE MODULO");
}
