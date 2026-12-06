void menuSeleccionACDC() {
  const char* const op[] = {"AC", "DC", "VOLVER"};
  int n = menuLista("SELECCION AC/DC", op, 3);
  if (n == 0) { tipoMedicion = "AC"; mensaje("TIPO SELECCIONADO", "AC"); }
  if (n == 1) { tipoMedicion = "DC"; mensaje("TIPO SELECCIONADO", "DC"); }
}
