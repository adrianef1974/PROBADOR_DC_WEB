PROBADOR DC V4 - BASE MODULAR
Repositorio: adrianef1974/PROBADOR_DC_WEB
Rama: probador-dc-v4-modular-20261206

CONTENIDO
- PROBADOR_DC_V4_MODULAR.ino: inicializacion, hardware comun y navegador de menus.
- 01 a 12: modulos separados por menu/funcion.

INSTALACION
1. Descargar el ZIP de esta rama desde GitHub (Code > Download ZIP).
2. Extraer la carpeta PROBADOR_DC_V4_MODULAR.
3. Abrir PROBADOR_DC_V4_MODULAR.ino con Arduino IDE.
4. Instalar las bibliotecas LiquidCrystal_I2C y Adafruit INA219.
5. Seleccionar una placa ESP32 Dev Module y el puerto correcto.

HARDWARE / PINES
LCD I2C: SDA 21, SCL 22.
Joystick: VRX 34, VRY 35, SW 32.
microSD SPI: CS 4, SCK 18, MISO 19, MOSI 23.
Reles: GPIO 16, 17, 26, 27. Entradas activas LOW; HIGH = apagado.
INA219: bus I2C compartido.

SEGURIDAD Y ESTADO
- Esta entrega es una BASE MODULAR DE INTERFAZ, no el firmware final del probador.
- No ejecuta ensayos reales ni controla MOSFET/carga de potencia.
- No conmuta reles desde los menus; al arrancar fija las cuatro salidas en HIGH.
- INA219 y microSD se detectan al iniciar; si no estan disponibles se informa.
- ADS1115, ACS712, ZMPT101B, calibraciones, guardado, registros, restauracion y funciones avanzadas siguen pendientes de integracion/validacion.
- El selector AC/DC guarda la seleccion de interfaz; no implica medicion AC/DC implementada.
- No se declaran funciones probadas por el solo hecho de estar incluidas en esta base.

VALIDACION
No se ha compilado ni probado fisicamente esta rama. Revisar y compilar en Arduino IDE antes de conectar hardware. Probar primero solo LCD/joystick, luego INA219 y microSD por separado. Mantener desconectada la etapa de potencia durante estas pruebas.
