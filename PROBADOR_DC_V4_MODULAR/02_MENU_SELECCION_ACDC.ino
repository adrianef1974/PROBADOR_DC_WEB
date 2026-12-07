void menuSeleccionACDC() {
  const char* const op[] = {"AC", "DC", "VOLVER"};
  int n = menuLista("SELECCION AC/DC", op, 3);

  if (n == 0) {
    tipoMedicion = "AC";
    aplicarSeleccionMedicion(); // R3 en reposo: AC. R4: rango alto.
    mensaje("TIPO SELECCIONADO", "AC");
  } else if (n == 1) {
    tipoMedicion = "DC";
    aplicarSeleccionMedicion(); // R3 activado: DC. R1/R2 siguen apagados.
    mensaje("TIPO SELECCIONADO", "DC");
  }
}
