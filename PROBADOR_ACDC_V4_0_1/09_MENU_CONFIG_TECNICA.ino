/*
  CONFIGURACION TECNICA ANALOGICA.
  El factor divisor ACS debe corresponder a la relacion REAL del acondicionador
  instalado entre OUT del ACS712 y A0 del ADS1115.
*/
void menuConfigTecnica() {
  const char* const op[] = {
    "FACTOR DIVISOR ACS",
    "FILTRO CORRIENTE",
    "MUESTRAS POR LECTURA",
    "VELOCIDAD ADS1115",
    "AJUSTE ZMPT",
    "LECTURA LM35 A2",
    "LECTURA DS18B20 GPIO27",
    "GUARDAR",
    "VOLVER"
  };
  while(true) {
    int n=menuLista("CONFIG. TECNICA",op,9);
    if(n==8) return;
    if(n==0) {
      mensaje("FACTOR DIVISOR ACS","USE RELACION REAL");
      acsFactorDivisor=editarDecimal("FACTOR DIVISOR",acsFactorDivisor,0.01f,20.0f,"x");
      // Solo se habilita la conversion ACS tras la confirmacion explicita
      // del valor del divisor por parte del usuario en esta pantalla.
      if(acsFactorDivisor<=1.0f) {
        acsDivisorValidado=false;
        guardarConfigAnalogica();
        mensaje("FACTOR NO VALIDO","DEBE SER MAYOR A 1");
      } else {
        acsDivisorValidado=true;
        guardarConfigAnalogica();
        mensaje("DIVISOR ACS","VALOR GUARDADO");
      }
    } else if(n==1) {
      acsFiltroAlpha=editarDecimal("FILTRO ALPHA",acsFiltroAlpha,0.05f,1.0f,"");
      guardarConfigAnalogica();
      mensaje("FILTRO","GUARDADO");
    } else if(n==2) {
      acsMuestras=(uint16_t)editarDecimal("MUESTRAS ACS/ZMPT",(float)acsMuestras,10.0f,1000.0f,"");
      if(acsMuestras<80) acsMuestras=80;
      guardarConfigAnalogica();
      mensaje("MUESTRAS","GUARDADAS");
    } else if(n==3) {
      const char* const tasas[]={"128 SPS","250 SPS","475 SPS","860 SPS"};
      int t=menuLista("ADS1115 SPS",tasas,4);
      if(t>=0 && t<=3) {
        const uint16_t valores[]={128,250,475,860};
        adsSPS=valores[t];
        if(ads1115OK) aplicarVelocidadADS();
        guardarConfigAnalogica();
        mensaje("VELOCIDAD ADS1115","GUARDADA");
      }
    } else if(n==4) {
      zmptAjusteFactor=editarDecimal("AJUSTE ZMPT",zmptAjusteFactor,0.001f,10.0f,"x");
      guardarConfigAnalogica();
      mensaje("AJUSTE ZMPT","GUARDADO");
    } else if(n==5) {
      lm35Habilitado = !lm35Habilitado;
      guardarConfigAnalogica();
      mensaje("LECTURA LM35 A2",lm35Habilitado?"HABILITADA":"DESHABILITADA");
    } else if(n==6) {
      ds18b20Habilitado = !ds18b20Habilitado;
      guardarConfigAnalogica();
      mensaje("DS18B20 GPIO27",ds18b20Habilitado?"HABILITADO":"DESHABILITADO");
    } else if(n==7) {
      guardarConfigAnalogica();
      mensaje("CONFIG. TECNICA","CAMBIOS GUARDADOS");
    }
  }
}
