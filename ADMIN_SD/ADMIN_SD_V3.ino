#include <WiFi.h>
#include <WebServer.h>
#include <SPI.h>
#include <SD.h>

// ESP32-C3 Super Mini - microSD SPI
#define SD_CS    7
#define SD_SCK   4
#define SD_MOSI  6
#define SD_MISO  5

const char* ssid = "ADMIN_SD";
WebServer server(80);
bool sdDisponible = false;

File archivoSubida;
String rutaSubida = "";
bool cargaCorrecta = false;
String errorCarga = "";

String escaparHTML(String s) {
  s.replace("&", "&amp;");
  s.replace("<", "&lt;");
  s.replace(">", "&gt;");
  s.replace("\"", "&quot;");
  s.replace("'", "&#39;");
  return s;
}

String codificarURL(String s) {
  String r = "";
  for (unsigned int i = 0; i < s.length(); i++) {
    char c = s.charAt(i);
    if (isalnum((unsigned char)c) || c == '/' || c == '-' ||
        c == '_' || c == '.' || c == '~') r += c;
    else {
      char b[4];
      sprintf(b, "%%%02X", (unsigned char)c);
      r += b;
    }
  }
  return r;
}

bool rutaValida(String ruta) {
  return ruta.startsWith("/") && ruta.indexOf("..") < 0 &&
         ruta.indexOf('\\') < 0;
}

bool nombreValido(String nombre) {
  if (!nombre.length() || nombre.length() > 64 ||
      nombre == "." || nombre == "..") return false;
  return nombre.indexOf('/') < 0 && nombre.indexOf('\\') < 0 &&
         nombre.indexOf("..") < 0;
}

String unirRuta(String carpeta, String nombre) {
  if (nombre.startsWith("/")) return nombre;
  return carpeta == "/" ? "/" + nombre : carpeta + "/" + nombre;
}

String carpetaPadre(String ruta) {
  int p = ruta.lastIndexOf('/');
  if (p <= 0) return "/";
  return ruta.substring(0, p);
}

String nombreBase(String ruta) {
  return ruta.substring(ruta.lastIndexOf('/') + 1);
}

// Lista carpetas y archivos, con botones de operaciones.
void mostrarArchivos() {
  if (!sdDisponible) {
    server.send(500, "text/plain", "MicroSD no disponible");
    return;
  }

  String carpeta = server.arg("dir");
  if (carpeta == "") carpeta = "/";
  if (!rutaValida(carpeta)) {
    server.send(400, "text/plain", "Ruta incorrecta");
    return;
  }

  File directorio = SD.open(carpeta);
  if (!directorio || !directorio.isDirectory()) {
    server.send(404, "text/plain", "Carpeta no encontrada");
    return;
  }

  String pagina = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ADMIN SD V3</title>
<style>
body{background:#080d13;color:#fff;font-family:Arial;margin:15px}
h2{color:#00d4ff}.caja{background:#152330;padding:15px;border-radius:10px;margin-bottom:15px}
.item{padding:12px 5px;border-bottom:1px solid #344553;display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap}
a{color:#00d4ff;text-decoration:none}button,.boton{border:0;padding:9px 12px;border-radius:6px;color:white;background:#007d9c;cursor:pointer;text-decoration:none;display:inline-block;font-size:13px}
.borrar{background:#a83232}.verde{background:#167b48}
input{padding:10px;border-radius:5px;border:1px solid #506575;margin:5px 0;max-width:100%;box-sizing:border-box}
.info{color:#aabac7;font-size:13px}form{margin:10px 0}
</style></head><body><h2>ADMINISTRADOR microSD V3</h2>
<div class="caja"><b>ESTADO: TARJETA RECONOCIDA</b><br><br>
)rawliteral";

  uint64_t capacidad = SD.cardSize();
  uint64_t usado = SD.usedBytes();
  pagina += "Capacidad: " + String((unsigned long)(capacidad / 1048576ULL)) + " MB<br>";
  pagina += "Utilizado: " + String((unsigned long)(usado / 1024ULL)) + " KB<br>";
  pagina += "Libre aproximado: " +
            String((unsigned long)((capacidad > usado ? capacidad - usado : 0) / 1024ULL)) +
            " KB</div><div class='caja'><b>CONTENIDO</b><br><br>";
  pagina += "<span class='info'>Carpeta: " + escaparHTML(carpeta) +
            "</span><br><br>";

  if (carpeta != "/") {
    pagina += "<div class='item'><a href='/?dir=" +
              codificarURL(carpetaPadre(carpeta)) + "'>📁 VOLVER</a></div>";
  }

  File entrada = directorio.openNextFile();
  while (entrada) {
    String nombre = String(entrada.name());
    bool esCarpeta = entrada.isDirectory();
    String ruta = unirRuta(carpeta, nombre);
    pagina += "<div class='item'>";

    if (esCarpeta) {
      pagina += "<span>📁 " + escaparHTML(nombre) + "</span><span>";
      pagina += "<a class='boton' href='/?dir=" + codificarURL(ruta) + "'>ABRIR</a> ";
      pagina += "<a class='boton borrar' href='/rmdir?path=" + codificarURL(ruta) +
                "' onclick='return confirm(\"¿Borrar esta carpeta vacía?\")'>BORRAR</a></span>";
    } else {
      pagina += "<span>📄 " + escaparHTML(nombre) + "<br><span class='info'>" +
                String((unsigned long)entrada.size()) + " bytes</span></span><span>";
      pagina += "<a class='boton' href='/download?path=" + codificarURL(ruta) +
                "'>DESCARGAR</a> ";
      pagina += "<a class='boton borrar' href='/delete?path=" + codificarURL(ruta) +
                "' onclick='return confirm(\"¿Eliminar este archivo definitivamente?\")'>BORRAR</a></span>";
    }
    pagina += "</div>";
    entrada.close();
    entrada = directorio.openNextFile();
  }
  directorio.close();

  pagina += R"rawliteral(
</div><div class="caja"><h3>CREAR CARPETA</h3>
<form action="/mkdir" method="POST">
<input type="hidden" name="dir" value=")rawliteral";
  pagina += escaparHTML(carpeta);
  pagina += R"rawliteral(">
<input name="name" placeholder="Nombre de carpeta" required>
<button class="verde" type="submit">CREAR</button></form></div>
<div class="caja"><h3>SUBIR ARCHIVO DESDE PC</h3>
<form action="/upload?dir=)rawliteral";
  pagina += codificarURL(carpeta);
  pagina += R"rawliteral(" method="POST" enctype="multipart/form-data">
<input type="file" name="archivo" required><br>
<button class="verde" type="submit">SUBIR ARCHIVO</button></form>
<p class="info">No se permite sobrescribir archivos existentes.</p></div>
<p class="info">ADMIN_SD V3 - No incluye formateo.</p></body></html>
)rawliteral";

  server.send(200, "text/html; charset=utf-8", pagina);
}

// Descarga sin eliminar el original.
void descargarArchivo() {
  String ruta = server.arg("path");
  if (!rutaValida(ruta) || ruta == "/" || !SD.exists(ruta)) {
    server.send(404, "text/plain", "Archivo no encontrado");
    return;
  }
  File archivo = SD.open(ruta, FILE_READ);
  if (!archivo || archivo.isDirectory()) {
    if (archivo) archivo.close();
    server.send(404, "text/plain", "Archivo no valido");
    return;
  }

  server.sendHeader("Content-Disposition",
                    "attachment; filename=\"" + nombreBase(ruta) + "\"");
  server.sendHeader("Cache-Control", "no-cache");
  server.setContentLength(archivo.size());
  server.send(200, "application/octet-stream", "");

  WiFiClient cliente = server.client();
  uint8_t buffer[1024];
  while (archivo.available() && cliente.connected()) {
    size_t n = archivo.read(buffer, sizeof(buffer));
    if (!n) break;
    size_t enviados = 0;
    while (enviados < n && cliente.connected()) {
      size_t escrito = cliente.write(buffer + enviados, n - enviados);
      if (!escrito) delay(1);
      else enviados += escrito;
    }
  }
  archivo.close();
}

// Borrado individual de archivos.
void borrarArchivo() {
  String ruta = server.arg("path");
  if (!rutaValida(ruta) || ruta == "/" || !SD.exists(ruta)) {
    server.send(400, "text/plain", "Ruta incorrecta");
    return;
  }
  File archivo = SD.open(ruta, FILE_READ);
  if (!archivo || archivo.isDirectory()) {
    if (archivo) archivo.close();
    server.send(400, "text/plain", "No es un archivo");
    return;
  }
  archivo.close();

  if (SD.remove(ruta)) {
    server.sendHeader("Location", "/?dir=" + codificarURL(carpetaPadre(ruta)));
    server.send(303);
  } else server.send(500, "text/plain", "No se pudo borrar");
}

// Crear una carpeta dentro de la carpeta actual.
void crearCarpeta() {
  String carpeta = server.arg("dir");
  String nombre = server.arg("name");
  if (carpeta == "") carpeta = "/";
  if (!rutaValida(carpeta) || !nombreValido(nombre)) {
    server.send(400, "text/plain", "Nombre o ruta incorrectos");
    return;
  }
  String nuevaRuta = unirRuta(carpeta, nombre);
  if (SD.exists(nuevaRuta)) {
    server.send(409, "text/plain", "Ya existe ese nombre");
    return;
  }
  if (SD.mkdir(nuevaRuta)) {
    server.sendHeader("Location", "/?dir=" + codificarURL(carpeta));
    server.send(303);
  } else server.send(500, "text/plain", "No se pudo crear carpeta");
}

// Solo permite eliminar carpetas vacías.
void borrarCarpeta() {
  String ruta = server.arg("path");
  if (!rutaValida(ruta) || ruta == "/") {
    server.send(400, "text/plain", "Ruta incorrecta");
    return;
  }
  File carpeta = SD.open(ruta);
  if (!carpeta || !carpeta.isDirectory()) {
    if (carpeta) carpeta.close();
    server.send(400, "text/plain", "No es una carpeta");
    return;
  }
  File elemento = carpeta.openNextFile();
  if (elemento) {
    elemento.close();
    carpeta.close();
    server.send(409, "text/plain", "La carpeta no esta vacia. No se borro.");
    return;
  }
  carpeta.close();

  if (SD.rmdir(ruta)) {
    server.sendHeader("Location", "/?dir=" + codificarURL(carpetaPadre(ruta)));
    server.send(303);
  } else server.send(500, "text/plain", "No se pudo borrar carpeta");
}

// Recepción de archivo enviado desde el navegador.
void recibirArchivo() {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    cargaCorrecta = false;
    errorCarga = "";
    rutaSubida = "";

    String carpeta = server.arg("dir");
    if (carpeta == "") carpeta = "/";
    String nombre = upload.filename;
    int p = nombre.lastIndexOf('/');
    if (p >= 0) nombre = nombre.substring(p + 1);
    p = nombre.lastIndexOf('\\');
    if (p >= 0) nombre = nombre.substring(p + 1);

    if (!rutaValida(carpeta) || !nombreValido(nombre)) {
      errorCarga = "Nombre o carpeta incorrectos";
      return;
    }
    File dir = SD.open(carpeta);
    if (!dir || !dir.isDirectory()) {
      if (dir) dir.close();
      errorCarga = "Carpeta de destino inexistente";
      return;
    }
    dir.close();

    rutaSubida = unirRuta(carpeta, nombre);
    if (SD.exists(rutaSubida)) {
      errorCarga = "Ya existe un archivo con ese nombre";
      return;
    }
    archivoSubida = SD.open(rutaSubida, FILE_WRITE);
    if (!archivoSubida) errorCarga = "No se pudo crear el archivo";
  }
  else if (upload.status == UPLOAD_FILE_WRITE) {
    if (archivoSubida && errorCarga == "") {
      size_t escritos = archivoSubida.write(upload.buf, upload.currentSize);
      if (escritos != upload.currentSize) {
        errorCarga = "Error escribiendo en microSD";
        archivoSubida.close();
      }
    }
  }
  else if (upload.status == UPLOAD_FILE_END) {
    if (archivoSubida) archivoSubida.close();
    cargaCorrecta = (errorCarga == "");
  }
  else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (archivoSubida) archivoSubida.close();
    if (rutaSubida != "" && SD.exists(rutaSubida)) SD.remove(rutaSubida);
    errorCarga = "Carga interrumpida";
    cargaCorrecta = false;
  }
}

void resultadoSubida() {
  String carpeta = server.arg("dir");
  if (carpeta == "") carpeta = "/";

  if (cargaCorrecta && errorCarga == "") {
    server.sendHeader("Location", "/?dir=" + codificarURL(carpeta));
    server.send(303);
  } else {
    String mensaje = "<html><body style='background:#101820;color:white;font-family:Arial;padding:20px'>";
    mensaje += "<h2>ERROR DE CARGA</h2>" + escaparHTML(errorCarga);
    mensaje += "<br><br><a style='color:#00d4ff' href='/?dir=";
    mensaje += codificarURL(carpeta);
    mensaje += "'>VOLVER</a></body></html>";
    server.send(400, "text/html; charset=utf-8", mensaje);
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.println("ADMINISTRADOR MICROSD V3");

  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  sdDisponible = SD.begin(SD_CS, SPI, 4000000);

  if (sdDisponible) {
    Serial.println("Tarjeta reconocida");
    Serial.print("Capacidad MB: ");
    Serial.println(SD.cardSize() / 1048576ULL);
  } else Serial.println("ERROR: No se reconoce la microSD");

  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid);
  Serial.println("Red: ADMIN_SD");
  Serial.println("Direccion: 192.168.4.1");

  server.on("/", HTTP_GET, mostrarArchivos);
  server.on("/download", HTTP_GET, descargarArchivo);
  server.on("/delete", HTTP_GET, borrarArchivo);
  server.on("/mkdir", HTTP_POST, crearCarpeta);
  server.on("/rmdir", HTTP_GET, borrarCarpeta);
  server.on("/upload", HTTP_POST, resultadoSubida, recibirArchivo);

  server.begin();
  Serial.println("Servidor web V3 iniciado");
}

void loop() {
  server.handleClient();
}
