PROBADOR AC/DC V4.0.1 - REVISION DE INTEGRACION ACS712
Repositorio: adrianef1974/PROBADOR_DC_WEB
Rama de trabajo: v4.0.1-config-tecnica-acs712-20261211
Punto de restauracion previo: respaldo-v4.0.1-antes-calibracion-20261211

ARCHIVOS
- PROBADOR_ACDC_V4_0_1.ino: inicializacion, hardware comun, GPIO y menus.
- 01 a 13: menus, configuracion, ensayos, servidor web y registros.
- 14_MODULO_ZMPT_ADS1115.ino: ADS1115, ACS712 A0 y ZMPT bajo A1.

MAPA DE PINES CONFIRMADO PARA PCB
- ESP32 DevKit V1 / WROOM-32.
- LCD I2C: SDA GPIO21, SCL GPIO22, direccion detectada 0x27/0x3F.
- Joystick: VRX GPIO34, VRY GPIO35, SW GPIO32.
- Pulsador hombre muerto: GPIO13, NA a GND, INPUT_PULLUP, activo LOW.
- microSD: CS GPIO4, SCK GPIO18, MISO GPIO19, MOSI GPIO23.
- R1 = GPIO25: puente de lampara serie.
- R2 = GPIO26: conexion/desconexion de carga.
- R3 = GPIO16: selector AC/DC; HIGH/NC = AC, LOW/NO = DC.
- R4 = GPIO17: reservado como salida de corte/proteccion; no se usa para rango ZMPT.
- Modulo de reles activo en LOW; reposo HIGH.
- NO reasignar GPIO25, 26, 16 y 17.

ARQUITECTURA DE MEDICION
- INA219: exclusivamente tension DC por I2C.
- ADS1115 direccion 0x48, bus I2C compartido:
  - A0 = salida ACS712 de 30 A, con divisor/acondicionador.
  - A1 = salida del unico ZMPT101B de rango bajo.
  - A2 = LM35 TO-92 (temperatura), alimentado a 5 V; salida medida por ADS1115.
  - El LM35 entrega 10 mV/°C; conversión: temperatura_C = tensión_A2_V x 100.
  - A3 libre.
- Un solo ACS712 se utiliza para corriente AC y DC.
- Un solo ZMPT de rango bajo. Se elimina la seleccion de dos rangos y R4 no conmuta sensores.
- Sentido DC experimental confirmado: al aumentar la corriente de ensayo, OUT del ACS712 disminuye. Formula: (cero - media) x factor_divisor / sensibilidad_DC.
- Sensibilidad inicial DC: 0.068 V/A, experimental.
- Sensibilidad inicial AC: 0.064 V/A, provisional; requiere calibracion de banco.
- ZMPT: tabla experimental con capacitor serie: 2.6 V -> F63; 5.2 V -> F75; 6.4 V -> F73; 12.4 V -> F79. No extrapolar.
- Rango AC bloqueado a 2.6..12.4 V por ser el unico rango experimentalmente comprobado.

CALIBRACION Y CONFIGURACION TECNICA
- Calibracion independiente de tension DC (factor y offset).
- Calibracion de tension AC mediante ajuste del factor ZMPT.
- Sensibilidad de corriente DC y AC independientes.
- Calibracion del cero ACS712 sin corriente.
- Factor del divisor/acondicionador ACS configurable y persistente.
- La medicion ACS queda NO DISPONIBLE hasta calibrar el cero y guardar un factor divisor mayor que 1.0. El usuario debe ingresar la relacion real del acondicionador; no usar un valor supuesto.
- Filtro de corriente configurable (alpha).
- Cantidad de muestras configurable.
- Velocidad ADS1115 seleccionable: 128, 250, 475 o 860 SPS.
- Ajustes guardados en Preferences/NVS, namespace analogv4.
- Limite inicial de corriente de ensayo: 2.0 A, conservador y editable por los limites de cada modo; no es el maximo del ACS712 ni una especificacion certificada de la etapa de potencia.

TEMPERATURA
- LM35 TO-92 probado inicialmente: 5 V de alimentacion; 0.277 V (27.7 °C) en reposo y 0.300 V (30.0 °C) al calentarlo con el dedo.
- LM35 conectado a ADS1115 A2; el firmware promedia 8 lecturas y convierte con 10 mV/°C.
- Diagnostico, monitor web y registro CSV consultan la temperatura real; el canal se marca no disponible si la señal queda fuera del rango plausible.
- En CICLICO y DIRECTO, la configuracion con corte termico requiere LM35 detectado. La desconexion automática por sobretemperatura todavía NO está habilitada: falta implementar y validar el ciclo de ensayo y su respuesta de seguridad.

MODOS / LIMITACIONES DE ESTA REVISION
- Se conserva la estructura de menus AUTOMATICO, MANUAL, CICLICO y DIRECTO y sus parametros previos.
- Las lecturas de corriente en pantalla, registros CSV y web se dirigen al ACS712; el INA219 ya no se consulta para corriente.
- Los limites de corriente iniciales siguen en 2.0 A hasta que se valide la etapa de carga.
- El ZMPT bajo bloquea cualquier intervalo AC fuera de 2.6..12.4 V.
- R1 y R2 se mantienen apagados durante el inicio de ensayo: el codigo base todavia no contiene una secuencia completa de prueba de potencia, control de lampara, parada y ciclos de carga validada en banco.
- El menu CONFIG. GPIO conserva prueba individual breve de reles; hacerla solamente sin etapa de potencia conectada.
- R3 aplica la seleccion AC/DC. R4 permanece apagado/reservado.
- No conectar carga ni red AC para la primera prueba de firmware.
- La microSD conserva sus funciones existentes; lectura/escritura y registros deben verificarse en esta revision.

INSTALACION
1. Descargar el ZIP de esta rama desde GitHub.
2. Abrir PROBADOR_ACDC_V4_0_1/PROBADOR_ACDC_V4_0_1.ino en Arduino IDE.
3. Instalar LiquidCrystal_I2C, Adafruit INA219 y Adafruit ADS1X15.
4. Seleccionar ESP32 Dev Module y el puerto correcto.
5. Compilar primero sin conectar etapa de potencia.
6. Tras cargar, entrar en CONFIGURACION > CALIBRACION: ajustar calibraciones de tension/corriente y calibrar cero ACS sin corriente.
7. Entrar en CONFIGURACION > CONFIG. TECNICA e ingresar la relacion real del divisor ACS antes de habilitar la lectura de corriente.

VALIDACION
Esta revision fue editada en GitHub, pero NO fue compilada ni probada fisicamente por el asistente. Debe compilarse en Arduino IDE y probarse en banco con baja tension aislada. No se habilita aun la etapa de potencia: antes hay que verificar la relacion del divisor ACS, niveles maximos instantaneos en A0/A1, contactos del rele, lampara serie, conexion de carga y pulsador de seguridad. La lectura del LM35 está integrada en esta revisión, pero debe compilarse y validarse con ADS1115 antes de habilitar cualquier corte térmico.
