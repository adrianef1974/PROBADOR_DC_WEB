void menuEnsayos() {
  const char* const op[] = {"AUTOMATICO", "MANUAL", "CICLICO", "DIRECTO", "VOLVER"};
  int n = menuLista("MODOS DE ENSAYO", op, 5);
  if (n == 4) return;
  mensaje("ENSAYO NO HABILITADO", "FALTA ETAPA VALIDADA");
  // Bloqueo intencional: no hay control de MOSFET/carga de potencia integrado.
  // No activar reles ni iniciar pruebas reales desde esta version base.
}
