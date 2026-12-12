/*
  PROBADOR DC V4 - CONFIGURACION Y PRUEBA DE RELES
  MAPA DEFINITIVO: R1=GPIO25, R2=GPIO26, R3=GPIO16, R4=GPIO17.\n  Modulo activo en LOW. Prueba breve individual, sin cargas conectadas.
  No habilita MOSFET ni las etapas de potencia del probador.
*/

static void apagarTodosLosReles() {
  digitalWrite(PIN_RELE_1, RELES_OFF);
  digitalWrite(PIN_RELE_2, RELES_OFF);
  digitalWrite(PIN_RELE_3, RELES_OFF);
  digitalWrite(PIN_RELE_4, RELES_OFF);
}

static void probarReleIndividual(byte numero) {
  const int pines[] = {PIN_RELE_1, PIN_RELE_2, PIN_RELE_3, PIN_RELE_4};
  if (numero < 1 || numero > 4) return;

  // Estado seguro antes y despues de cada pulso.
  apagarTodosLosReles();

  String titulo = "PRUEBA RELE " + String(numero);
  escribirLinea(0, titulo);
  escribirLinea(1, "PULSO 500 ms");
  escribirLinea(2, "SIN CARGA CONECTADA");
  escribirLinea(3, "ESPERE...");

  digitalWrite(pines[numero - 1], LOW); // Activa solo el rele seleccionado.
  delay(500);
  digitalWrite(pines[numero - 1], RELES_OFF);
  apagarTodosLosReles();

  String resultado = "RELE " + String(numero);
  mensaje(resultado.c_str(), "PULSO COMPLETADO");
}

void menuGPIO() {
  const char* const op[] = {
    "MAPA R1:25 R2:26",
    "PROBAR RELE 1",
    "PROBAR RELE 2",
    "PROBAR RELE 3",
    "PROBAR RELE 4",
    "APAGAR TODOS",
    "VOLVER"
  };

  while (true) {
    int n = menuLista("CONFIGURACION GPIO", op, 7);
    if (n == 6) {
      apagarTodosLosReles();
      return;
    }

    if (n == 0) {
      apagarTodosLosReles();
      mensaje("R1:25 R2:26", "R3:16 R4:17");
    } else if (n >= 1 && n <= 4) {
      probarReleIndividual((byte)n);
    } else if (n == 5) {
      apagarTodosLosReles();
      mensaje("SEGURIDAD", "TODOS APAGADOS");
    }
  }
}
