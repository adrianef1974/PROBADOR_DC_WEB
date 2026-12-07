/*
  PROBADOR DC V4 - MODULO 13
  SERVIDOR WEB / PANEL DE VISUALIZACION
  Solo lectura. No ejecuta ensayos ni controla reles o potencia.
*/

#include <WebServer.h>

static WebServer servidorWeb(80);
static bool servidorWebIniciado = false;

static const char paginaWeb[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#080d13">
<title>PROBADOR DC V4</title>
<style>
*{box-sizing:border-box}
body{margin:0;background:#080d13;color:#dce8ef;font-family:Arial,sans-serif}
header{background:#111d29;padding:18px;text-align:center;color:#00e5ff;font-size:22px;font-weight:bold}
.sub{color:#91a9bc;font-size:12px;text-align:center;margin-top:6px}
main{max-width:900px;margin:auto;padding:12px}
.panel{background:#101a25;border:1px solid #26394a;border-radius:9px;padding:15px;margin-bottom:12px}
.titulo{color:#91a9bc;font-size:13px}
.valor{font-size:34px;font-weight:bold;margin:8px 0}
.voltaje{color:#00ff91}.corriente{color:#00d9ff}
.estado{font-size:17px;font-weight:bold;color:#00ff91}
.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.dato{background:#0b141e;border:1px solid #26394a;border-radius:7px;padding:12px}
.dato span{display:block;color:#91a9bc;font-size:12px;margin-bottom:7px}
.dato strong{font-size:15px}
.ok{color:#00ff91}.no{color:#ffbd59}.pendiente{color:#91a9bc}
canvas{width:100%;height:150px;background:#050b10;border:1px solid #26394a;border-radius:5px;display:block}
.pie{text-align:center;color:#71899a;font-size:11px;padding:12px}
@media(max-width:480px){.grid{grid-template-columns:1fr 1fr}.valor{font-size:28px}}
</style>
</head>
<body>
<header>PROBADOR DC V4<div class="sub">PANEL DE MONITOREO LOCAL</div></header>
<main>
 <section class="panel">
  <div class="titulo">CONEXION WIFI</div>
  <div class="estado" id="wifi">CONSULTANDO...</div>
  <div class="sub" id="ssid">--</div>
  <div class="sub" id="ip">IP: --</div>
 </section>

 <section class="panel">
  <div class="titulo">SELECCION DE MEDICION</div>
  <div class="valor" id="tipo">--</div>
  <div class="sub">Seleccion indicada por el menu local del equipo.</div>
 </section>

 <div class="grid">
  <section class="panel">
   <div class="titulo">TENSION BUS INA219</div>
   <div class="valor voltaje"><span id="voltaje">--.--</span> V</div>
  </section>
  <section class="panel">
   <div class="titulo">CORRIENTE INA219</div>
   <div class="valor corriente"><span id="corriente">--.---</span> mA</div>
  </section>
 </div>

 <section class="panel">
  <div class="titulo">EVOLUCION DE LECTURAS INA219</div>
  <p class="sub">Graficos de las lecturas recibidas. No representan un ensayo de carga.</p>
  <div class="titulo">TENSION (V)</div><canvas id="graficoV"></canvas>
  <div class="titulo" style="margin-top:12px">CORRIENTE (mA)</div><canvas id="graficoA"></canvas>
 </section>

 <section class="panel">
  <div class="titulo" style="margin-bottom:12px">ESTADO DE LOS MODULOS</div>
  <div class="grid">
   <div class="dato"><span>ESP32</span><strong class="ok">INICIADO</strong></div>
   <div class="dato"><span>INA219</span><strong id="ina" class="pendiente">CONSULTANDO</strong></div>
   <div class="dato"><span>MICRO SD</span><strong id="sd" class="pendiente">CONSULTANDO</strong></div>
   <div class="dato"><span>ADS1115</span><strong class="pendiente">PENDIENTE</strong></div>
   <div class="dato"><span>ACS712</span><strong class="pendiente">PENDIENTE</strong></div>
   <div class="dato"><span>ZMPT101B</span><strong class="pendiente">PENDIENTE</strong></div>
   <div class="dato"><span>ENSAYOS / POTENCIA</span><strong class="no">DESHABILITADOS</strong></div>
   <div class="dato"><span>SERVIDOR WEB</span><strong class="ok">ACTIVO</strong></div>
  </div>
 </section>
 <div class="pie">PROBADOR DC V4 · Panel local de solo lectura · Actualizacion automatica</div>
</main>
<script>
const datosV=[];
const datosA=[];
const MAX=60;

function agregarDato(lista,valor){
 lista.push(valor);
 if(lista.length>MAX)lista.shift();
}

function dibujar(id,datos,color){
 const c=document.getElementById(id);
 const w=c.clientWidth||320;
 const h=150;
 const dpr=window.devicePixelRatio||1;
 c.width=w*dpr;c.height=h*dpr;
 const ctx=c.getContext('2d');
 ctx.setTransform(dpr,0,0,dpr,0,0);
 ctx.clearRect(0,0,w,h);
 ctx.strokeStyle='#28404e';ctx.lineWidth=1;
 for(let i=1;i<5;i++){
  const y=(h/5)*i;ctx.beginPath();ctx.moveTo(8,y);ctx.lineTo(w-8,y);ctx.stroke();
 }
 if(datos.length<2)return;
 let min=Math.min.apply(null,datos);
 let max=Math.max.apply(null,datos);
 if(max===min){max+=1;min-=1;}
 ctx.beginPath();ctx.strokeStyle=color;ctx.lineWidth=2;
 datos.forEach((v,i)=>{
  const x=8+(i/(MAX-1))*(w-16);
  const y=h-8-((v-min)/(max-min))*(h-16);
  if(i===0)ctx.moveTo(x,y);else ctx.lineTo(x,y);
 });
 ctx.stroke();
}

function estadoElemento(id,texto,ok){
 const e=document.getElementById(id);
 e.textContent=texto;
 e.className=ok?'ok':'no';
}

async function actualizar(){
 try{
  const respuesta=await fetch('/api/estado',{cache:'no-store'});
  if(!respuesta.ok)throw new Error('HTTP');
  const d=await respuesta.json();

  estadoElemento('wifi',d.wifi_conectado?'CONECTADO':'DESCONECTADO',d.wifi_conectado);
  document.getElementById('ssid').textContent=d.ssid||'Sin red';
  document.getElementById('ip').textContent='IP: '+(d.ip||'--');
  document.getElementById('tipo').textContent=d.tipo_medicion||'--';

  estadoElemento('ina',d.ina219_ok?'DETECTADO':'NO DISPONIBLE',d.ina219_ok);
  estadoElemento('sd',d.sd_ok?'DETECTADA':'NO DISPONIBLE',d.sd_ok);

  if(d.ina219_ok){
   const v=Number(d.bus_v);
   const a=Number(d.current_ma);
   document.getElementById('voltaje').textContent=v.toFixed(2);
   document.getElementById('corriente').textContent=a.toFixed(2);
   agregarDato(datosV,v);agregarDato(datosA,a);
   dibujar('graficoV',datosV,'#00ff91');
   dibujar('graficoA',datosA,'#00d9ff');
  }else{
   document.getElementById('voltaje').textContent='--.--';
   document.getElementById('corriente').textContent='--.---';
  }
 }catch(e){
  estadoElemento('wifi','SIN RESPUESTA DEL EQUIPO',false);
 }
}
window.addEventListener('resize',()=>{
 dibujar('graficoV',datosV,'#00ff91');
 dibujar('graficoA',datosA,'#00d9ff');
});
actualizar();
setInterval(actualizar,1000);
</script>
</body>
</html>
)rawliteral";

static String webEscaparJSON(const String& entrada) {
  String salida;
  salida.reserve(entrada.length() + 8);

  for (size_t i = 0; i < entrada.length(); i++) {
    char c = entrada[i];

    if (c == '\"' || c == '\\') {
      salida += '\\';
      salida += c;
    } else if (c == '\n') {
      salida += "\\n";
    } else if (c == '\r') {
      salida += "\\r";
    } else if ((uint8_t)c >= 0x20) {
      salida += c;
    }
  }

  return salida;
}

static void webEnviarEstado() {
  bool conectado = (WiFi.status() == WL_CONNECTED);

  String ssid = conectado ? WiFi.SSID() : "";
  String ip = conectado ? WiFi.localIP().toString() : "";

  String json;
  json.reserve(220);

  json += "{";
  json += "\"wifi_conectado\":";
  json += conectado ? "true" : "false";
  json += ",\"ssid\":\"";
  json += webEscaparJSON(ssid);
  json += "\",\"ip\":\"";
  json += ip;
  json += "\",\"tipo_medicion\":\"";
  json += webEscaparJSON(tipoMedicion);
  json += "\",\"ina219_ok\":";
  json += ina219OK ? "true" : "false";
  json += ",\"sd_ok\":";
  json += sdOK ? "true" : "false";

  if (ina219OK) {
    float busV = ina219.getBusVoltage_V();
    float corrienteMA = ina219.getCurrent_mA();

    json += ",\"bus_v\":";
    json += String(busV, 3);
    json += ",\"current_ma\":";
    json += String(corrienteMA, 2);
  } else {
    json += ",\"bus_v\":null,\"current_ma\":null";
  }

  json += "}";

  servidorWeb.send(200, "application/json; charset=utf-8", json);
}

void iniciarServidorWeb() {
  servidorWeb.on("/", HTTP_GET, []() {
    servidorWeb.send_P(200, "text/html; charset=utf-8", paginaWeb);
  });

  servidorWeb.on("/api/estado", HTTP_GET, webEnviarEstado);

  servidorWeb.onNotFound([]() {
    servidorWeb.send(404, "text/plain; charset=utf-8", "Recurso no encontrado");
  });

  servidorWeb.begin();
  servidorWebIniciado = true;

  Serial.println("SERVIDOR WEB INICIADO");
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("PANEL WEB: http://");
    Serial.println(WiFi.localIP());
  }
}

void atenderServidorWeb() {
  if (servidorWebIniciado) {
    servidorWeb.handleClient();
  }
}
