/*
  CALIBRACION INDEPENDIENTE DE TENSION Y CORRIENTE AC/DC.
  La opcion TEMPERATURA muestra la lectura actual del LM35 en ADS A2.
*/
void menuCalibracion() {
  const char* const op[] = {
    "TENSION DC", "TENSION AC", "CORRIENTE DC",
    "CORRIENTE AC", "CERO ACS712", "TEMPERATURA", "VOLVER"
  };
  while (true) {
    int n=menuLista("CALIBRACION",op,7);
    if(n==6) return;
    if(n==0) {
      tensionDCFactor=editarDecimal("FACTOR TENSION DC",tensionDCFactor,0.001f,1.5f,"x");
      tensionDCOffset=editarDecimal("OFFSET TENSION DC",fabsf(tensionDCOffset),0.01f,5.0f,"V");
      // La correccion de offset puede ser positiva o negativa: se selecciona signo aparte.
      const char* const signo[]={"OFFSET POSITIVO","OFFSET NEGATIVO"};
      int s=menuLista("SIGNO OFFSET",signo,2);
      if(s==1) tensionDCOffset=-tensionDCOffset;
      guardarConfigAnalogica();
      mensaje("TENSION DC","CALIBRACION GUARDADA");
    } else if(n==1) {
      zmptAjusteFactor=editarDecimal("AJUSTE ZMPT",zmptAjusteFactor,0.001f,10.0f,"x");
      guardarConfigAnalogica();
      mensaje("TENSION AC","CALIBRACION GUARDADA");
    } else if(n==2) {
      acsSensDC_VA=editarDecimal("SENS ACS DC",acsSensDC_VA,0.001f,1.0f,"V/A");
      guardarConfigAnalogica();
      mensaje("CORRIENTE DC","FACTOR GUARDADO");
    } else if(n==3) {
      acsSensAC_VA=editarDecimal("SENS ACS AC",acsSensAC_VA,0.001f,1.0f,"V/A");
      guardarConfigAnalogica();
      mensaje("CORRIENTE AC","FACTOR GUARDADO");
    } else if(n==4) {
      mensaje("ACS712 SIN CORRIENTE","ESPERE CALIBRACION");
      if(calibrarCeroACS()) mensaje("CERO ACS712","GUARDADO");
      else mensaje("CERO ACS712","ERROR ADS1115");
    } else if(n==5) {
      float t = leerTemperaturaLM35C();
      if (isfinite(t)) {
        String valor = String(t, 1) + " C";
        mensaje("TEMPERATURA LM35", valor.c_str());
      } else mensaje("LM35", "NO DISPONIBLE A2");
    }
  }
}
