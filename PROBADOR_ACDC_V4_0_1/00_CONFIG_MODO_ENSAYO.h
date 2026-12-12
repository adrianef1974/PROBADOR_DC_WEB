#pragma once
#include <Arduino.h>

// Tipo compartido por el modulo de ensayos y los menus de configuracion.
// Se declara en un header para que Arduino IDE conozca el tipo antes
// de generar prototipos automaticos de las funciones .ino.
struct ConfigModoEnsayo {
  float tensionNominal;
  float toleranciaPct;
  float tensionMin;
  float tensionMax;
  float corrienteMin;
  float corrienteMax;
  uint32_t tiempoTotal;
  uint32_t tiempoOn;
  uint32_t tiempoOff;
  float temperaturaMax;
  uint32_t intervaloRegistro;
};
