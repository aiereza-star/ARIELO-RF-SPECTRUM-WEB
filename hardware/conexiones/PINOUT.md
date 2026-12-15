# Tabla de conexiones

ARIELO RF SPECTRUM WEB V2.0 — EA7JTP

## AT32 hacia ESP32

| AT32 | ESP32 | Señal |
|---|---|---|
| PB10 | GPIO22 | SCL |
| PB11 | GPIO21 | SDA |
| GND | GND | Masa común |

Dirección ESP32: 0x42 (7 bits).

## AT32 hacia ADF7021

| GPIO AT32 | Señal RF |
|---|---|
| PC14 | CE |
| PB8 | SLE |
| PB6 | SDATA |
| PB7 | SREAD |
| PB5 | SCLK |

## OLED

| Parámetro | Valor |
|---|---|
| Interfaz | I2C |
| Dirección | 0x3C |
| Maestro | AT32 |

## UART de diagnóstico AT32

| Parámetro | Valor |
|---|---|
| Salida TX | PA9 |
| Periférico | USART1 |
| Velocidad | 9600 baudios |
| Formato | 8N1 |

La UART de diagnóstico y el protocolo ISP
utilizan configuraciones diferentes.

## UART ISP AT32

| Parámetro | Valor |
|---|---|
| Adaptador | CH340 |
| Velocidad | 9600 baudios |
| Formato | 8E1 |
| BOOT0 | 3,3 V |
| BOOT1 | GND |
| ESP32 | Mantenido en RESET |

## LED COS

| Parámetro | Valor |
|---|---|
| GPIO AT32 | PB15 |
| Modo | Salida push-pull |
| Nivel activo | Alto |

## Alimentación e I2C

- Alimentación MMDVM: 3,3 V desde ESP32.
- Pull-up internas ESP32: deshabilitadas.
- Valores de pull-up externas: pendientes de documentar.

## Conexiones permanentes ESP32 - MMDVM

| ESP32 | MMDVM |
|---|---|
| 3V3 | 3V3 |
| 5V | 5V (adicional, no necesaria) |
| GND | GND |
| TX / GPIO1 | TXD |
| RX / GPIO3 | RXD |
| GPIO21 | SDA |
| GPIO22 | SCL |

La conexión simultánea de 3V3 y 5V requiere comprobar previamente los reguladores.


## Selector JP_EN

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


## Pulsadores AT32

| Pulsador | Conexión al pulsar |
|---|---|
| BOOT | BOOT0 a 3,3 V |
| RST | NRST a GND |

## Esquema aprobado

[Esquema eléctrico SVG](../esquemas/ARIELO_RF_V2_ESQUEMA_CONEXIONES.svg)

## Observaciones

Esta tabla utiliza nombres de señales y GPIO.

No representa la posición física de los conectores
ni la numeración de pines del encapsulado.

Los puntos de alimentación, resistencias pull-up
y posiciones físicas de los puentes deben verificarse
sobre el hardware utilizado.
