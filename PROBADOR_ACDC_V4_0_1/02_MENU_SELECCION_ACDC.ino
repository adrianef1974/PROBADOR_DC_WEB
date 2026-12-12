#include <math.h>

static void mostrarConfirmacionACDC(const char* tipo) {
  if (lcdOK) {
    escribirLinea(0, String("SELECCION: ") + tipo);
    if (tipoMedicion == "DC") {
      String v = ina219OK
        ? String(leerTensionDC(), 2) + " V"
        : String("NO DISPONIBLE");
      escribirLinea(1, String("TENSION: ") + v);
      float corriente = leerCorrienteACS_A();
      escribirLinea(2, isfinite(corriente)
        ? String("CORRIENTE: ") + String(corriente, 3) + " A"
        : "CORRIENTE: NO DISP.");
      escribirLinea(3, "R3: DC  SW: CONT");
    } else {
      float vac=leerTensionAC();
      escribirLinea(1, isfinite(vac) ? String("TENSION AC: ")+String(vac,2)+" V" : "ZMPT: NO DISP./RANGO");
      float corriente=leerCorrienteACS_A();
      escribirLinea(2, isfinite(corriente) ? String("CORRIENTE: ")+String(corriente,3)+" A" : "ACS: CALIBRAR");
      escribirLinea(3, "R3: AC  SW: CONT");
    }
  } else {
    Serial.println(String("SELECCION: ") + tipo);
    if (tipoMedicion == "DC") {
      Serial.println(ina219OK
        ? String("TENSION: ") + String(leerTensionDC(), 2) + " V"
        : String("TENSION: NO DISPONIBLE"));
      float corriente = leerCorrienteACS_A();
      Serial.println(isfinite(corriente)
        ? String("CORRIENTE: ") + String(corriente, 3) + " A"
        : String("CORRIENTE: NO DISP."));
      Serial.println("R3: DC");
    } else {
      float vac=leerTensionAC();
      Serial.println(isfinite(vac) ? String("TENSION AC: ")+String(vac,2)+" V" : String("ZMPT: NO DISP./RANGO"));
      float corriente=leerCorrienteACS_A();
      Serial.println(isfinite(corriente) ? String("CORRIENTE: ")+String(corriente,3)+" A" : String("ACS: CALIBRAR"));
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
    aplicarSeleccionMedicion(); // R3 en reposo: AC. R4 reservado.
    mostrarConfirmacionACDC("AC");
  } else if (n == 1) {
    tipoMedicion = "DC";
    aplicarSeleccionMedicion(); // R3 activado: DC. R1/R2 siguen apagados.
    mostrarConfirmacionACDC("DC");
  }
}
