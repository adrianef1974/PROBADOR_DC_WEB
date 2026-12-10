void menuRestaurar() {
  const char* const op[] = {"CONFIG. ORIGINAL", "CALIBRACIONES", "TODO", "VOLVER"};
  int n = menuLista("RESTAURAR AJUSTES", op, 4);
  if (n != 3) mensaje("RESTAURACION", "NO IMPLEMENTADA");
  // Restauracion deshabilitada para evitar borrar calibraciones accidentalmente.
}
