/*
  PROBADOR AC/DC V4.0.1 - MODULO 13
  SERVIDOR WEB LIVIANO - DOS PAGINAS
  1) MONITOR: tipo, modo, tension, corriente y temperatura.
  2) REGISTROS: carpetas por modo, descarga y borrado.
  Solo visualizacion/administracion de archivos. No controla ensayos ni reles.
*/

#include <WebServer.h>
#include <LittleFS.h>
extern bool memoriaRegistrosDisponible();
extern uint32_t memoriaRegistrosTotal();
extern uint32_t memoriaRegistrosUsado();
extern void revisarSDySincronizarRegistros();

static WebServer servidorWeb(80);
static bool servidorWebIniciado = false;

extern String modoActualWeb;

static const char paginaWeb[] PROGMEM = R"rawliteral(
<!doctype html><html lang="es"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#101820"><title>PROBADOR AC/DC V4.0.1</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#101820;color:#e7edf2;font:15px Arial,sans-serif}
header{padding:17px;text-align:center;background:#172633;color:#56d7e8;font-weight:bold;font-size:21px}
nav{display:flex;gap:8px;padding:12px;max-width:900px;margin:auto}
button,.btn{border:1px solid #34505e;background:#1b2b37;color:#e7edf2;padding:11px 14px;border-radius:7px;cursor:pointer}
button.sel{background:#087f8c;border-color:#16b8c5}main{max-width:900px;margin:auto;padding:0 12px 20px}
.panel{background:#172633;border:1px solid #2b414e;border-radius:9px;padding:15px;margin-bottom:12px}
.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.metric{background:#101c25;border-radius:7px;padding:15px;min-width:0}
small,.muted{color:#9db0bc}.value{font-size:clamp(25px,6vw,39px);font-weight:bold;margin-top:8px;overflow-wrap:anywhere}
.unit{font-size:15px;color:#9db0bc}.cyan{color:#56d7e8}.green{color:#68e0a3}
.folder{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:13px;background:#101c25;border-radius:7px;margin:8px 0;cursor:pointer}
.file{display:flex;justify-content:space-between;align-items:center;gap:8px;border-top:1px solid #2b414e;padding:12px 2px;flex-wrap:wrap}
.file button{padding:8px 10px}.danger{border-color:#9d4545;color:#ffaaaa}.hidden{display:none}
#lista{margin-top:12px}.actions{display:flex;gap:7px;flex-wrap:wrap}.empty{padding:18px;text-align:center;color:#9db0bc}
@media(max-width:430px){nav button{flex:1;padding:10px 6px}.grid{gap:7px}.panel{padding:11px}.metric{padding:11px}}
</style></head><body>
<header>PROBADOR AC/DC V4.0.1</header>
<nav><button id="btnMonitor" class="sel" onclick="pagina('monitor')">MONITOR</button><button id="btnRegistros" onclick="pagina('registros')">REGISTROS</button></nav>
<main>
<section id="monitor">
 <div class="panel hidden" id="avisoMemoria"></div>
 <div class="panel"><small>TIPO DE ENSAYO</small><div class="value cyan" id="tipo">--</div><small>MODO</small><div class="value" id="modo">--</div></div>
 <div class="grid">
  <div class="panel metric"><small>TENSIÓN</small><div class="value green" id="tension">--</div><span class="unit">V</span></div>
  <div class="panel metric"><small>CORRIENTE</small><div class="value cyan" id="corriente">NO DISP.</div><span class="unit">A</span></div>
  <div class="panel metric"><small>TEMPERATURA</small><div class="value" id="temperatura">NO DISP.</div><span class="unit">°C</span></div>
 </div>
 <p class="muted" id="actualizacion">Esperando mediciones...</p>
</section>
<section id="registros" class="hidden">
 <div class="panel"><b>REGISTROS DE ENSAYOS</b><p class="muted">Cada ensayo finalizado agrega una fila al CSV de su modo.</p>
  <div class="actions" style="margin:10px 0"><button id="almESP32" class="sel" onclick="seleccionarAlmacen('ESP32')">MEMORIA ESP32</button><button id="almSD" onclick="seleccionarAlmacen('SD')">MICRO SD</button></div>
  <div id="estadoAlmacen" class="muted"></div>
  <div id="carpetas">
   <div class="folder" onclick="abrirCarpeta('AUTOMATICO')">📁 AUTOMÁTICO <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('MANUAL')">📁 MANUAL <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('CICLICO')">📁 CÍCLICO <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('DIRECTO')">📁 DIRECTO <span>›</span></div>
  </div>
  <div id="contenidoCarpeta" class="hidden">
   <div class="actions"><button onclick="volverCarpetas()">← CARPETAS</button><button class="danger" onclick="borrarTodos()">BORRAR CARPETA</button></div>
   <h3 id="tituloCarpeta"></h3><div id="lista"></div>
  </div>
 </div>
</section>
</main>
<script>
let carpetaActual='',almacenActual='ESP32';
function pagina(p){document.getElementById('monitor').classList.toggle('hidden',p!=='monitor');document.getElementById('registros').classList.toggle('hidden',p!=='registros');document.getElementById('btnMonitor').classList.toggle('sel',p==='monitor');document.getElementById('btnRegistros').classList.toggle('sel',p==='registros');if(p==='registros')verificarAlmacen();}
async function verificarAlmacen(){seleccionarAlmacen(almacenActual);}
function seleccionarAlmacen(a){almacenActual=a;document.getElementById('almESP32').classList.toggle('sel',a==='ESP32');document.getElementById('almSD').classList.toggle('sel',a==='SD');document.getElementById('estadoAlmacen').textContent=a==='ESP32'?'Registros conservados en la memoria interna del ESP32':'Copia secundaria en tarjeta microSD';document.getElementById('contenidoCarpeta').classList.add('hidden');document.getElementById('carpetas').classList.remove('hidden');}
async function actualizar(){try{let r=await fetch('/api/estado',{cache:'no-store'});if(!r.ok)throw 0;let d=await r.json();document.getElementById('tipo').textContent=d.tipo||'--';document.getElementById('modo').textContent=d.modo||'SIN ENSAYO';document.getElementById('tension').textContent=d.tension===null?'NO DISP.':Number(d.tension).toFixed(2);document.getElementById('corriente').textContent=d.corriente===null?'NO DISP.':Number(d.corriente).toFixed(3);document.getElementById('temperatura').textContent=d.temperatura===null?'NO DISP.':Number(d.temperatura).toFixed(1);document.getElementById('actualizacion').textContent='Actualización en tiempo real';let m=await (await fetch('/api/memoria',{cache:'no-store'})).json();let aviso=document.getElementById('avisoMemoria');if(!m.disponible){aviso.classList.remove('hidden');aviso.textContent='ATENCIÓN: memoria de registros ESP32 no disponible. Revisar partición LittleFS.';aviso.style.color='#ffaaaa';}else if(m.porcentaje>=90){aviso.classList.remove('hidden');aviso.textContent='MEMORIA ESP32 CASI LLENA ('+m.porcentaje+'%). Descargue o borre registros.';aviso.style.color='#ffaaaa';}else if(m.porcentaje>=80){aviso.classList.remove('hidden');aviso.textContent='ADVERTENCIA: memoria ESP32 ocupada al '+m.porcentaje+'%.';aviso.style.color='#ffd27a';}else{aviso.classList.add('hidden');}}catch(e){document.getElementById('actualizacion').textContent='Sin comunicación con el ESP32';}}
async function abrirCarpeta(m){carpetaActual=m;document.getElementById('carpetas').classList.add('hidden');document.getElementById('contenidoCarpeta').classList.remove('hidden');document.getElementById('tituloCarpeta').textContent=m+' - '+almacenActual;await cargarLista();}
function volverCarpetas(){document.getElementById('carpetas').classList.remove('hidden');document.getElementById('contenidoCarpeta').classList.add('hidden');}
async function cargarLista(){let box=document.getElementById('lista');box.innerHTML='Cargando...';try{let r=await fetch('/api/registros?modo='+encodeURIComponent(carpetaActual)+'&almacen='+almacenActual);let d=await r.json();if(!d.disponible){box.innerHTML='<div class="empty">ALMACEN NO DISPONIBLE</div>';return;}if(!d.archivos||!d.archivos.length){box.innerHTML='<div class="empty">No hay registros guardados</div>';return;}box.innerHTML='';d.archivos.forEach(n=>{let row=document.createElement('div');row.className='file';let name=document.createElement('span');name.textContent=n.nombre+' ('+n.bytes+' bytes)';let actions=document.createElement('div');actions.className='actions';let dl=document.createElement('button');dl.textContent='DESCARGAR';dl.onclick=()=>location.href='/descargar?modo='+encodeURIComponent(carpetaActual)+'&almacen='+almacenActual+'&archivo='+encodeURIComponent(n.nombre);let del=document.createElement('button');del.textContent='BORRAR';del.className='danger';del.onclick=()=>borrarArchivo(n.nombre);actions.append(dl,del);row.append(name,actions);box.append(row);});}catch(e){box.textContent='Error leyendo registros';}}
async function borrarArchivo(n){if(!confirm('¿Borrar '+n+' de '+almacenActual+'?'))return;let r=await fetch('/api/borrar?modo='+encodeURIComponent(carpetaActual)+'&almacen='+almacenActual+'&archivo='+encodeURIComponent(n),{method:'POST'});if(r.ok)cargarLista();else alert('No se pudo borrar el archivo');}
async function borrarTodos(){if(!confirm('¿Borrar TODOS los registros de '+carpetaActual+' en '+almacenActual+'? Esta acción no se puede deshacer.'))return;let r=await fetch('/api/borrar-todos?modo='+encodeURIComponent(carpetaActual)+'&almacen='+almacenActual,{method:'POST'});if(r.ok)cargarLista();else alert('No se pudo borrar la carpeta');}
actualizar();setInterval(actualizar,1000);
</script></body></html>
)rawliteral";

static String webEscaparJSON(const String& s) {
  String o; o.reserve(s.length()+8);
  for (size_t i=0;i<s.length();i++) {
    char c=s[i];
    if(c=='"'||c=='\\'){o+='\\';o+=c;}
    else if(c=='\n')o+="\\n";
    else if(c=='\r')o+="\\r";
    else if((uint8_t)c>=0x20)o+=c;
  }
  return o;
}

static String webCarpeta(const String& modo) {
  if(modo=="AUTOMATICO") return "/REGISTROS/AUTOMATICO";
  if(modo=="MANUAL") return "/REGISTROS/MANUAL";
  if(modo=="CICLICO") return "/REGISTROS/CICLICO";
  if(modo=="DIRECTO") return "/REGISTROS/DIRECTO";
  return "";
}

static bool webNombreValido(const String& n) {
  return n.startsWith("ENSAYO_") && n.endsWith(".csv") &&
         n.indexOf('/')<0 && n.indexOf('\\')<0 && n.indexOf("..")<0;
}

static void webEnviarEstado() {
  float v = NAN;
  if (tipoMedicion == "DC" && ina219OK) v = leerTensionDC();
  else if (tipoMedicion == "AC" && ads1115OK) v = leerTensionAC();
  float a = leerCorrienteACS_A();
  float t = leerTemperaturaC();
  String j="{\"tipo\":\""+webEscaparJSON(tipoMedicion)+"\",";
  j+="\"modo\":\""+webEscaparJSON(modoActualWeb)+"\",";
  j+="\"tension\":";
  if(isfinite(v)) j+=String(v,3); else j+="null";
  j+=",\"corriente\":";
  if(isfinite(a)) j+=String(a,4); else j+="null";
  j+=",\"temperatura\":";
  if(isfinite(t)) j+=String(t,2); else j+="null";
  j+="}";
  servidorWeb.send(200,"application/json; charset=utf-8",j);
}

static bool webFSDisponible(const String& almacen) {
  return almacen == "SD" ? sdOK : memoriaRegistrosDisponible();
}
static fs::FS& webFS(const String& almacen) {
  if (almacen == "SD") return SD;
  return LittleFS;
}
static void webListarRegistros() {
  String almacen=servidorWeb.arg("almacen");
  if(almacen!="SD" && almacen!="ESP32") almacen="ESP32";
  if(!webFSDisponible(almacen)){servidorWeb.send(200,"application/json","{\"disponible\":false,\"archivos\":[]}");return;}
  fs::FS& sistema=webFS(almacen);
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  if(carpeta.length()==0){servidorWeb.send(400,"application/json","{\"error\":\"modo invalido\"}");return;}
  String j="{\"disponible\":true,\"archivos\":[";
  File dir=sistema.open(carpeta.c_str());
  bool primero=true;
  if(dir && dir.isDirectory()){
    File f=dir.openNextFile();
    while(f){
      if(!f.isDirectory()){
        String nombre=String(f.name());int p=nombre.lastIndexOf('/');if(p>=0)nombre=nombre.substring(p+1);
        if(webNombreValido(nombre)){if(!primero)j+=",";j+="{\"nombre\":\""+webEscaparJSON(nombre)+"\",\"bytes\":"+String((unsigned long)f.size())+"}";primero=false;}
      }
      f.close();f=dir.openNextFile();
    }
    dir.close();
  }
  j+="]}";
  servidorWeb.send(200,"application/json; charset=utf-8",j);
}
static void webDescargar() {
  String almacen=servidorWeb.arg("almacen");if(almacen!="SD" && almacen!="ESP32")almacen="ESP32";
  if(!webFSDisponible(almacen)){servidorWeb.send(503,"text/plain","ALMACEN NO DISPONIBLE");return;}
  fs::FS& sistema=webFS(almacen);
  String carpeta=webCarpeta(servidorWeb.arg("modo")),nombre=servidorWeb.arg("archivo");
  if(carpeta.length()==0||!webNombreValido(nombre)){servidorWeb.send(400,"text/plain","Solicitud invalida");return;}
  String ruta=carpeta+"/"+nombre;if(!sistema.exists(ruta.c_str())){servidorWeb.send(404,"text/plain","Archivo no encontrado");return;}
  File f=sistema.open(ruta.c_str(),FILE_READ);if(!f){servidorWeb.send(500,"text/plain","No se pudo abrir");return;}
  servidorWeb.sendHeader("Content-Disposition","attachment; filename="+nombre);servidorWeb.streamFile(f,"text/csv");f.close();
}
static void webBorrarArchivo() {
  String almacen=servidorWeb.arg("almacen");if(almacen!="SD" && almacen!="ESP32")almacen="ESP32";
  if(!webFSDisponible(almacen)){servidorWeb.send(503,"text/plain","ALMACEN NO DISPONIBLE");return;}
  fs::FS& sistema=webFS(almacen);
  String carpeta=webCarpeta(servidorWeb.arg("modo")),nombre=servidorWeb.arg("archivo");
  if(carpeta.length()==0||!webNombreValido(nombre)){servidorWeb.send(400,"text/plain","Solicitud invalida");return;}
  String ruta=carpeta+"/"+nombre;if(!sistema.exists(ruta.c_str())||!sistema.remove(ruta.c_str())){servidorWeb.send(404,"text/plain","No se pudo borrar");return;}
  servidorWeb.send(200,"text/plain","OK");
}
static void webBorrarTodos() {
  String almacen=servidorWeb.arg("almacen");if(almacen!="SD" && almacen!="ESP32")almacen="ESP32";
  if(!webFSDisponible(almacen)){servidorWeb.send(503,"text/plain","ALMACEN NO DISPONIBLE");return;}
  fs::FS& sistema=webFS(almacen);String carpeta=webCarpeta(servidorWeb.arg("modo"));
  if(carpeta.length()==0){servidorWeb.send(400,"text/plain","Modo invalido");return;}
  File dir=sistema.open(carpeta.c_str());
  if(dir&&dir.isDirectory()){File f=dir.openNextFile();while(f){String nombre=String(f.name());int p=nombre.lastIndexOf('/');if(p>=0)nombre=nombre.substring(p+1);f.close();if(webNombreValido(nombre))sistema.remove((carpeta+"/"+nombre).c_str());f=dir.openNextFile();}dir.close();}
  servidorWeb.send(200,"text/plain","OK");
}
static void webEnviarMemoria() {
  bool ok=memoriaRegistrosDisponible();uint32_t total=memoriaRegistrosTotal(),usado=memoriaRegistrosUsado();
  uint32_t pct=(ok&&total)?(uint32_t)((uint64_t)usado*100ULL/total):0;
  String j="{\"disponible\":"+String(ok?"true":"false")+",\"usado\":"+String(usado)+",\"total\":"+String(total)+",\"porcentaje\":"+String(pct)+"}";
  servidorWeb.send(200,"application/json",j);
}

void iniciarServidorWeb() {
  servidorWeb.on("/",HTTP_GET,[](){servidorWeb.send_P(200,"text/html; charset=utf-8",paginaWeb);});
  servidorWeb.on("/api/estado",HTTP_GET,webEnviarEstado);
  servidorWeb.on("/api/memoria",HTTP_GET,webEnviarMemoria);
  servidorWeb.on("/api/sd",HTTP_GET,[](){servidorWeb.send(200,"application/json",sdOK ? "{\"disponible\":true}" : "{\"disponible\":false}");});
  servidorWeb.on("/api/registros",HTTP_GET,webListarRegistros);
  servidorWeb.on("/descargar",HTTP_GET,webDescargar);
  servidorWeb.on("/api/borrar",HTTP_POST,webBorrarArchivo);
  servidorWeb.on("/api/borrar-todos",HTTP_POST,webBorrarTodos);
  servidorWeb.onNotFound([](){servidorWeb.send(404,"text/plain","No encontrado");});
  servidorWeb.begin();servidorWebIniciado=true;
  Serial.println("SERVIDOR WEB LIVIANO INICIADO");
  if(WiFi.status()==WL_CONNECTED){Serial.print("PANEL WEB: http://");Serial.println(WiFi.localIP());}
}

void atenderServidorWeb() {
  revisarSDySincronizarRegistros();
  if(servidorWebIniciado)servidorWeb.handleClient();
}
