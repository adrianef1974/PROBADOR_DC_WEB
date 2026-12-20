/*
  MODULO 14 - ADS1115: ACS712 + ZMPT101B UNICO DE RANGO BAJO
  ESP32 DevKit V1. Bus I2C compartido, ADS1115 0x48.
  A0 = ACS712 acondicionado/dividido. A1 = ZMPT101B bajo.
  INA219 queda exclusivamente para tension DC (modulo principal).
  A2 = LM35 opcional. GPIO27 = DS18B20. Ambos sensores se habilitan desde CONFIG. TECNICA.
*/
#include <Adafruit_ADS1X15.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>
#include <math.h>

static Adafruit_ADS1115 ads1115;
static Preferences prefsAnalog;
static const byte PIN_DS18B20 = 27;
static OneWire busTemperatura(PIN_DS18B20);
static DallasTemperature sensorDS18B20(&busTemperatura);
static bool ds18b20Inicializado = false;
static bool conversionDS18Pendiente = false;
static uint32_t inicioConversionDS18 = 0;
static uint32_t ultimaLecturaDS18 = 0;
static float ultimaTemperaturaDS18 = NAN;

static const byte ADS_ADDR = 0x48;
static const byte ACS_CHANNEL = 0;   // A0
static const byte ZMPT_CHANNEL = 1;  // A1
static const byte LM35_CHANNEL = 2;   // A2
static const uint16_t ACS_MUESTRAS_DEF = 430;
static const float ACS_SENS_DC_DEF = 0.068f; // V/A experimental, OUT del sensor.
static const float ACS_SENS_AC_DEF = 0.064f; // V/A provisional.
static const float ZMPT_MIN_EXPERIMENTAL = 2.6f;
static const float ZMPT_MAX_EXPERIMENTAL = 57.1f; // Ultimo punto calibrado; 60 V es limite absoluto, no punto medido.

struct PuntoZmpt { float voltios; float factor; };
static const PuntoZmpt tablaZmpt[] = {
  {2.6f,63.0f}, {5.2f,75.0f}, {6.4f,73.0f}, {12.4f,79.0f},
  {18.9f,80.0f}, {25.4f,81.0f}, {29.8f,81.0f},
  {36.0f,81.0f}, {48.4f,82.0f}, {57.1f,82.0f}
};

static float acsCeroAdc_V = 0.0f;
static float acsRuidoAdc_V = 0.0f;
float acsSensDC_VA = ACS_SENS_DC_DEF;
float acsSensAC_VA = ACS_SENS_AC_DEF;
float acsFactorDivisor = 1.0f; // Debe ajustarse a la relacion real del divisor.
float acsFiltroAlpha = 0.35f;
static float acsCorrienteDCFiltrada = NAN;
static float acsCorrienteACFiltrada = NAN;
float zmptAjusteFactor = 1.0f;
float tensionDCFactor = 1.0f;
float tensionDCOffset = 0.0f;
uint16_t acsMuestras = ACS_MUESTRAS_DEF;
uint16_t adsSPS = 860;
bool acsCeroValido = false;
bool acsDivisorValidado = false;
static float acsMediaActual_V = NAN;
static float acsRmsActual_V = NAN;
static float zmptRmsActual_V = NAN;
static float zmptTensionActual_V = NAN;
static float zmptFactorActual = NAN;
extern bool lm35OK;
extern bool ds18b20OK;
extern bool temperaturaOK;
bool lm35Habilitado = true;
bool ds18b20Habilitado = false;

void aplicarVelocidadADS() {
  switch (adsSPS) {
    case 128: ads1115.setDataRate(RATE_ADS1115_128SPS); break;
    case 250: ads1115.setDataRate(RATE_ADS1115_250SPS); break;
    case 475: ads1115.setDataRate(RATE_ADS1115_475SPS); break;
    default: adsSPS=860; ads1115.setDataRate(RATE_ADS1115_860SPS); break;
  }
}

static void cargarConfigAnalogica() {
  prefsAnalog.begin("analogv4", true);
  acsCeroAdc_V = prefsAnalog.getFloat("acero", 0.0f);
  acsRuidoAdc_V = prefsAnalog.getFloat("aruid", 0.0f);
  acsSensDC_VA = prefsAnalog.getFloat("asdc", ACS_SENS_DC_DEF);
  acsSensAC_VA = prefsAnalog.getFloat("asac", ACS_SENS_AC_DEF);
  acsFactorDivisor = prefsAnalog.getFloat("adiv", 1.0f);
  acsFiltroAlpha = prefsAnalog.getFloat("afilt", 0.35f);
  acsMuestras = prefsAnalog.getUShort("amues", ACS_MUESTRAS_DEF);
  adsSPS = prefsAnalog.getUShort("asps", 860);
  zmptAjusteFactor = prefsAnalog.getFloat("zadj", 1.0f);
  tensionDCFactor = prefsAnalog.getFloat("vdfac", 1.0f);
  tensionDCOffset = prefsAnalog.getFloat("vdoff", 0.0f);
  acsCeroValido = prefsAnalog.getBool("azok", false);
  acsDivisorValidado = prefsAnalog.getBool("advok", false);
  lm35Habilitado = prefsAnalog.getBool("tLM35", true);
  ds18b20Habilitado = prefsAnalog.getBool("tDS18", false);
  prefsAnalog.end();

  if (!isfinite(acsSensDC_VA) || acsSensDC_VA < 0.001f || acsSensDC_VA > 1.0f) acsSensDC_VA=ACS_SENS_DC_DEF;
  if (!isfinite(acsSensAC_VA) || acsSensAC_VA < 0.001f || acsSensAC_VA > 1.0f) acsSensAC_VA=ACS_SENS_AC_DEF;
  if (!isfinite(acsFactorDivisor) || acsFactorDivisor < 1.0f || acsFactorDivisor > 20.0f) { acsFactorDivisor=1.0f; acsDivisorValidado=false; }
  if (!isfinite(acsFiltroAlpha) || acsFiltroAlpha < 0.05f || acsFiltroAlpha > 1.0f) acsFiltroAlpha=0.35f;
  if (acsMuestras < 80 || acsMuestras > 1000) acsMuestras=ACS_MUESTRAS_DEF;
  if (adsSPS!=128 && adsSPS!=250 && adsSPS!=475 && adsSPS!=860) adsSPS=860;
  if (!isfinite(zmptAjusteFactor) || zmptAjusteFactor<0.1f || zmptAjusteFactor>10.0f) zmptAjusteFactor=1.0f;
  if (!isfinite(tensionDCFactor) || tensionDCFactor<0.5f || tensionDCFactor>1.5f) tensionDCFactor=1.0f;
  if (!isfinite(tensionDCOffset) || fabsf(tensionDCOffset)>5.0f) tensionDCOffset=0.0f;
}

void guardarConfigAnalogica() {
  prefsAnalog.begin("analogv4", false);
  prefsAnalog.putFloat("acero",acsCeroAdc_V);
  prefsAnalog.putFloat("aruid",acsRuidoAdc_V);
  prefsAnalog.putFloat("asdc",acsSensDC_VA);
  prefsAnalog.putFloat("asac",acsSensAC_VA);
  prefsAnalog.putFloat("adiv",acsFactorDivisor);
  prefsAnalog.putFloat("afilt",acsFiltroAlpha);
  prefsAnalog.putUShort("amues",acsMuestras);
  prefsAnalog.putUShort("asps",adsSPS);
  prefsAnalog.putFloat("zadj",zmptAjusteFactor);
  prefsAnalog.putFloat("vdfac",tensionDCFactor);
  prefsAnalog.putFloat("vdoff",tensionDCOffset);
  prefsAnalog.putBool("azok",acsCeroValido);
  prefsAnalog.putBool("advok",acsDivisorValidado);
  prefsAnalog.putBool("tLM35",lm35Habilitado);
  prefsAnalog.putBool("tDS18",ds18b20Habilitado);
  prefsAnalog.end();
}

void inicializarModuloZMPT() {
  cargarConfigAnalogica();
  ads1115OK = ads1115.begin(ADS_ADDR, &Wire);
  if (!ads1115OK) {
    Serial.println("ADS1115: NO DISPONIBLE EN 0x48");
    return;
  }
  ads1115.setGain(GAIN_ONE);
  aplicarVelocidadADS();
  Serial.println("ADS1115 OK: A0=ACS712 A1=ZMPT BAJO A2=LM35");
}


// LM35 conectado a ADS1115 A2. Se conserva la conversion original.
float leerTemperaturaLM35C() {
  if (!lm35Habilitado || !ads1115OK) {
    lm35OK = false;
    return NAN;
  }
  double sumaV = 0.0;
  const byte muestras = 8;
  for (byte i = 0; i < muestras; i++) {
    float v = ads1115.computeVolts(ads1115.readADC_SingleEnded(LM35_CHANNEL));
    if (!isfinite(v)) { lm35OK = false; return NAN; }
    sumaV += v;
    delay(2);
  }
  float tensionV = (float)(sumaV / muestras);
  if (tensionV < 0.02f || tensionV > 1.50f) { lm35OK = false; return NAN; }
  float temperaturaC = tensionV * 100.0f;
  if (!isfinite(temperaturaC) || temperaturaC < 2.0f || temperaturaC > 150.0f) {
    lm35OK = false; return NAN;
  }
  lm35OK = true;
  return temperaturaC;
}

// DS18B20 en GPIO27. Conversion asincronica a 10 bits para no bloquear
// el ciclo principal; se conserva la ultima lectura valida durante un maximo de 1 s.
void inicializarSensorTemperatura() {
  sensorDS18B20.begin();
  sensorDS18B20.setResolution(10);
  sensorDS18B20.setWaitForConversion(false);
  ds18b20Inicializado = (sensorDS18B20.getDeviceCount() > 0);
  ds18b20OK = false;
  ultimaTemperaturaDS18 = NAN;
  conversionDS18Pendiente = false;
  if (ds18b20Inicializado) {
    sensorDS18B20.requestTemperatures();
    conversionDS18Pendiente = true;
    inicioConversionDS18 = millis();
    Serial.println("DS18B20 DETECTADO EN GPIO27");
  } else {
    Serial.println("DS18B20 NO DETECTADO EN GPIO27");
  }
}

float leerTemperaturaDS18B20C() {
  if (!ds18b20Habilitado || !ds18b20Inicializado) {
    ds18b20OK = false;
    return NAN;
  }
  uint32_t ahora = millis();
  if (conversionDS18Pendiente &&
      (uint32_t)(ahora - inicioConversionDS18) >= 200UL) {
    float t = sensorDS18B20.getTempCByIndex(0);
    conversionDS18Pendiente = false;
    if (t == DEVICE_DISCONNECTED_C || !isfinite(t) || t < -20.0f || t > 125.0f) {
      ultimaTemperaturaDS18 = NAN;
      ds18b20OK = false;
    } else {
      ultimaTemperaturaDS18 = t;
      ultimaLecturaDS18 = ahora;
      ds18b20OK = true;
    }
  }
  if (!conversionDS18Pendiente) {
    sensorDS18B20.requestTemperatures();
    conversionDS18Pendiente = true;
    inicioConversionDS18 = ahora;
  }
  if (!isfinite(ultimaTemperaturaDS18) ||
      (uint32_t)(ahora - ultimaLecturaDS18) > 1000UL) {
    ds18b20OK = false;
    return NAN;
  }
  ds18b20OK = true;
  return ultimaTemperaturaDS18;
}

// Si ambos sensores estan habilitados y disponibles, se toma la temperatura
// mas alta para que la proteccion termica no ignore el punto mas caliente.
float leerTemperaturaC() {
  float tLM35 = leerTemperaturaLM35C();
  float tDS18 = leerTemperaturaDS18B20C();
  temperaturaOK = isfinite(tLM35) || isfinite(tDS18);
  if (isfinite(tLM35) && isfinite(tDS18)) return (tLM35 > tDS18) ? tLM35 : tDS18;
  if (isfinite(tLM35)) return tLM35;
  if (isfinite(tDS18)) return tDS18;
  return NAN;
}

static float leerADSV(uint8_t canal) {
  if (!ads1115OK || canal>3) return NAN;
  int16_t cuenta=ads1115.readADC_SingleEnded(canal);
  return ads1115.computeVolts(cuenta);
}

static bool adquirirMediaRMS(uint8_t canal, float &media, float &rmsAC) {
  if (!ads1115OK || canal>3) return false;
  double suma=0.0, suma2=0.0;
  for (uint16_t i=0;i<acsMuestras;i++) {
    float v=leerADSV(canal);
    if (!isfinite(v)) return false;
    suma+=v; suma2+=(double)v*(double)v;
    if ((i & 31)==0) atenderServidorWeb();
  }
  media=(float)(suma/acsMuestras);
  double var=suma2/acsMuestras-(double)media*media;
  if (var<0) var=0;
  rmsAC=sqrtf((float)var);
  return isfinite(media)&&isfinite(rmsAC);
}

// Ejecutar SOLO sin corriente por el conductor primario del ACS712.
bool calibrarCeroACS() {
  if (!ads1115OK) return false;
  float media=NAN, ruido=NAN;
  if (!adquirirMediaRMS(ACS_CHANNEL,media,ruido)) return false;
  acsCeroAdc_V=media;
  acsRuidoAdc_V=ruido;
  acsCeroValido=true;
  acsCorrienteDCFiltrada=0.0f;
  acsCorrienteACFiltrada=0.0f;
  guardarConfigAnalogica();
  return true;
}

float leerCorrienteACS_A() {
  if (!ads1115OK || !acsCeroValido || !acsDivisorValidado) return NAN;
  float media=NAN, rms=NAN;
  if (!adquirirMediaRMS(ACS_CHANNEL,media,rms)) return NAN;
  acsMediaActual_V=media;
  acsRmsActual_V=rms;

  float deltaDC=(acsCeroAdc_V-media)*acsFactorDivisor;
  if (deltaDC<0) deltaDC=0; // Sentido DC experimental: OUT disminuye con la corriente.
  float dc=deltaDC/acsSensDC_VA;

  float rms2=rms*rms-acsRuidoAdc_V*acsRuidoAdc_V;
  if (rms2<0) rms2=0;
  float ac=sqrtf(rms2)*acsFactorDivisor/acsSensAC_VA;

  float *filtro=(tipoMedicion=="DC")?&acsCorrienteDCFiltrada:&acsCorrienteACFiltrada;
  float cruda=(tipoMedicion=="DC")?dc:ac;
  if (!isfinite(*filtro)) *filtro=cruda;
  else *filtro=acsFiltroAlpha*cruda+(1.0f-acsFiltroAlpha)*(*filtro);
  return *filtro;
}

static float factorBaseZMPT(float v) {
  const int n=sizeof(tablaZmpt)/sizeof(tablaZmpt[0]);
  // Para la iteracion inicial se saturan extremos; la lectura final
  // sigue bloqueada si el resultado real queda fuera de 2.6..57.1 V.
  if (v<=tablaZmpt[0].voltios) return tablaZmpt[0].factor;
  if (v>=tablaZmpt[n-1].voltios) return tablaZmpt[n-1].factor;
  for (int i=0;i<n-1;i++) {
    if (v>=tablaZmpt[i].voltios && v<=tablaZmpt[i+1].voltios) {
      float t=(v-tablaZmpt[i].voltios)/(tablaZmpt[i+1].voltios-tablaZmpt[i].voltios);
      return tablaZmpt[i].factor+t*(tablaZmpt[i+1].factor-tablaZmpt[i].factor);
    }
  }
  return tablaZmpt[n-1].factor;
}

static float leerRMSZmpt() {
  float media=NAN,rms=NAN;
  if (!adquirirMediaRMS(ZMPT_CHANNEL,media,rms)) return NAN;
  zmptRmsActual_V=rms;
  return rms;
}

static float leerTensionAC() {
  if (!ads1115OK) return NAN;
  float rms=leerRMSZmpt();
  if (!isfinite(rms) || rms<0.001f) return NAN;
  float estimada=rms*79.0f;
  float factor=NAN, tension=NAN;
  for (byte i=0;i<6;i++) {
    factor=factorBaseZMPT(estimada);
    if (!isfinite(factor)) return NAN;
    tension=rms*factor*zmptAjusteFactor;
    estimada=tension;
  }
  zmptFactorActual=factor*zmptAjusteFactor;
  zmptTensionActual_V=tension;
  if (tension<ZMPT_MIN_EXPERIMENTAL || tension>ZMPT_MAX_EXPERIMENTAL) return NAN;
  return tension;
}

// El único ZMPT tiene puntos experimentales de 2.6 a 57.1 VCA; 60 VCA sigue siendo el límite absoluto del ensayo.
// No se permite extrapolar ni cambiar de canal/rango con R4.
static bool seleccionarRangoAC(float esperadoMin, float esperadoMax) {
  (void)esperadoMin;
  return isfinite(esperadoMax) && esperadoMax>0 &&
         esperadoMin>=ZMPT_MIN_EXPERIMENTAL &&
         esperadoMax<=ZMPT_MAX_EXPERIMENTAL &&
         esperadoMax>esperadoMin && ads1115OK;
}

static float leerTensionDC() {
  if (!ina219OK) return NAN;
  float raw=ina219.getBusVoltage_V();
  if (!isfinite(raw)) return NAN;
  return raw*tensionDCFactor+tensionDCOffset;
}

static void mostrarEstadoACS() {
  if (!acsCeroValido) mensaje("ACS712","CALIBRAR CERO");
  else if (!acsDivisorValidado) mensaje("ACS712","FALTA FACTOR DIVISOR");
  else mensaje("ACS712","MEDICION DISPONIBLE");
}
