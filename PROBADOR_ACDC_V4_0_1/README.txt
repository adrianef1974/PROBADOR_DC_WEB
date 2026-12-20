PROBADOR AC/DC V4.0.3 - FIRMWARE INTEGRADO
Repositorio: adrianef1974/PROBADOR_DC_WEB
Rama base: v4.0.2-csv-horizontal-20261219
Rama de trabajo: v4.0.3-optimizacion-csv-horizontal-20261220

OBJETIVO
V4.0.3 parte directamente de la version V4.0.2 con registro CSV horizontal.
Se conservan los cuatro modos, los menus, el mapa de GPIO y las columnas CSV.
Esta rama incorpora correcciones puntuales de adquisicion/registro y la tabla
experimental ampliada del ZMPT. No se considera validada hasta compilar y probar.

MAPA DE HARDWARE
- ESP32 DevKit V1 / ESP32-WROOM-32.
- LCD I2C 20x4: SDA GPIO21, SCL GPIO22.
- Joystick: VRX GPIO34, VRY GPIO35, SW GPIO32.
- Boton INICIO: GPIO13, entrada activa LOW con INPUT_PULLUP.
- microSD: CS GPIO4, SCK GPIO18, MISO GPIO19, MOSI GPIO23.
- R1 GPIO25, R2 GPIO26, R3 GPIO16, R4 GPIO17.
- Modulo de reles activo LOW; reposo HIGH.
- INA219: tension DC exclusivamente.
- ADS1115 0x48: A0 ACS712, A1 ZMPT101B, A2 LM35, A3 libre.
- DS18B20 opcional en GPIO27.

LIMITES Y MEDICION
- Limite absoluto de firmware AC: 60 VCA.
- Limite absoluto de firmware DC: 26 VCC.
- Limite de corriente de proteccion: 2.0 A (ajustable por la configuracion del modo
  cuando corresponda; nunca excede el limite absoluto).
- La tabla ZMPT incorpora los puntos experimentales disponibles:
  2.6->63, 5.2->75, 6.4->73, 12.4->79, 18.9->80, 25.4->81,
  29.8->81, 36.0->81, 48.4->82 y 57.1->82.
- El ultimo punto experimental disponible es 57.1 VCA. Aunque el limite absoluto
  de ensayo es 60 VCA, no se debe dar por calibrada la zona 57.1 a 60 VCA sin
  una medicion fisica de referencia. El firmware bloquea rangos que excedan el
  rango experimental disponible.
- No extrapolar la calibracion ZMPT por encima de 57.1 VCA.

MODOS Y CSV HORIZONTAL
AUTOMATICO:
numero,modo,tipo,tension,corriente,medicion1,medicion2,medicion3,resultado
La mayoria se decide por tension nominal y tolerancia. La corriente actua como
proteccion: una lectura no disponible o una sobrecorriente cancela el ensayo,
pero no cambia el criterio de aprobacion por tension.

MANUAL:
numero,modo,tipo,tension,corriente,resultado

CICLICO y DIRECTO:
numero,modo,tipo,tension,corriente,temperatura,tiempo_prueba

MEJORAS INCORPORADAS EN V4.0.3
- El registrador CSV deja de volver a adquirir tension y corriente en cada evento.
  Reutiliza las lecturas tomadas durante el ensayo.
- La temperatura se actualiza al registrar muestras periodicas y al finalizar
  CICLICO/DIRECTO, evitando lecturas innecesarias en cada evento de registro.
- AUTOMATICO separa el criterio de aprobacion por tension de la proteccion de
  corriente.
- Se incorpora la tabla ZMPT completa de los puntos experimentales registrados.
- Se actualiza la identificacion de firmware y del panel web a V4.0.3.

CONSERVACION DE FUNCIONES
Se mantienen los menus y los cuatro modos, los GPIO, el boton INICIO, la secuencia
de reles, la administracion microSD y el panel web. La carpeta del sketch y el
nombre del archivo principal se conservan para que Arduino IDE pueda abrirlo
sin cambiar la estructura del proyecto.

INSTALACION
1. Descargar esta rama completa.
2. Abrir PROBADOR_ACDC_V4_0_1/PROBADOR_ACDC_V4_0_1.ino.
3. Seleccionar ESP32 Dev Module y el puerto correspondiente.
4. Verificar las librerias: LiquidCrystal_I2C, Adafruit INA219, Adafruit ADS1X15,
   OneWire y DallasTemperature.
5. Compilar antes de cargar. No cargar sobre el equipo de potencia conectado.
6. Realizar primero pruebas con baja tension aislada y carga desconectada.
7. Verificar lectura AC en todo el rango utilizado con un instrumento de referencia.
8. Verificar protecciones, secuencia de reles, temperatura y archivos CSV.

ESTADO DE VALIDACION
Rama creada y cambios de codigo aplicados en GitHub. No se ejecuto Arduino IDE ni
arduino-cli en este entorno, por lo que esta version NO se declara compilada ni
validada fisicamente. La primera compilacion debe considerarse prueba de desarrollo.
No conectar cargas ni tensiones peligrosas hasta completar las verificaciones.
