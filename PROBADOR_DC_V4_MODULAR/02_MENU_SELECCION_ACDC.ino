static void mostrarConfirmacionACDC(const char* tipo) {
  if (lcdOK) {
    escribirLinea(0, String("SELECCION: ") + tipo);
    if (tipoMedicion == "DC") {
      String v = ina219OK
        ? String(ina219.getBusVoltage_V(), 2) + " V"
        : String("NO DISPONIBLE");
      escribirLinea(1, String("TENSION INA219: ") + v);
      escribirLinea(2, "R3: DC (ACTIVO LOW)");
    } else {
      escribirLinea(1, "INA219 NO MIDE AC");
      escribirLinea(2, "R3: AC (REPOSO HIGH)");
    }
    escribirLinea(3, "SW: CONTINUAR");
  } else {
    Serial.println(String("SELECCION: ") + tipo);
    if (tipoMedicion == "DC") {
      Serial.println(ina219OK
        ? String("TENSION INA219: ") + String(ina219.getBusVoltage_V(), 2) + " V"
        : String("TENSION INA219: NO DISPONIBLE"));
      Serial.println("R3: DC (ACTIVO LOW)");
    } else {
      Serial.println("INA219 NO MIDE AC");
      Serial.println("R3: AC (REPOSO HIGH)");
    }
  }

  while (digitalRead(PIN_SW) == LOW) delay(10);
  while (digitalRead(PIN_SW) == HIGH) {
    atenderServidorWeb();
    delay(10);
  }
  while (digitalRead(PIN_SW) == LOW) delay(10);
  delay(150);
}

void menuSeleccionACDC() {
  const char* const op[] = {"AC", "DC", "VOLVER"};
  int n = menuLista("SELECCION AC/DC", op, 3);

  if (n == 0) {
    tipoMedicion = "AC";
    aplicarSeleccionMedicion(); // R3 en reposo: AC. R4: rango alto.
    mostrarConfirmacionACDC("AC");
  } else if (n == 1) {
    tipoMedicion = "DC";
    aplicarSeleccionMedicion(); // R3 activado: DC. R1/R2 siguen apagados.
    mostrarConfirmacionACDC("DC");
  }
}
