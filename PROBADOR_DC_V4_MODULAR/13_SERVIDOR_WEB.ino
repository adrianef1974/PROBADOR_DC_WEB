/*
  PROBADOR DC V4 - MODULO 13
  SERVIDOR WEB LIVIANO - DOS PAGINAS
  1) MONITOR: tipo, modo, tension, corriente y temperatura.
  2) REGISTROS: carpetas por modo, descarga y borrado.
  Solo visualizacion/administracion de archivos. No controla ensayos ni reles.
*/

#include <WebServer.h>

static WebServer servidorWeb(80);
static bool servidorWebIniciado = false;

extern String modoActualWeb;

static const char paginaWeb[] PROGMEM = R"rawliteral(
<!doctype html><html lang="es"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#101820"><title>PROBADOR DC V4</title>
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
canvas{width:100%;height:145px;display:block;background:#0d161d;border-radius:6px}
.folder{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:13px;background:#101c25;border-radius:7px;margin:8px 0;cursor:pointer}
.file{display:flex;justify-content:space-between;align-items:center;gap:8px;border-top:1px solid #2b414e;padding:12px 2px;flex-wrap:wrap}
.file button{padding:8px 10px}.danger{border-color:#9d4545;color:#ffaaaa}.hidden{display:none}
#lista{margin-top:12px}.actions{display:flex;gap:7px;flex-wrap:wrap}.empty{padding:18px;text-align:center;color:#9db0bc}
@media(max-width:430px){nav button{flex:1;padding:10px 6px}.grid{gap:7px}.panel{padding:11px}.metric{padding:11px}}
</style></head><body>
<header>PROBADOR DC V4</header>
<nav><button id="btnMonitor" class="sel" onclick="pagina('monitor')">MONITOR</button><button id="btnRegistros" onclick="pagina('registros')">REGISTROS</button></nav>
<main>
<section id="monitor">
 <div class="panel"><small>TIPO DE ENSAYO</small><div class="value cyan" id="tipo">--</div><small>MODO</small><div class="value" id="modo">--</div></div>
 <div class="grid">
  <div class="panel metric"><small>TENSIÓN</small><div class="value green" id="tension">--</div><span class="unit">V</span></div>
  <div class="panel metric"><small>CORRIENTE</small><div class="value cyan" id="corriente">NO DISP.</div><span class="unit">A</span></div>
  <div class="panel metric"><small>TEMPERATURA</small><div class="value" id="temperatura">NO DISP.</div><span class="unit">°C</span></div>
 </div>
 <div class="panel"><small>GRÁFICA DE TENSIÓN</small><canvas id="grafico"></canvas></div>
 <p class="muted" id="actualizacion">Esperando mediciones...</p>
</section>
<section id="registros" class="hidden">
 <div class="panel"><b>REGISTROS DE ENSAYOS</b><p class="muted">Cada ensayo se guarda en un CSV independiente.</p>
  <div id="carpetas">
   <div class="folder" onclick="abrirCarpeta('AUTOMATICO')">📁 AUTOMÁTICO <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('MANUAL')">📁 MANUAL <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('CICLICO')">📁 CÍCLICO <span>›</span></div>
   <div class="folder" onclick="abrirCarpeta('DIRECTO')">📁 DIRECTO <span>›</span></div>
  </div>
  <div id="contenidoCarpeta" class="hidden">
   <div class="actions"><button onclick="volverCarpetas()">← CARPETAS</button><button onclick="descargarTodos()">DESCARGAR ARCHIVOS</button><button class="danger" onclick="borrarTodos()">BORRAR CARPETA</button></div>
   <h3 id="tituloCarpeta"></h3><div id="lista"></div>
  </div>
 </div>
</section>
</main>
<script>
let carpetaActual='',puntos=[],ultimoValor=null;
function pagina(p){document.getElementById('monitor').classList.toggle('hidden',p!=='monitor');document.getElementById('registros').classList.toggle('hidden',p!=='registros');document.getElementById('btnMonitor').classList.toggle('sel',p==='monitor');document.getElementById('btnRegistros').classList.toggle('sel',p==='registros');}
function dibujar(){const c=document.getElementById('grafico'),w=c.clientWidth||320,h=145,d=window.devicePixelRatio||1;c.width=w*d;c.height=h*d;const x=c.getContext('2d');x.setTransform(d,0,0,d,0,0);x.clearRect(0,0,w,h);x.strokeStyle='#29414d';for(let i=1;i<5;i++){x.beginPath();x.moveTo(5,h*i/5);x.lineTo(w-5,h*i/5);x.stroke()}if(puntos.length<2)return;let mn=Math.min(...puntos),mx=Math.max(...puntos);if(mx===mn){mx+=.5;mn-=.5}x.strokeStyle='#68e0a3';x.lineWidth=2;x.beginPath();puntos.forEach((v,i)=>{let px=5+i*(w-10)/(puntos.length-1),py=h-7-(v-mn)*(h-14)/(mx-mn);i?x.lineTo(px,py):x.moveTo(px,py)});x.stroke()}
async function actualizar(){try{let r=await fetch('/api/estado',{cache:'no-store'});if(!r.ok)throw 0;let d=await r.json();document.getElementById('tipo').textContent=d.tipo||'--';document.getElementById('modo').textContent=d.modo||'SIN ENSAYO';document.getElementById('tension').textContent=d.tension===null?'NO DISP.':Number(d.tension).toFixed(2);document.getElementById('corriente').textContent='NO DISP.';document.getElementById('temperatura').textContent='NO DISP.';if(d.tension!==null){puntos.push(Number(d.tension));if(puntos.length>60)puntos.shift();dibujar()}document.getElementById('actualizacion').textContent='Actualización en tiempo real';}catch(e){document.getElementById('actualizacion').textContent='Sin comunicación con el ESP32';}}
async function abrirCarpeta(m){carpetaActual=m;document.getElementById('carpetas').classList.add('hidden');document.getElementById('contenidoCarpeta').classList.remove('hidden');document.getElementById('tituloCarpeta').textContent=m;await cargarLista()}
function volverCarpetas(){document.getElementById('carpetas').classList.remove('hidden');document.getElementById('contenidoCarpeta').classList.add('hidden')}
async function cargarLista(){let box=document.getElementById('lista');box.innerHTML='Cargando...';try{let r=await fetch('/api/registros?modo='+encodeURIComponent(carpetaActual));let d=await r.json();if(!d.archivos||!d.archivos.length){box.innerHTML='<div class="empty">No hay registros guardados</div>';return}box.innerHTML='';d.archivos.forEach(n=>{let row=document.createElement('div');row.className='file';let name=document.createElement('span');name.textContent=n.nombre+' ('+n.bytes+' bytes)';let actions=document.createElement('div');actions.className='actions';let dl=document.createElement('button');dl.textContent='DESCARGAR';dl.onclick=()=>location.href='/descargar?modo='+encodeURIComponent(carpetaActual)+'&archivo='+encodeURIComponent(n.nombre);let del=document.createElement('button');del.textContent='BORRAR';del.className='danger';del.onclick=()=>borrarArchivo(n.nombre);actions.append(dl,del);row.append(name,actions);box.append(row)})}catch(e){box.textContent='Error leyendo la microSD'}}
async function borrarArchivo(n){if(!confirm('¿Borrar '+n+'?'))return;let r=await fetch('/api/borrar?modo='+encodeURIComponent(carpetaActual)+'&archivo='+encodeURIComponent(n),{method:'POST'});if(r.ok)cargarLista();else alert('No se pudo borrar el archivo')}
function descargarTodos(){alert('Se descargan los archivos individualmente desde la lista.')}
async function borrarTodos(){if(!confirm('¿Borrar TODOS los registros de '+carpetaActual+'? Esta acción no se puede deshacer.'))return;let r=await fetch('/api/borrar-todos?modo='+encodeURIComponent(carpetaActual),{method:'POST'});if(r.ok)cargarLista();else alert('No se pudo borrar la carpeta')}
window.addEventListener('resize',dibujar);actualizar();setInterval(actualizar,1000);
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
  bool dc=(tipoMedicion=="DC");
  bool disponible=dc && ina219OK;
  String j="{\"tipo\":\""+webEscaparJSON(tipoMedicion)+"\",";
  j+="\"modo\":\""+webEscaparJSON(modoActualWeb)+"\",";
  j+="\"tension\":";
  if(disponible){float v=ina219.getBusVoltage_V();if(!isnan(v)&&!isinf(v))j+=String(v,3);else j+="null";}
  else j+="null";
  j+="}";
  servidorWeb.send(200,"application/json; charset=utf-8",j);
}

static void webListarRegistros() {
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  if(carpeta.length()==0){servidorWeb.send(400,"application/json","{\"error\":\"modo invalido\"}");return;}
  String j="{\"archivos\":[";
  File dir=SD.open(carpeta.c_str());
  bool primero=true;
  if(dir && dir.isDirectory()){
    File f=dir.openNextFile();
    while(f){
      if(!f.isDirectory()){
        String nombre=String(f.name());
        int p=nombre.lastIndexOf('/');if(p>=0)nombre=nombre.substring(p+1);
        if(webNombreValido(nombre)){
          if(!primero)j+=",";
          j+="{\"nombre\":\""+webEscaparJSON(nombre)+"\",\"bytes\":"+String((unsigned long)f.size())+"}";
          primero=false;
        }
      }
      f.close();f=dir.openNextFile();
    }
    dir.close();
  }
  j+="]}";
  servidorWeb.send(200,"application/json; charset=utf-8",j);
}

static void webDescargar() {
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  String nombre=servidorWeb.arg("archivo");
  if(carpeta.length()==0||!webNombreValido(nombre)){servidorWeb.send(400,"text/plain","Solicitud invalida");return;}
  String ruta=carpeta+"/"+nombre;
  if(!SD.exists(ruta.c_str())){servidorWeb.send(404,"text/plain","Archivo no encontrado");return;}
  File f=SD.open(ruta.c_str(),FILE_READ);
  if(!f){servidorWeb.send(500,"text/plain","No se pudo abrir");return;}
  servidorWeb.sendHeader("Content-Disposition","attachment; filename="+nombre);
  servidorWeb.streamFile(f,"text/csv");
  f.close();
}

static void webBorrarArchivo() {
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  String nombre=servidorWeb.arg("archivo");
  if(carpeta.length()==0||!webNombreValido(nombre)){servidorWeb.send(400,"text/plain","Solicitud invalida");return;}
  String ruta=carpeta+"/"+nombre;
  if(!SD.exists(ruta.c_str())||!SD.remove(ruta.c_str())){servidorWeb.send(404,"text/plain","No se pudo borrar");return;}
  servidorWeb.send(200,"text/plain","OK");
}

static void webBorrarTodos() {
  String carpeta=webCarpeta(servidorWeb.arg("modo"));
  if(carpeta.length()==0){servidorWeb.send(400,"text/plain","Modo invalido");return;}
  File dir=SD.open(carpeta.c_str());
  if(dir&&dir.isDirectory()){
    File f=dir.openNextFile();
    while(f){
      String nombre=String(f.name());int p=nombre.lastIndexOf('/');if(p>=0)nombre=nombre.substring(p+1);
      f.close();
      if(webNombreValido(nombre))SD.remove((carpeta+"/"+nombre).c_str());
      f=dir.openNextFile();
    }
    dir.close();
  }
  servidorWeb.send(200,"text/plain","OK");
}

void iniciarServidorWeb() {
  servidorWeb.on("/",HTTP_GET,[](){servidorWeb.send_P(200,"text/html; charset=utf-8",paginaWeb);});
  servidorWeb.on("/api/estado",HTTP_GET,webEnviarEstado);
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
  if(servidorWebIniciado)servidorWeb.handleClient();
}
