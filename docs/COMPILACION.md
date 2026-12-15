# Compilación de los firmwares

ARIELO RF SPECTRUM WEB V2.0 - EA7JTP

## 1. Firmware AT32F415

### Entorno validado

- Linux Ubuntu.
- GNU Make 4.4.1.
- ARM GNU GCC 14.2.1.
- GNU Binutils.
- Newlib para ARM.

### Instalación de herramientas

En Ubuntu o Debian:

```bash
sudo apt install make gcc-arm-none-eabi \
    binutils-arm-none-eabi \
    libnewlib-arm-none-eabi libnewlib-dev
```

### Compilación

Desde la raíz del repositorio:

```bash
cd firmware/AT32
make
```

Los resultados se generan en `build/`:

- ARIELO_RF_SPECTRUM_01H12E.bin
- ARIELO_RF_SPECTRUM_01H12E.hex
- ARIELO_RF_SPECTRUM_01H12E.elf
- ARIELO_RF_SPECTRUM_01H12E.map

### Verificación

```bash
sha256sum build/ARIELO_RF_SPECTRUM_01H12E.bin
```

Tamaño del BIN validado: 12516 bytes.

SHA256 de referencia:

```text
d384e12315d79074f69f15f01428d2d854a20afa508a82ee71dad17600bcbe2a
```

Con el entorno validado se ha reproducido
exactamente el firmware original.

Otras versiones de las herramientas pueden
generar resultados binarios diferentes.

El programador público comprueba esta huella
antes de autorizar una instalación.

### Limpiar compilación

```bash
make clean
```

## 2. Firmware ESP32

### Entorno validado

- ESP32 clásico.
- ESP-IDF v5.5.4.
- Python 3.12.15.
- Xtensa GCC 14.2.0.

Instalar ESP-IDF siguiendo su documentación oficial.

Activar el entorno antes de compilar.

### Configuración WiFi

Desde la raíz del repositorio:

```bash
cd firmware/ESP32
```

Crear el archivo privado si no existe:

```bash
test ! -e main/wifi_privado.h && \
cp main/wifi_privado.example.h main/wifi_privado.h
```

Editar `main/wifi_privado.h` e introducir
el SSID y la contraseña de la red WiFi.

La plantilla admite un SSID de hasta 31 bytes
y una contraseña de 8 a 63 bytes.

El archivo privado está excluido mediante `.gitignore`.

No publicar los binarios generados
con credenciales reales.

### Compilación

```bash
idf.py -DIDF_TARGET=esp32 build
```

El nombre interno del proyecto CMake conserva
la denominación histórica ARIELO_RF_WEB_01H12C1.

La versión funcional de la WEB es 01H12D9.

### Distribución de FLASH

| Elemento | Dirección |
|---|---|
| Bootloader | 0x1000 |
| Tabla de particiones | 0x8000 |
| APP | 0x10000 |

Configuración validada:

- FLASH de 4 MB.
- Modo DIO.
- Frecuencia FLASH de 40 MHz.
- Partición APP de 1 MB.

El APP de prueba con credenciales ficticias
ocupa 847792 bytes.

Los binarios personalizados no tienen por qué
coincidir con el SHA256 del firmware privado original.

## 3. Pruebas del programador ISP

Tras compilar el firmware AT32, desde la raíz:

```bash
cd tools/programacion
python3 -m unittest -v test_at32_tool
```

Estas pruebas no acceden al puerto serie
ni modifican microcontroladores.

## 4. Instalación física

Compilar no equivale a programar una placa.

Antes de realizar cualquier grabación, consultar
la documentación de hardware, comprobar
la compatibilidad del montaje y realizar
las copias de seguridad correspondientes.
