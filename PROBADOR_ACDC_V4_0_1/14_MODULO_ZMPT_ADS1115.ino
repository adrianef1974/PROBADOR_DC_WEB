/*
  MODULO 14 - ZMPT101B BAJO/ALTO + ADS1115
  Canal A0: ZMPT rango bajo. Canal A1: ZMPT rango alto.
  ADS1115 I2C 0x48. Factores independientes, persistentes en Preferences.
  Los factores comienzan en 1.000 y requieren calibracion real.
*/
#include <Adafruit_ADS1X15.h>
#include <Preferences.h>
#include <math.h>

static Adafruit_ADS1115 ads1115;
static Preferences prefsZmpt;

static bool rangoACAltoSeleccionado = true;

struct ConfigZmpt {
  float tensionMin;
  float tensionMax;
  float factor;
};

static ConfigZmpt cfgZmptBajo = {3.0f, 48.0f, 1.0f};
static ConfigZmpt cfgZmptAlto = {50.0f, 60.0f, 1.0f};

static void cargarConfigZmpt() {
  prefsZmpt.begin("zmptcfg", true);
  cfgZmptBajo.tensionMin = prefsZmpt.getFloat("bmin", 3.0f);
  cfgZmptBajo.tensionMax = prefsZmpt.getFloat("bmax", 48.0f);
  cfgZmptBajo.factor = prefsZmpt.getFloat("bfac", 1.0f);
  cfgZmptAlto.tensionMin = prefsZmpt.getFloat("amin", 50.0f);
  cfgZmptAlto.tensionMax = prefsZmpt.getFloat("amax", 60.0f);
  cfgZmptAlto.factor = prefsZmpt.getFloat("afac", 1.0f);
  prefsZmpt.end();

  // Este firmware tiene limite absoluto AC de 60 V: recortar rangos heredados mayores.
  if (cfgZmptAlto.tensionMax > 60.0f) cfgZmptAlto.tensionMax = 60.0f;
  if (cfgZmptAlto.tensionMin >= 60.0f) cfgZmptAlto.tensionMin = 50.0f;

  // Rechazar datos corruptos y volver a valores iniciales conservadores.
  if (!isfinite(cfgZmptBajo.tensionMin) || !isfinite(cfgZmptBajo.tensionMax) ||
      cfgZmptBajo.tensionMin <= 0 || cfgZmptBajo.tensionMax <= cfgZmptBajo.tensionMin) {
    cfgZmptBajo = {3.0f, 48.0f, 1.0f};
  }
  if (!isfinite(cfgZmptAlto.tensionMin) || !isfinite(cfgZmptAlto.tensionMax) ||
      cfgZmptAlto.tensionMin <= 0 || cfgZmptAlto.tensionMax <= cfgZmptAlto.tensionMin) {
    cfgZmptAlto = {50.0f, 250.0f, 1.0f};
  }
  if (!isfinite(cfgZmptBajo.factor) || cfgZmptBajo.factor <= 0 || cfgZmptBajo.factor > 10000) cfgZmptBajo.factor = 1.0f;
  if (!isfinite(cfgZmptAlto.factor) || cfgZmptAlto.factor <= 0 || cfgZmptAlto.factor > 10000) cfgZmptAlto.factor = 1.0f;
}

static void guardarConfigZmpt() {
  prefsZmpt.begin("zmptcfg", false);
  prefsZmpt.putFloat("bmin", cfgZmptBajo.tensionMin);
  prefsZmpt.putFloat("bmax", cfgZmptBajo.tensionMax);
  prefsZmpt.putFloat("bfac", cfgZmptBajo.factor);
  prefsZmpt.putFloat("amin", cfgZmptAlto.tensionMin);
  prefsZmpt.putFloat("amax", cfgZmptAlto.tensionMax);
  prefsZmpt.putFloat("afac", cfgZmptAlto.factor);
  prefsZmpt.end();
}

void inicializarModuloZMPT() {
  cargarConfigZmpt();
  ads1115OK = ads1115.begin(0x48, &Wire);
  if (ads1115OK) {
    ads1115.setGain(GAIN_TWOTHIRDS);
    ads1115.setDataRate(RATE_ADS1115_860SPS);
    Serial.println("ADS1115: DETECTADO EN 0x48");
  } else {
    Serial.println("ADS1115: NO DISPONIBLE EN 0x48");
  }
  digitalWrite(PIN_RELE_4, HIGH);
  rangoACAltoSeleccionado = true;
}

// Se exige que TODO el intervalo esperado quede dentro de un solo rango.
// Los limites compartidos, solapamientos y huecos quedan bloqueados.
static bool seleccionarRangoAC(float esperadoMin, float esperadoMax) {
  digitalWrite(PIN_RELE_4, HIGH);
  rangoACAltoSeleccionado = true;

  if (!isfinite(esperadoMin) || !isfinite(esperadoMax) ||
      esperadoMin <= 0 || esperadoMax <= esperadoMin) return false;

  // Los dos rangos deben estar separados: ni solapamiento ni limite compartido.
  const bool rangosSeparados = (cfgZmptBajo.tensionMax < cfgZmptAlto.tensionMin) ||
                               (cfgZmptAlto.tensionMax < cfgZmptBajo.tensionMin);
  if (!rangosSeparados) return false;

  const bool dentroBajo = esperadoMin >= cfgZmptBajo.tensionMin &&
                          esperadoMax <= cfgZmptBajo.tensionMax;
  const bool dentroAlto = esperadoMin >= cfgZmptAlto.tensionMin &&
                          esperadoMax <= cfgZmptAlto.tensionMax;

  if (dentroBajo == dentroAlto) return false; // ambos o ninguno: ambiguo/no cubierto.

  if (dentroBajo) {
    digitalWrite(PIN_RELE_4, LOW); // R4 activo LOW: rango bajo.
    rangoACAltoSeleccionado = false;
  } else {
    digitalWrite(PIN_RELE_4, HIGH); // NC: rango alto seguro.
    rangoACAltoSeleccionado = true;
  }
  return true;
}

static float leerRMSZmpt(byte canal) {
  if (!ads1115OK || canal > 3) return NAN;
  const uint16_t muestras = 240;
  double suma = 0.0;
  double sumaCuadrados = 0.0;
  for (uint16_t i = 0; i < muestras; i++) {
    float v = ads1115.computeVolts(ads1115.readADC_SingleEnded(canal));
    suma += v;
    sumaCuadrados += (double)v * (double)v;
  }
  const double media = suma / muestras;
  double varianza = (sumaCuadrados / muestras) - (media * media);
  if (varianza < 0) varianza = 0;
  return sqrt(varianza);
}

static float leerTensionAC() {
  if (!ads1115OK) return NAN;
  const float rms = leerRMSZmpt(rangoACAltoSeleccionado ? 1 : 0);
  const float factor = rangoACAltoSeleccionado ? cfgZmptAlto.factor : cfgZmptBajo.factor;
  if (!isfinite(rms)) return NAN;
  return rms * factor;
}

static void menuConfigRangosZMPT() {
  const char* const opciones[] = {
    "BAJO: TENSION MIN.", "BAJO: TENSION MAX.", "BAJO: FACTOR",
    "ALTO: TENSION MIN.", "ALTO: TENSION MAX.", "ALTO: FACTOR", "GUARDAR", "VOLVER"
  };
  while (true) {
    int n = menuLista("RANGOS ZMPT", opciones, 8);
    if (n == 7) return;
    if (n == 6) {
      if (cfgZmptBajo.tensionMin <= 0 || cfgZmptBajo.tensionMax <= cfgZmptBajo.tensionMin ||
          cfgZmptAlto.tensionMin <= 0 || cfgZmptAlto.tensionMax <= cfgZmptAlto.tensionMin ||
          !((cfgZmptBajo.tensionMax < cfgZmptAlto.tensionMin) || (cfgZmptAlto.tensionMax < cfgZmptBajo.tensionMin)) ||
          cfgZmptBajo.factor <= 0 || cfgZmptAlto.factor <= 0) {
        mensaje("CONFIG ZMPT", "VALORES INVALIDOS");
      } else {
        guardarConfigZmpt();
        mensaje("CONFIG ZMPT", "CAMBIOS GUARDADOS");
      }
      continue;
    }
    switch (n) {
      case 0: cfgZmptBajo.tensionMin = editarDecimal("ZMPT BAJO MIN.", cfgZmptBajo.tensionMin, 0.5f, 500.0f, "V"); break;
      case 1: cfgZmptBajo.tensionMax = editarDecimal("ZMPT BAJO MAX.", cfgZmptBajo.tensionMax, 0.5f, 60.0f, "V"); break;
      case 2: cfgZmptBajo.factor = editarDecimal("FACTOR ZMPT BAJO", cfgZmptBajo.factor, 0.1f, 1000.0f, "x"); break;
      case 3: cfgZmptAlto.tensionMin = editarDecimal("ZMPT ALTO MIN.", cfgZmptAlto.tensionMin, 0.5f, 60.0f, "V"); break;
      case 4: cfgZmptAlto.tensionMax = editarDecimal("ZMPT ALTO MAX.", cfgZmptAlto.tensionMax, 0.5f, 60.0f, "V"); break;
      case 5: cfgZmptAlto.factor = editarDecimal("FACTOR ZMPT ALTO", cfgZmptAlto.factor, 0.1f, 1000.0f, "x"); break;
    }
  }
}
