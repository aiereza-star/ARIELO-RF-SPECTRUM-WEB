# Hardware de referencia

ARIELO RF SPECTRUM WEB V2.0 — EA7JTP

## 1. Origen del proyecto

El proyecto reutiliza una placa MMDVM_HS_HAT
revisión 1.7 que había quedado fuera de servicio
como hotspot digital.

La placa conserva su microcontrolador AT32F415CBT7,
su transceptor ADF7021 y su pantalla OLED.

Se incorpora un ESP32 clásico para proporcionar
la comunicación WiFi y la interfaz WEB.

## 2. Componentes

| Componente | Función |
|---|---|
| MMDVM_HS_HAT rev. 1.7 | Placa RF de referencia |
| AT32F415CBT7 | Control del receptor y barrido |
| ADF7021 | Recepción RF |
| TCXO 14,7456 MHz | Referencia de frecuencia RF |
| OLED I2C | Visualización local |
| ESP32 clásico | Servidor WEB y comunicación |
| CH340 | Comunicación USB-serie |
| Antena | Recepción VHF/UHF |

La compatibilidad con otras revisiones de hotspot
debe comprobarse antes de programar.

## 3. Arquitectura eléctrica

```text
              PLACA MMDVM_HS_HAT
    +----------------------------------+
    |                                  |
    | ANTENA                           |
    |    |                             |
    | ADF7021                          |
    |    |                             |
    | AT32F415                         |
    |    |                             |
    |    +---- I2C ---- OLED 0x3C      |
    |    |                             |
    +----|-----------------------------+
         |
         | SDA / SCL / GND
         |
    +----|-----------------------------+
    | ESP32                           |
    | Esclavo I2C 0x42               |
    |                                 |
    | CH340 <--------> USB            |
    | WiFi  <--------> Navegador WEB  |
    +---------------------------------+
```

El diagrama representa la arquitectura lógica.
No sustituye al esquema eléctrico de la placa.

## 4. Comunicación I2C

| Señal | AT32 | ESP32 |
|---|---|---|
| SDA | PB11 | GPIO21 |
| SCL | PB10 | GPIO22 |
| GND | GND | GND |

El AT32 actúa como maestro I2C.

El ESP32 actúa como esclavo en la dirección
de 7 bits 0x42.

El OLED utiliza la dirección 0x3C.

Las líneas SDA y SCL funcionan en drenador abierto.
El bus debe trabajar con niveles compatibles
con 3,3 V.

Las resistencias pull-up internas del ESP32
están deshabilitadas por el firmware.

El bus necesita resistencias pull-up externas
adecuadas a 3,3 V. Comprobar las existentes
en el montaje antes de añadir otras.

No conectar las líneas I2C directamente a 5 V.

## 5. Control interno del ADF7021

| Señal | GPIO AT32 | Función |
|---|---|---|
| CE | PC14 | Habilitación del ADF7021 |
| SLE | PB8 | Carga de registros |
| SDATA | PB6 | Datos serie hacia ADF7021 |
| SREAD | PB7 | Lectura serie desde ADF7021 |
| SCLK | PB5 | Reloj serie |

Estas conexiones corresponden a las señales
utilizadas por el firmware de referencia.

La numeración física de los pines y conectores
debe comprobarse sobre cada revisión de PCB.

## 6. Alimentación

La placa MMDVM se alimenta desde la salida
de 3,3 V del módulo ESP32.

Ambas placas comparten GND.

El montaje original también conecta los terminales
de 5 V de ambas placas, aunque no es necesario.

No reproducir ambas alimentaciones simultáneamente
sin comprobar los reguladores y los posibles
retornos de corriente.

La capacidad del regulador debe ser suficiente
para alimentar ambas placas.

Los valores de las resistencias pull-up externas
del bus I2C quedan pendientes de documentar.

## 7. Modos de funcionamiento

| Elemento | Normal | ISP AT32 |
|---|---|---|
| JP_EN | izquierda-centro | centro-derecha |
| EN ESP32 | Libre | GND |
| ESP32 | Activo | RESET |
| TXD y RXD | Conectados | Conectados |
| SDA y SCL | Conectados | Conectados |
| BOOT0 | Nivel bajo | Alto durante arranque |
| BOOT1 | GND | GND |
| OLED | Conectado | Conectado |


### Selector JP_EN

Visto en la orientación del esquema aprobado:

| Pin | Conexión |
|---|---|
| Izquierdo | NC, sin conexión |
| Central | GND |
| Derecho | EN del ESP32 |

- Normal: izquierda-centro.
- ISP: centro-derecha.

En modo normal, el jumper queda aparcado.
En modo ISP, EN queda conectado a GND.

Ningún pin de JP_EN se conecta a 3,3 V.

### Pulsadores AT32

| Pulsador | Conexión al pulsar |
|---|---|
| BOOT | BOOT0 a 3,3 V |
| RST | NRST a GND |


Cambiar el jumper con el USB desconectado.

## 8. Programador ISP integrado

Se utiliza directamente el CH340 del módulo ESP32.

No necesita otro ESP32 ni un adaptador externo.

### Conexiones permanentes


| ESP32 | MMDVM |
|---|---|
| 3V3 | 3V3 |
| 5V | 5V (adicional, no necesaria) |
| GND | GND |
| TX / GPIO1 | TXD |
| RX / GPIO3 | RXD |
| GPIO21 | SDA |
| GPIO22 | SCL |


### Configuración ISP

- Velocidad: 9600 baudios.
- Formato: 8E1.

### Entrada en ISP


1. Desconectar el USB.
2. Situar JP_EN en centro-derecha.
3. Mantener pulsado BOOT.
4. Conectar el USB al ordenador.
5. Soltar BOOT después del arranque.

Si el programador solicita un nuevo RESET,
mantener BOOT pulsado, pulsar y soltar RST,
soltar BOOT y pulsar ENTER.

TXD y RXD permanecen conectados.


La ausencia de interferencias durante el uso normal
se ha observado en el montaje original.

En otras placas deben comprobarse los niveles
lógicos y evitar posibles contenciones UART.

## 9. Entrada RF

El analizador está destinado a recepción.

Utilizar una antena apropiada para VHF y UHF.

No conectar directamente un transmisor de RF
a la entrada del ADF7021.

Para realizar mediciones con señales de referencia
es imprescindible utilizar la atenuación adecuada.

Los niveles RSSI son nominales y no calibrados.

Las diferencias de suelo de ruido entre bandas
pueden depender de la antena, del entorno
radioeléctrico y de la respuesta del receptor.

## 10. Alcance de la documentación

La arquitectura y el funcionamiento bibanda
han sido comprobados en el montaje original.

Los puentes descritos corresponden a ese montaje,
no a conexiones universales de todas las placas MMDVM.

Consultar también:

[Tabla de conexiones](../hardware/conexiones/PINOUT.md)

Antes de reproducir el hardware será necesario
comprobar la revisión de placa, sus conectores
y su circuito de alimentación.

## Esquema de conexiones V2.0

![Esquema eléctrico](../hardware/esquemas/ARIELO_RF_V2_ESQUEMA_CONEXIONES.svg)

[Versión PNG](../hardware/esquemas/ARIELO_RF_V2_ESQUEMA_CONEXIONES_COMPATIBLE.png)

