PROBADOR AC/DC V4.0.2 - FIRMWARE INTEGRADO
Repositorio: adrianef1974/PROBADOR_DC_WEB
Rama de trabajo: v4.0.2-registro-doble-littlefs-20261219
Base: v4.0.1-config-tecnica-acs712-20261211
Punto de restauracion anterior: respaldo-v4.0.1-antes-calibracion-20261211

OBJETIVO DE ESTA REVISION
Integracion de los menus, mediciones, cuatro modos de ensayo, control de reles,
registro microSD, administracion de archivos, servidor web, restauracion y
diagnostico. Esta revision es codigo de firmware para comenzar la validacion
integrada sobre el PCB; no equivale a una compilacion o prueba fisica aprobada.

MAPA DE PINES PARA PCB
- ESP32 DevKit V1 / WROOM-32.
- LCD I2C 20x4: SDA GPIO21, SCL GPIO22, direccion 0x27 (se busca tambien 0x3F).
- Joystick: VRX GPIO34, VRY GPIO35, SW GPIO32.
- Pulsador hombre muerto: GPIO13, NA a GND, INPUT_PULLUP, activo LOW.
- microSD: CS GPIO4, SCK GPIO18, MISO GPIO19, MOSI GPIO23.
- R1 GPIO25: puente de lampara serie.
- R2 GPIO26: conexion/desconexion de carga.
- R3 GPIO16: selector AC/DC; HIGH/NC=AC, LOW/NO=DC.
- R4 GPIO17: reservado para proteccion, no conmuta rangos ZMPT.
- Modulo de reles activo LOW; reposo HIGH.

SECUENCIA DE R1/R2
- Inicio: R1 HIGH (lampara serie insertada), R2 HIGH (carga desconectada).
- Precarga: R2 pasa a LOW para conectar la carga a traves de la lampara.
- Tras 700 ms: R1 pasa a LOW para puentear la lampara.
- Parada: primero R2 HIGH para desconectar la carga; luego R1 HIGH para
  reinsertar la lampara.
- R1 y R2 estan habilitados en la prueba individual de CONFIG. GPIO y en los
  modos de ensayo. R3 mantiene la seleccion AC/DC y R4 queda apagado.
- El pulsador de hombre muerto GPIO13 debe mantenerse presionado durante el
  ensayo. Al soltarlo se detiene la carga. SW del joystick tambien detiene.

ARQUITECTURA DE MEDICION
- INA219: tension DC exclusivamente, I2C.
- ADS1115 0x48, bus I2C compartido:
  A0 = ACS712 30 A con divisor/acondicionador.
  A1 = unico ZMPT101B de rango bajo.
  A2 = LM35 TO-92.
  A3 = libre.
- Un solo ACS712 para corriente AC/DC.
- Un solo ZMPT bajo; rango experimental admitido 2.6 a 12.4 VCA.
- LM35: sensibilidad 10 mV/°C; temperatura_C = tension_A2_V x 100.
- El LM35 fue probado fisicamente: 0.277 V (~27.7 °C) y 0.300 V (~30.0 °C)
  al calentarlo suavemente. La lectura ADS1115 debe validarse en el PCB.
- ACS712: sentido DC experimental (cero - media) x divisor / sensibilidad.
  Sensibilidad inicial DC 0.068 V/A; AC 0.064 V/A provisional.
- Tabla ZMPT experimental con capacitor serie: 2.6 V -> F63; 5.2 V -> F75;
  6.4 V -> F73; 12.4 V -> F79. No extrapolar fuera del rango medido.

MODOS DE ENSAYO
- AUTOMATICO: hasta tres mediciones; se detiene al alcanzar mayoria concluyente.
  Compara tension con nominal/tolerancia y limita corriente a 2.0 A.
- MANUAL: mantiene la carga activa y presenta tension/corriente en vivo; detiene
  por joystick, liberacion de hombre muerto o proteccion.
- CICLICO: alterna tiempos ON/OFF, controla tension/corriente/temperatura y
  registra muestras segun intervalo.
- DIRECTO: mantiene carga activa durante el tiempo total y registra muestras.
- CICLICO y DIRECTO admiten corte termico configurable; si LM35 no responde,
  el ensayo con corte termico habilitado se detiene.
- Limites iniciales: 26 VDC, 12.4 VAC y 2.0 A. Son limites de firmware de esta
  revision, no certificacion de capacidad de hardware.
- Tolerancia de tension se usa en AUTOMATICO y MANUAL; CICLICO y DIRECTO usan
  minimos/maximos sin tolerancia.

CALIBRACION Y CONFIGURACION
- Calibracion de tension DC: factor y offset.
- Calibracion AC: ajuste ZMPT.
- Sensibilidad AC/DC del ACS712 independiente.
- Cero ACS712 sin corriente primaria.
- Factor divisor ACS configurable; la medicion ACS queda no disponible hasta
  calibrar cero y confirmar un factor mayor que 1.0 correspondiente al divisor
  real instalado. No ingresar valores supuestos.
- Filtro alpha, muestras y velocidad ADS1115 configurables.
- Preferencias guardadas en NVS (Preferences).

REGISTRO DOBLE: MEMORIA ESP32 + MICROSD
- LittleFS en la memoria flash del ESP32 es la copia principal y se escribe
  primero. La SD recibe una copia secundaria cuando esta disponible.
- Carpetas en ambos almacenamientos: /REGISTROS/AUTOMATICO, MANUAL, CICLICO
  y DIRECTO. Cada ensayo finalizado agrega una fila al CSV horizontal del modo.
- Si la SD no se reconoce, el ensayo y el guardado local continúan. El firmware
  vuelve a intentar montar la SD cada 30 segundos y sincroniza archivos pendientes.
- La sincronización compara tamaños y reemplaza una copia SD incompleta para
  evitar agregar filas duplicadas. Los registros del ESP32 no se borran al copiar.
- La página web permite seleccionar MEMORIA ESP32 o MICRO SD, listar, descargar
  y borrar manualmente los CSV de cada almacenamiento.
- Advertencia de memoria LittleFS: 80% ocupado (aviso) y 90% (crítica), visible
  en la página web y en la pantalla de MEMORIA ESP32. No se borran archivos solos.
- Wi-Fi intenta las redes guardadas; si no conecta, levanta AP PROBADOR_DC_V4
  con clave 12345678. Panel de emergencia: http://192.168.4.1

RESTAURACION
- CONFIG. ORIGINAL borra parametros de modos (namespace Preferences probador).
- CALIBRACIONES borra calibraciones analogicas (namespace analogv4).
- TODO borra ambas categorias. Las credenciales Wi-Fi se conservan para no
  perder el acceso al panel web.

INSTALACION
1. Descargar el ZIP de esta rama.
2. Abrir PROBADOR_ACDC_V4_0_1/PROBADOR_ACDC_V4_0_1.ino en Arduino IDE.
3. Instalar LiquidCrystal_I2C, Adafruit INA219 y Adafruit ADS1X15.
4. Seleccionar ESP32 Dev Module y el puerto correcto.
5. Compilar y cargar con la etapa de carga desconectada.
6. Calibrar tension, cero ACS y factor real del divisor antes de utilizar corriente.
7. Comprobar lectura ADS1115 A2 del LM35 y respuesta del pulsador de hombre muerto.
8. Comprobar contactos y secuencia R1/R2 con baja tension aislada y sin carga
   peligrosa antes de conectar la etapa de ensayo.

ESTADO DE VALIDACION
El codigo se ha actualizado en esta rama. No se ejecuto Arduino IDE/arduino-cli
ni se pudo realizar una compilacion en este entorno. Por lo tanto, aun no se
declara compilado ni probado en el PCB. La primera carga debe realizarse con
baja tension aislada y la carga desconectada; verificar el sentido real de los
contactos R1/R2/R3 y la polaridad del modulo antes de conectar cualquier carga.
