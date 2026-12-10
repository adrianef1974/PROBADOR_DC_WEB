void menuCalibracion() {
  const char* const op[] = {"TENSION DC", "TENSION AC", "CORRIENTE DC", "CORRIENTE AC", "TEMPERATURA", "VOLVER"};
  int n = menuLista("CALIBRACION", op, 6);
  if (n == 5) return;
  mensaje("CALIBRACION", "PENDIENTE DE MODULO");
  // No guardar coeficientes ficticios ni alterar calibraciones aprobadas.
}
