// SISTEMA Y MEMORIA SD: estado, listado, descarga web, borrado y respaldo de CSV.
extern bool memoriaRegistrosDisponible();
extern uint32_t memoriaRegistrosTotal();
extern uint32_t memoriaRegistrosUsado();

static String memoriaEnKB(uint32_t bytes) { return String(bytes/1024)+" KB"; }
static String memoriaEnMB(uint32_t bytes) { return String(bytes/(1024UL*1024UL))+" MB"; }

static void mostrarPaginaMemoriaESP32(byte pagina) {
  if(!lcdOK) {
    Serial.printf("RAM libre:%u RAM minima:%u FLASH:%u PROGRAMA:%u LIBRE:%u PSRAM:%u SD:%s\n",
      ESP.getFreeHeap(),ESP.getMinFreeHeap(),ESP.getFlashChipSize(),ESP.getSketchSize(),
      ESP.getFreeSketchSpace(),ESP.getPsramSize(),sdOK?"OK":"NO");
    return;
  }
  lcd->clear();
  escribirLinea(0,"MEMORIA DEL ESP32");
  if(pagina==0) {
    escribirLinea(1,"RAM LIBRE: "+memoriaEnKB(ESP.getFreeHeap()));
    escribirLinea(2,"RAM MINIMA: "+memoriaEnKB(ESP.getMinFreeHeap()));
    escribirLinea(3,"SW: SIGUIENTE");
  } else if(pagina==1) {
    escribirLinea(1,"FLASH: "+memoriaEnMB(ESP.getFlashChipSize()));
    escribirLinea(2,"PROGRAMA: "+memoriaEnKB(ESP.getSketchSize()));
    escribirLinea(3,"LIBRE OTA: "+memoriaEnKB(ESP.getFreeSketchSpace()));
  } else {
    uint32_t total=memoriaRegistrosTotal(), usado=memoriaRegistrosUsado();
    uint32_t porcentaje=(memoriaRegistrosDisponible() && total)?(uint32_t)((uint64_t)usado*100ULL/total):0;
    escribirLinea(1,memoriaRegistrosDisponible()?"ARCHIVOS: "+memoriaEnKB(usado):"LITTLEFS: NO DISP.");
    escribirLinea(2,memoriaRegistrosDisponible()?"OCUPADO: "+String(porcentaje)+"%":"REVISAR PARTICION");
    if(porcentaje>=90) escribirLinea(3,"CRITICA: DESCARGAR");
    else if(porcentaje>=80) escribirLinea(3,"AVISO: CASI LLENA");
    else escribirLinea(3,sdOK?"SD: OK - SW VOLVER":"SD: NO DISP. SW");
  }
  while(digitalRead(PIN_SW)==LOW) delay(10);
  while(true) {
    atenderServidorWeb();
    if(digitalRead(PIN_SW)==LOW) {
      delay(160); while(digitalRead(PIN_SW)==LOW) delay(10);
      if(pagina>=2) return;
      mostrarPaginaMemoriaESP32(pagina+1); return;
    }
    delay(10);
  }
}

static String rutaCarpetaRegistro(byte modo) {
  const char* const rutas[]={"/REGISTROS/AUTOMATICO","/REGISTROS/MANUAL","/REGISTROS/CICLICO","/REGISTROS/DIRECTO"};
  return modo<4?String(rutas[modo]):String("");
}

static void administrarCarpetaSD(byte modo) {
  if(!sdOK){mensaje("MICRO SD","NO DISPONIBLE");return;}
  String carpeta=rutaCarpetaRegistro(modo);
  String nombres[20]; const char* opciones[21]; byte cantidad=0;
  File dir=SD.open(carpeta.c_str());
  if(dir && dir.isDirectory()) {
    File f=dir.openNextFile();
    while(f && cantidad<20) {
      if(!f.isDirectory()) {
        String nombre=String(f.name()); int p=nombre.lastIndexOf('/');
        if(p>=0) nombre=nombre.substring(p+1);
        if(nombre.endsWith(".csv")) nombres[cantidad++]=nombre;
      }
      f.close(); f=dir.openNextFile();
    }
    dir.close();
  }
  if(cantidad==0){mensaje("SIN REGISTROS","CARPETA VACIA");return;}
  for(byte i=0;i<cantidad;i++) opciones[i]=nombres[i].c_str();
  opciones[cantidad]="VOLVER";
  int n=menuLista("ARCHIVOS CSV",opciones,cantidad+1);
  if(n<0 || n>=cantidad) return;
  String ruta=carpeta+"/"+nombres[n];
  File f=SD.open(ruta.c_str(),FILE_READ);
  uint32_t bytes=f?f.size():0; if(f)f.close();
  String info=nombres[n]+" "+String(bytes)+" B";
  const char* const acciones[]={"ELIMINAR","VOLVER"};
  mensaje("ARCHIVO SELECCION",info.c_str());
  int a=menuLista("ADMINISTRAR ARCHIVO",acciones,2);
  if(a==0) {
    const char* const confirma[]={"CONFIRMAR BORRADO","CANCELAR"};
    if(menuLista("BORRAR ARCHIVO?",confirma,2)==0) {
      if(SD.remove(ruta.c_str())) mensaje("ARCHIVO","ELIMINADO");
      else mensaje("ERROR","NO SE PUDO BORRAR");
    }
  }
}

static bool copiarArchivoSD(const String& origen,const String& destino) {
  File in=SD.open(origen.c_str(),FILE_READ);
  if(!in)return false;
  File out=SD.open(destino.c_str(),FILE_WRITE);
  if(!out){in.close();return false;}
  uint8_t buffer[512]; bool ok=true;
  while(in.available()) {
    size_t n=in.read(buffer,sizeof(buffer));
    if(n==0)break;
    if(out.write(buffer,n)!=n){ok=false;break;}
    atenderServidorWeb();
  }
  out.flush();out.close();in.close();
  return ok;
}

static void crearCopiaSeguridadSD() {
  if(!sdOK){mensaje("MICRO SD","NO DISPONIBLE");return;}
  if(!SD.exists("/RESPALDO")) SD.mkdir("/RESPALDO");
  const char* const carpetas[]={"/REGISTROS/AUTOMATICO","/REGISTROS/MANUAL","/REGISTROS/CICLICO","/REGISTROS/DIRECTO"};
  uint16_t copiados=0, errores=0;
  String destinoBase="/RESPALDO/COPIA_"+String(millis());
  SD.mkdir(destinoBase.c_str());
  for(byte i=0;i<4;i++) {
    File dir=SD.open(carpetas[i]);
    if(!dir || !dir.isDirectory()){if(dir)dir.close();continue;}
    String sub=destinoBase+"/"+String(i);
    SD.mkdir(sub.c_str());
    File f=dir.openNextFile();
    while(f) {
      if(!f.isDirectory()) {
        String nombre=String(f.name());int p=nombre.lastIndexOf('/');
        if(p>=0)nombre=nombre.substring(p+1);
        if(nombre.endsWith(".csv")) {
          String origen=String(carpetas[i])+"/"+nombre;
          if(copiarArchivoSD(origen,sub+"/"+nombre))copiados++;else errores++;
        }
      }
      f.close();f=dir.openNextFile();
    }
    dir.close();
  }
  String resumen="OK:"+String(copiados)+" ERR:"+String(errores);
  mensaje("COPIA DE SEGURIDAD",resumen.c_str());
}

void menuMemoria() {
  const char* const op[]={"ESTADO SD","MEMORIA ESP32","REGISTROS AUTO","REGISTROS MANUAL","REGISTROS CICLICO","REGISTROS DIRECTO","COPIA DE SEGURIDAD","VOLVER"};
  int n=menuLista("SISTEMA Y MEMORIA",op,8);
  if(n==0) {
    if(!sdOK) mensaje("MICRO SD","NO DISPONIBLE");
    else {uint64_t total=SD.totalBytes(),usado=SD.usedBytes();String s=memoriaEnMB((uint32_t)usado)+"/"+memoriaEnMB((uint32_t)total);mensaje("MICRO SD OK",s.c_str());}
  } else if(n==1) mostrarPaginaMemoriaESP32(0);
  else if(n>=2 && n<=5) administrarCarpetaSD((byte)(n-2));
  else if(n==6) crearCopiaSeguridadSD();
}
