void menuInfo() {
  const char* const op[]={"VERSION FIRMWARE","ESTADO DEL SISTEMA","INFORMACION TECNICA","VOLVER"};
  int n=menuLista("INFO",op,4);
  if(n==0) mensaje("PROBADOR AC/DC","VERSION 4.0.1");
  else if(n==1) {
    String s1=String("INA219:")+(ina219OK?"OK":"NO DISP.");
    String s2=String("ADS A0/A1/A2:")+(ads1115OK?"OK":"NO DISP.");
    mensaje(s1.c_str(),s2.c_str());
  } else if(n==2) {
    mensaje("A0 ACS A1 ZMPT","A2 LM35 / I2C 21-22");
  }
}
