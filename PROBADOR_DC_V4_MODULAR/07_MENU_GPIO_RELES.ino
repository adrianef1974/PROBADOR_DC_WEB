void menuGPIO() {
  const char* const op[] = {"ESTADO DE GPIO", "CONFIGURAR SALIDAS", "VOLVER"};
  int n = menuLista("CONFIGURACION GPIO", op, 3);
  if (n == 0) mensaje("GPIO RELES", "SALIDAS EN HIGH");
  else if (n == 1) mensaje("CONFIG. SALIDAS", "PENDIENTE / BLOQUEADO");
  // Rele activo LOW: todos quedan apagados en HIGH. No se conmutan desde este menu.
}
