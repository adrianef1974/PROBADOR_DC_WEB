void menuDiagnostico() {
  const char* const op[] = {
    "ESP32", "INA219 TENSION", "ADS1115", "ACS712",
    "TEMPERATURA A2", "TEMPERATURA GPIO27", "RELES", "MICRO SD", "WIFI",
    "REPETIR DIAGNOSTICO", "VOLVER"
  };
  int n=menuLista("DIAGNOSTICO",op,11);
  if(n==0) mensaje("ESP32 WROOM-32","INICIADO");
  else if(n==1) mensaje("INA219 TENSION DC",ina219OK?"DETECTADO":"NO DISPONIBLE");
  else if(n==2) mensaje("ADS A0/A1/A2",ads1115OK?"0x48 DETECTADO":"NO DISPONIBLE");
  else if(n==3) {
    if(!ads1115OK) mensaje("ACS712","ADS1115 NO DISP.");
    else if(!acsCeroValido) mensaje("ACS712","CALIBRAR CERO");
    else if(!acsDivisorValidado) mensaje("ACS712","CONFIGURAR DIVISOR");
    else mensaje("ACS712","CONFIGURADO");
  } else if(n==4) {
    float t=leerTemperaturaLM35C();
    if(isfinite(t)){String s=String(t,1)+" C - A2";mensaje("LM35 DETECTADO",s.c_str());}
    else mensaje("LM35 A2","NO DISPONIBLE");
  } else if(n==5) {
    float t=leerTemperaturaLM35C();
    if(isfinite(t)){String s=String(t,1)+" C - A2";mensaje("LM35 DETECTADO",s.c_str());}
    else mensaje("LM35 A2","NO DISPONIBLE / OFF");
  } else if(n==6) {
    float t=leerTemperaturaDS18B20C();
    if(isfinite(t)){String s=String(t,1)+" C - GPIO27";mensaje("DS18B20 DETECTADO",s.c_str());}
    else mensaje("DS18B20 GPIO27","NO DISPONIBLE / OFF");
  } else if(n==7) mensaje("R1:25 R2:26","R3:16 R4:17");
  else if(n==8) mensaje("MICRO SD",sdOK?"DETECTADA":"NO DISPONIBLE");
  else if(n==9) mensaje("WIFI",WiFi.status()==WL_CONNECTED?"CONECTADO":"DESCONECTADO");
  else if(n==10) {
    bool fallo=false;
    if(!lcdOK) fallo=true;
    if(!ina219OK) fallo=true;
    if(!ads1115OK) fallo=true;
    if(!sdOK) fallo=true;
    if(fallo) mensaje("DIAGNOSTICO","REVISAR MODULOS");
    else mensaje("DIAGNOSTICO","SISTEMAS OK");
  }
}
