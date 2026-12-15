# ARIELO RF SPECTRUM WEB V2.0

### EA7JTP — Radioafición, electrónica y reciclaje tecnológico

![Version](https://img.shields.io/badge/version-2.0-blue)
![VHF](https://img.shields.io/badge/VHF-144--146_MHz-blue)
![UHF](https://img.shields.io/badge/UHF-433--438_MHz-blue)
![Platform](https://img.shields.io/badge/platform-AT32%20%2B%20ESP32-orange)
![Status](https://img.shields.io/badge/hardware-validated-brightgreen)

## Montaje original

![ARIELO RF SPECTRUM WEB V2.0](hardware/fotografias/01_MONTAJE_CON_ANTENA.webp)

[Galería completa del montaje y capturas VHF/UHF](docs/GALERIA.md)

## Presentación

ARIELO RF SPECTRUM WEB es una herramienta de análisis
espectral de radiofrecuencia desarrollada por EA7JTP
a partir de una placa hotspot MMDVM reutilizada.

El proyecto nace de la recuperación de una placa
que había quedado fuera de servicio como hotspot.

Aprovechando su microcontrolador AT32F415,
su transceptor ADF7021 y su pantalla OLED,
se ha desarrollado un nuevo firmware de recepción
y barrido espectral.

La incorporación de un ESP32 permite visualizar
y configurar el analizador desde un navegador WEB
mediante una conexión WiFi local.

No requiere servicios en la nube ni aplicaciones
comerciales externas para su funcionamiento.

## Características

| Parámetro | Característica |
|---|---|
| Versión | V2.0 |
| Banda VHF | 144 - 146 MHz |
| Banda UHF | 433 - 438 MHz |
| Ancho mínimo de barrido | 500 kHz |
| Ancho máximo VHF | 2 MHz |
| Ancho máximo UHF | 5 MHz |
| Puntos de barrido | 101 |
| Paso de frecuencia VHF | 5 - 20 kHz |
| Paso de frecuencia UHF | 5 - 50 kHz |
| Medición | RSSI nominal / nivel relativo |
| Visualización local | OLED |
| Visualización remota | WEB |
| Comunicación interna | I2C bidireccional |
| Conexión de usuario | WiFi local |
| Función RF | Recepción |

## Funciones

- Selección remota de banda VHF o UHF.
- Configuración de frecuencias inicial y final.
- Cálculo automático del paso de barrido.
- Visualización del espectro en tiempo real.
- Marcador automático de pico.
- Marcador manual.
- Función MAX HOLD.
- Confirmación del estado de las órdenes.
- Adaptación automática de la escala de frecuencia.
- Presentación local mediante pantalla OLED.

## Arquitectura

```text
                    ANTENA
                       |
                       v
                   ADF7021
                       |
                       v
                   AT32F415 --------> OLED
                       |
                       | I2C bidireccional
                       |
                       v
                     ESP32
                       |
                       | WiFi
                       |
                       v
                  NAVEGADOR WEB
```

El AT32 realiza el control del receptor RF,
la sintonía, la lectura RSSI y el barrido espectral.

El ESP32 recibe las muestras, verifica las tramas,
publica los datos y transmite las solicitudes de
configuración al AT32.

## Hardware de referencia

- Placa MMDVM_HS_HAT revisión 1.7.
- Microcontrolador AT32F415CBT7.
- Transceptor ADF7021.
- Pantalla OLED.
- ESP32 clásico.
- Adaptador USB-serie CH340.
- Antena adecuada para las bandas de trabajo.

La compatibilidad con otras revisiones de placas
MMDVM no está garantizada.

## Documentación del hardware

- [Hardware de referencia](docs/HARDWARE.md)
- [Tabla de conexiones](hardware/conexiones/PINOUT.md)

## Código fuente

| Directorio | Contenido |
|---|---|
| firmware/AT32 | Control RF y OLED |
| firmware/ESP32 | Comunicación I2C, WiFi y WEB |
| tools/programacion | Herramientas ISP y pruebas |
| hardware | Documentación del montaje |
| docs | Manuales y documentación |
| licenses | Avisos y licencias de terceros |

## Compilación

Consultar las instrucciones:

[Compilación de los firmwares](docs/COMPILACION.md)

El firmware AT32 puede reconstruirse desde sus fuentes
con GNU ARM GCC y Make.

El firmware ESP32 se compila mediante ESP-IDF,
utilizando las credenciales WiFi de cada usuario.

## Instalación y utilización

- [Manual de instalación](docs/INSTALACION.md)
- [Manual de usuario](docs/MANUAL_USUARIO.md)

## Seguridad y recuperación

Antes de modificar una placa es imprescindible
realizar una copia de seguridad de su firmware.

La herramienta ISP incorpora funciones de copia,
programación selectiva, verificación y recuperación.

No utiliza borrado masivo ni modifica la USD.

Las herramientas públicas de programación han sido
probadas mediante simulación. El motor ISP del que
proceden fue utilizado en el montaje original.

No publicar copias de memorias FLASH,
credenciales WiFi ni firmwares que las contengan.

## Alcance de las mediciones

Este equipo realiza un barrido de frecuencia
mediante un receptor sintonizado y lecturas RSSI.
No es un analizador FFT de banda instantánea.

Los niveles indicados en dBm son nominales
y no están calibrados con instrumental de referencia.

Su finalidad es detectar portadoras, observar
su frecuencia y comparar niveles relativos.

El paso de barrido no equivale necesariamente
al ancho de banda de resolución del receptor.

No conectar directamente la salida de un transmisor
a la entrada RF del analizador.

La WEB está destinada a una red local de confianza.
No dispone de autenticación de usuario.
No exponer directamente el servidor a Internet.

## Estado de validación

En diciembre de 2026 se ha comprobado físicamente:

- Recepción de portadoras en ambas bandas.
- Conmutación UHF/VHF en ambos sentidos.
- Configuración desde la WEB.
- Indicación relativa de nivel de señal.
- Actualización del OLED.
- Comunicación bidireccional AT32/ESP32.

Los marcadores y MAX HOLD se han probado en simulación.

La calibración absoluta, la monitorización directa
del PLL y las pruebas de estabilidad prolongada
quedan fuera de esta validación.

## Créditos

Desarrollo e integración:

**EA7JTP - Arielo**

Con reconocimiento a los desarrolladores de MMDVM,
MMDVM_HS, Artery Technology, ARM, Analog Devices
y Espressif por sus desarrollos y documentación.

## Licencias

Copyright (C) 2026 Arielo — EA7JTP.

El código propio de ARIELO RF SPECTRUM WEB
se distribuye bajo la licencia GNU General Public
License, versión 3 o, a elección del usuario,
cualquier versión posterior.

**SPDX: GPL-3.0-or-later**

- [Texto completo de la licencia GPLv3](LICENSE)
- [Alcance de la licencia](licenses/ALCANCE.md)
- [Créditos y procedencia](CREDITOS.md)

Los componentes de terceros conservan sus licencias
y avisos originales.

El software se distribuye sin garantía,
en los términos establecidos por la licencia.

---

**De un hotspot desahuciado a un analizador
de espectro bibanda.**

73 de EA7JTP.

## Esquema de conexiones V2.0

![Esquema eléctrico](hardware/esquemas/ARIELO_RF_V2_ESQUEMA_CONEXIONES.svg)

[Versión PNG](hardware/esquemas/ARIELO_RF_V2_ESQUEMA_CONEXIONES_COMPATIBLE.png)

