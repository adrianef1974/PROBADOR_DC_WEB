#include <math.h>

static void mostrarConfirmacionACDC(const char* tipo) {
  if (lcdOK) {
    escribirLinea(0, String("SELECCION: ") + tipo);
    if (tipoMedicion == "DC") {
      String v = ina219OK
        ? String(ina219.getBusVoltage_V(), 2) + " V"
        : String("NO DISPONIBLE");
      escribirLinea(1, String("TENSION: ") + v);
      float corriente = leerCorrienteINA219A();
      escribirLinea(2, isfinite(corriente)
        ? String("CORRIENTE: ") + String(corriente, 3) + " A"
        : "CORRIENTE: NO DISP.");
      escribirLinea(3, "R3: DC  SW: CONT");
    } else {
      escribirLinea(1, "INA219 NO MIDE AC");
      escribirLinea(2, ads1115OK ? "ADS1115: DETECTADO" : "ADS1115: NO DISP.");
      escribirLinea(3, "R3: AC  SW: CONT");
    }
  } else {
    Serial.println(String("SELECCION: ") + tipo);
    if (tipoMedicion == "DC") {
      Serial.println(ina219OK
        ? String("TENSION: ") + String(ina219.getBusVoltage_V(), 2) + " V"
        : String("TENSION: NO DISPONIBLE"));
      float corriente = leerCorrienteINA219A();
      Serial.println(isfinite(corriente)
        ? String("CORRIENTE: ") + String(corriente, 3) + " A"
        : String("CORRIENTE: NO DISP."));
      Serial.println("R3: DC");
    } else {
      Serial.println("INA219 NO MIDE AC");
      Serial.println(ads1115OK ? "ADS1115: DETECTADO" : "ADS1115: NO DISP.");
      Serial.println("R3: AC");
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
