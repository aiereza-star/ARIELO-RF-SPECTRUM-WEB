# Manual de instalación

ARIELO RF SPECTRUM WEB V2.0 — EA7JTP

## 1. Antes de comenzar

Este proyecto sustituye el firmware original
del hotspot MMDVM por un firmware de recepción
y análisis espectral.

Hardware de referencia:

- MMDVM_HS_HAT revisión 1.7.
- AT32F415CBT7.
- ADF7021.
- OLED I2C.
- ESP32 clásico con FLASH de 4 MB.
- Adaptador USB-serie CH340.

Consultar primero:

- [Hardware](HARDWARE.md)
- [Tabla de conexiones](../hardware/conexiones/PINOUT.md)
- [Compilación](COMPILACION.md)

No programar placas de revisión desconocida.

## 2. Preparar los firmwares

Compilar el AT32 siguiendo las instrucciones
del manual de compilación.

El BIN autorizado por el programador público
debe tener exactamente 12516 bytes.

SHA256:

    d384e12315d79074f69f15f01428d2d854a20afa508a82ee71dad17600bcbe2a

Preparar también el firmware ESP32 con las
credenciales WiFi de la red del usuario.

## 3. Preparar el AT32 para ISP

El modo normal corresponde a izquierda-centro.
El modo ISP corresponde a centro-derecha.

El ESP32 permanece en RESET durante ISP.


1. Desconectar el USB.
2. Situar JP_EN en centro-derecha.
3. Mantener pulsado BOOT.
4. Conectar el USB al ordenador.
5. Soltar BOOT después del arranque.

Si el programador solicita un nuevo RESET,
mantener BOOT pulsado, pulsar y soltar RST,
soltar BOOT y pulsar ENTER.

TXD y RXD permanecen conectados.


El CH340 se comunica directamente con el AT32
a 9600 baudios, formato 8E1.

Identificar el puerto serie disponible:

    ls -l /dev/serial/by-id/

Los ejemplos utilizan /dev/ttyUSB0.
Sustituirlo por el puerto real del equipo.

## 4. Copia de seguridad del AT32

Desde la raíz del repositorio:

```bash
python3 tools/programacion/at32_tool.py \
    --port /dev/ttyUSB0 \
    backup \
    --backup "$HOME/MMDVM_BACKUP_01"
```

El programador solicitará realizar RESET
del AT32 y pulsar ENTER.

La copia contiene:

- flash.bin: 131072 bytes.
- usd.bin: 16 bytes.
- manifest.json: información e integridad SHA256.

No guardar estas copias dentro del repositorio.

Conservar cada copia asociada a su placa física.

La coincidencia del identificador de dispositivo
no identifica inequívocamente un chip individual.

Si la lectura o verificación falla, no continuar.

## 5. Programar el AT32

Una vez obtenida una copia válida:

```bash
python3 tools/programacion/at32_tool.py \
    --port /dev/ttyUSB0 \
    flash \
    --backup "$HOME/MMDVM_BACKUP_01" \
    --firmware firmware/AT32/build/ARIELO_RF_SPECTRUM_01H12E.bin
```

El programa verificará el firmware, la memoria
actual y la copia de seguridad.

Para autorizar la intervención solicitará:

    GRABAR_V2_0

La programación modifica exclusivamente
los sectores 0 a 12.

Los sectores 13 a 127 permanecen intactos.

Los vectores se programan al final.

No se realiza borrado masivo ni escritura USD.

Al finalizar debe aparecer:

    FLASH_COMPLETA_VERIFICADA=PASS
    SECTORES_13_A_127_INTACTOS=PASS
    USD_INTACTA=PASS
    OPERACION_FLASH=PASS

Si aparece un error durante la escritura,
no arrancar el AT32 ni repetir automáticamente
el procedimiento.

## 6. Recuperación del AT32

Utilizando exclusivamente la copia correspondiente
a la misma placa física:

```bash
python3 tools/programacion/at32_tool.py \
    --port /dev/ttyUSB0 \
    restore \
    --backup "$HOME/MMDVM_BACKUP_01"
```

La autorización solicitada será:

    RECUPERAR_BACKUP

La herramienta comprueba la integridad de la copia,
la USD y la zona FLASH que debe permanecer intacta.

La recuperación pública se ha probado mediante
simulación, incluyendo escrituras interrumpidas.

No modifica la USD ni restaura sectores fuera
de la zona autorizada.

## 7. Programar el ESP32

Antes de programar:

- Desconectar el USB.
- Situar JP_EN en izquierda-centro.
- Dejar BOOT del AT32 libre.
- Comprobar la identidad del ESP32 y su FLASH.
- Evitar interferencias del AT32 en la UART.

Las conexiones UART son permanentes.

Si existe actividad o contención en la UART,
detener el procedimiento y aislar las salidas
o mantener el AT32 en RESET durante la operación.

Realizar primero una copia completa de la FLASH
del ESP32 mediante Esptool.

No publicar esa copia.

Para una instalación nueva compatible:

```bash
cd firmware/ESP32
idf.py -DIDF_TARGET=esp32 build
idf.py -p /dev/ttyUSB0 flash
```

| Componente | Dirección |
|---|---|
| Bootloader | 0x1000 |
| Particiones | 0x8000 |
| APP | 0x10000 |

Para actualizar exclusivamente el APP de una
instalación ARIELO compatible ya existente:

```bash
idf.py -p /dev/ttyUSB0 app-flash
```

No utilizar app-flash sobre una tabla
de particiones desconocida.

## 8. Restablecer funcionamiento normal

1. Desconectar el USB.
2. Situar JP_EN en izquierda-centro.
3. Dejar libres BOOT y RST.
4. Mantener todas las conexiones permanentes.
5. Conectar nuevamente el USB.

El AT32 inicia el firmware espectral.

El ESP32 se conecta a la red WiFi configurada.

Consultar la IP asignada por el router
o mediante la salida serie del ESP32.

Abrir esa IP desde un navegador de la red local.

## 9. Validación inicial

- Comprobar el OLED.
- Comprobar el barrido UHF de 433 a 438 MHz.
- Abrir la interfaz WEB.
- Comprobar la actualización del espectro.
- Seleccionar VHF y aplicar el nuevo rango.
- Detectar una portadora en 2 metros.
- Volver a UHF y comprobar la recepción.

No conectar directamente un transmisor
a la entrada RF del analizador.

## 10. Alcance de la validación

El firmware original V2.0 ha sido probado
físicamente en el montaje de EA7JTP.

La variante pública del ESP32 ha sido compilada
con credenciales ficticias.

El programador público ha superado pruebas
simuladas de programación y recuperación,
pero no una grabación física integral propia.
