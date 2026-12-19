/*
  PROBADOR AC/DC V4.0.2 - REGISTRO DOBLE
  LittleFS conserva la copia principal; SD recibe una copia cuando está disponible.
*/
#include <LittleFS.h>
#include <Preferences.h>

static bool memoriaRegistrosOK = false;
static String archivosRegistroLocal[4];
static bool copiarArchivoEntreFS(fs::FS &origenFS, fs::FS &destinoFS, const String& origen, const String& destino);

static int indiceModoRegistro(const String& modo) {
  if (modo == "AUTOMATICO") return 0;
  if (modo == "MANUAL") return 1;
  if (modo == "CICLICO") return 2;
  if (modo == "DIRECTO") return 3;
  return -1;
}

static String carpetaRegistroDoble(const String& modo) {
  if (modo == "AUTOMATICO") return "/REGISTROS/AUTOMATICO";
  if (modo == "MANUAL") return "/REGISTROS/MANUAL";
  if (modo == "CICLICO") return "/REGISTROS/CICLICO";
  if (modo == "DIRECTO") return "/REGISTROS/DIRECTO";
  return "";
}

static bool crearCarpetasFS(fs::FS &sistema) {
  if (!sistema.exists("/REGISTROS") && !sistema.mkdir("/REGISTROS")) return false;
  const char* rutas[] = {
    "/REGISTROS/AUTOMATICO", "/REGISTROS/MANUAL",
    "/REGISTROS/CICLICO", "/REGISTROS/DIRECTO"
  };
  for (byte i = 0; i < 4; i++) {
    if (!sistema.exists(rutas[i]) && !sistema.mkdir(rutas[i])) return false;
  }
  return true;
}

bool inicializarMemoriaRegistrosESP32() {
  // El formato inicial se permite una sola vez. Si ya hubo registros,
  // un fallo de montaje NO provoca formateo ni borrado automático.
  Preferences prefsStorage;
  prefsStorage.begin("registros", false);
  bool inicializadaAntes = prefsStorage.getBool("lfsReady", false);
  prefsStorage.end();

  memoriaRegistrosOK = LittleFS.begin(false);
  if (!memoriaRegistrosOK && !inicializadaAntes) {
    Serial.println("LITTLEFS: FORMATO INICIAL DE PARTICION NUEVA");
    memoriaRegistrosOK = LittleFS.begin(true);
    if (memoriaRegistrosOK) {
      prefsStorage.begin("registros", false);
      prefsStorage.putBool("lfsReady", true);
      prefsStorage.end();
    }
  }
  if (!memoriaRegistrosOK) {
    Serial.println("LITTLEFS: NO DISPONIBLE; NO SE FORMATEA PARA PROTEGER REGISTROS");
    return false;
  }
  if (!inicializadaAntes) {
    prefsStorage.begin("registros", false);
    prefsStorage.putBool("lfsReady", true);
    prefsStorage.end();
  }
  if (!crearCarpetasFS(LittleFS)) {
    memoriaRegistrosOK = false;
    Serial.println("LITTLEFS: ERROR CREANDO CARPETAS");
    return false;
  }
  Serial.printf("LITTLEFS OK: %u/%u bytes usados\n",
                (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  return true;
}

static String nuevoNombreRegistro(fs::FS &sistema, const String& carpeta) {
  for (uint32_t n = 1; n < 1000000UL; n++) {
    char nombre[24];
    snprintf(nombre, sizeof(nombre), "/ENSAYO_%06lu.csv", (unsigned long)n);
    String ruta = carpeta + nombre;
    if (!sistema.exists(ruta.c_str()) && (!sdOK || !SD.exists(ruta.c_str()))) return ruta;
  }
  return carpeta + "/ENSAYO_" + String(millis()) + ".csv";
}

bool guardarRegistroDoble(const String& modo, const String& encabezado, const String& fila) {
  if (!memoriaRegistrosOK) return false;
  int indice = indiceModoRegistro(modo);
  if (indice < 0) return false;
  String carpeta = carpetaRegistroDoble(modo);
  if (archivosRegistroLocal[indice].length() == 0) {
    archivosRegistroLocal[indice] = nuevoNombreRegistro(LittleFS, carpeta);
  }

  String rutaLocal = archivosRegistroLocal[indice];
  bool nuevo = !LittleFS.exists(rutaLocal.c_str());
  File local = LittleFS.open(rutaLocal.c_str(), FILE_APPEND);
  if (!local) {
    Serial.println("LITTLEFS: ERROR GUARDANDO REGISTRO");
    return false;
  }
  if (nuevo) local.println(encabezado);
  local.println(fila);
  local.flush();
  bool guardadoLocal = local.getWriteError() == 0;
  local.close();
  if (!guardadoLocal) {
    Serial.println("LITTLEFS: ERROR DE ESCRITURA");
    return false;
  }

  // La copia SD es secundaria: su fallo nunca invalida el registro local.
  // Se replica el archivo completo para mantener ambas copias idénticas.
  if (sdOK && !copiarArchivoEntreFS(LittleFS, SD, rutaLocal, rutaLocal)) {
    sdOK = false;
    Serial.println("MICROSD: COPIA NO DISPONIBLE; REGISTRO CONSERVADO EN ESP32");
  }
  return true;
}

static bool copiarArchivoEntreFS(fs::FS &origenFS, fs::FS &destinoFS, const String& origen, const String& destino) {
  File in = origenFS.open(origen.c_str(), FILE_READ);
  if (!in) return false;
  if (destinoFS.exists(destino.c_str())) {
    File existente = destinoFS.open(destino.c_str(), FILE_READ);
    size_t bytesDestino = existente ? existente.size() : 0;
    if (existente) existente.close();
    if (bytesDestino == in.size()) {
      in.close();
      return true;
    }
    destinoFS.remove(destino.c_str());
  }
  File out = destinoFS.open(destino.c_str(), FILE_WRITE);
  if (!out) { in.close(); return false; }
  uint8_t buffer[512];
  bool ok = true;
  while (in.available()) {
    size_t n = in.read(buffer, sizeof(buffer));
    if (n == 0 || out.write(buffer, n) != n) { ok = false; break; }
  }
  out.flush();
  if (out.getWriteError() != 0) ok = false;
  out.close();
  in.close();
  if (!ok) destinoFS.remove(destino.c_str());
  return ok;
}

void sincronizarRegistrosPendientesSD() {
  if (!memoriaRegistrosOK || !sdOK) return;
  if (!crearCarpetasFS(SD)) { sdOK = false; return; }
  const char* carpetas[] = {
    "/REGISTROS/AUTOMATICO", "/REGISTROS/MANUAL",
    "/REGISTROS/CICLICO", "/REGISTROS/DIRECTO"
  };
  uint16_t copiados = 0;
  for (byte i = 0; i < 4; i++) {
    File dir = LittleFS.open(carpetas[i]);
    if (!dir || !dir.isDirectory()) { if (dir) dir.close(); continue; }
    File f = dir.openNextFile();
    while (f) {
      if (!f.isDirectory()) {
        String nombre = String(f.name());
        int p = nombre.lastIndexOf('/');
        if (p >= 0) nombre = nombre.substring(p + 1);
        if (nombre.endsWith(".csv")) {
          String ruta = String(carpetas[i]) + "/" + nombre;
          if (copiarArchivoEntreFS(LittleFS, SD, ruta, ruta)) copiados++;
        }
      }
      f.close();
      f = dir.openNextFile();
    }
    dir.close();
  }
  Serial.printf("SINCRONIZACION SD: %u archivos revisados/copiados\n", copiados);
}

bool memoriaRegistrosDisponible() { return memoriaRegistrosOK; }
uint32_t memoriaRegistrosTotal() { return memoriaRegistrosOK ? LittleFS.totalBytes() : 0; }
uint32_t memoriaRegistrosUsado() { return memoriaRegistrosOK ? LittleFS.usedBytes() : 0; }


void revisarSDySincronizarRegistros() {
  static uint32_t ultimoIntento = 0;
  uint32_t ahora = millis();
  if (ahora - ultimoIntento < 30000UL) return;
  ultimoIntento = ahora;

  if (!sdOK) {
    sdOK = SD.begin(PIN_SD_CS, SPI, 4000000);
    if (sdOK) {
      Serial.println("MICROSD: CONEXION RECUPERADA");
      inicializarCarpetasRegistrosSD();
    }
  }
  if (sdOK) sincronizarRegistrosPendientesSD();
}
