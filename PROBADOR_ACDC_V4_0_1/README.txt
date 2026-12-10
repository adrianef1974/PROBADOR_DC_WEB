PROBADOR AC/DC V4.0.1
Repositorio: adrianef1974/PROBADOR_DC_WEB
Rama de trabajo: probador-acdc-v4.0.1-20261210
Base: probador-dc-v4-web-liviana-20261208

ARCHIVOS
- PROBADOR_ACDC_V4_0_1.ino: inicializacion, hardware comun y menus.
- 01 a 13: menus, funciones comunes y servidor web.
- 14_MODULO_ZMPT_ADS1115.ino: ADS1115, dos ZMPT101B, rangos y factores.

INSTALACION
1. Descargar esta rama desde GitHub (Code > Download ZIP).
2. Abrir PROBADOR_ACDC_V4_0_1/PROBADOR_ACDC_V4_0_1.ino en Arduino IDE.
3. Instalar LiquidCrystal_I2C, Adafruit INA219 y Adafruit ADS1X15.
4. Seleccionar ESP32 Dev Module y el puerto correcto.

HARDWARE / PINES
- LCD I2C: SDA 21, SCL 22; direccion detectada automaticamente 0x27/0x3F.
- Joystick: VRX 34, VRY 35, SW 32.
- microSD SPI: CS 4, SCK 18, MISO 19, MOSI 23.
- Reles activos LOW: R1=16, R2=17, R3=26, R4=27.
- INA219 por I2C compartido.
- ADS1115 I2C 0x48: A0=ZMPT bajo; A1=ZMPT alto.
- R3: AC en HIGH/NC y DC en LOW.
- R4: rango alto en HIGH/NC y rango bajo en LOW.

FUNCIONES IMPLEMENTADAS EN ESTA REVISION
- Inicializacion y deteccion del ADS1115 en 0x48.
- Configuracion independiente de tension minima, maxima y factor para cada ZMPT.
- Guardado persistente de rangos y factores en Preferences/NVS.
- Rango esperado minimo/maximo configurable por cada modo de ensayo.
- Antes de iniciar un ensayo AC se exige que el intervalo completo esperado quede dentro de un unico rango ZMPT.
- Se rechazan rangos solapados, limites compartidos, huecos, intervalos invertidos o no cubiertos. En caso de error R4 vuelve a HIGH/rango alto y aparece FUERA DE RANGO.
- Lectura RMS de los canales ADS1115 y aplicacion del factor correspondiente.
- Monitor web: muestra tension INA219 para DC o lectura ZMPT para AC cuando el ADS1115 esta disponible.
- Diagnostico ADS1115 actualizado.

VALORES INICIALES
- ZMPT bajo: 3 a 48 V; ZMPT alto: 50 a 250 V.
- Factores iniciales: 1.000 para ambos.
- Estos rangos son valores iniciales de configuracion, no una calibracion certificada. El rango alto debe verificarse con el variac y los factores deben calibrarse experimentalmente. No se cargaron los factores experimentales anteriores como calibracion final.

SEGURIDAD / LIMITACIONES
- Durante los modos de ensayo, R1 y R2 quedan en HIGH/apagados y los ensayos de carga siguen bloqueados. El menu CONFIG. GPIO conserva la prueba manual individual de reles; no usarla con una etapa de potencia conectada.
- R3 solo selecciona AC/DC; R4 solo selecciona el rango de medicion AC.
- El bloqueo de potencia se mantiene hasta validar sensores, pulsador de seguridad, cableado y etapa de carga.
- La lectura RMS y los factores requieren validacion contra instrumento de referencia antes de considerarse medicion calibrada.
- La seleccion de rango se basa en la tension esperada configurada, no en deteccion automatica de tension de entrada.
- ACS712 y LM34 siguen pendientes de integracion.
- La microSD esta detectada en pruebas anteriores; lectura/escritura y registros deben validarse en esta version.

VALIDACION
Esta rama no fue compilada ni probada fisicamente durante su edicion. Instalar las bibliotecas indicadas y compilar antes de cargar al ESP32. Probar primero LCD/joystick, ADS1115 y canales analogicos con baja tension aislada. Mantener desconectada toda etapa de potencia. Los rangos/factores y la seleccion R4 requieren pruebas de banco antes de uso real.

La V4.0.0 y la rama base modular permanecen intactas.
