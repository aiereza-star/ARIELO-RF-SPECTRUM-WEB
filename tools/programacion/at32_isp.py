"""
ARIELO RF SPECTRUM WEB V2.0
EA7JTP

Motor ISP AT32F415.
Comunicacion serie 9600 8E1.

Modulo auxiliar: no abre el puerto
ni ejecuta operaciones al importarse.
"""

import os
import select
import time
import hashlib

from functools import reduce
from operator import xor

BASE = 0x08000000
SECTOR = 1024
CAPACIDAD = 131072
LIMITE = BASE + 13312
USD_ADDR = 0x1FFFF800

PAUSA_READ = 0.050
PAUSA_WRITE = 0.250

fd = None
borrados = 0
escrituras = 0

def exigir(condicion, mensaje):
    if not condicion:
        raise RuntimeError(mensaje)

def sha(datos):
    return hashlib.sha256(datos).hexdigest()

def enviar(datos):

    pendientes = memoryview(datos)
    limite = time.monotonic() + 5

    while pendientes:

        exigir(
            time.monotonic() < limite,
            "TIMEOUT_ENVIO"
        )

        _, listos, _ = select.select(
            [], [fd], [], 0.1
        )

        if listos:

            try:
                n = os.write(fd, pendientes)
                pendientes = pendientes[n:]
            except BlockingIOError:
                continue

def recibir(n, segundos=5):

    datos = bytearray()
    limite = time.monotonic() + segundos

    while len(datos) < n:

        restante = limite - time.monotonic()

        if restante <= 0:
            break

        listos, _, _ = select.select(
            [fd], [], [],
            min(restante, 0.1)
        )

        if listos:

            try:
                datos.extend(
                    os.read(fd, n-len(datos))
                )
            except BlockingIOError:
                continue

    return bytes(datos)

def ack(etapa, segundos=5):

    respuesta = recibir(1, segundos)

    exigir(
        respuesta == b"\x79",
        etapa + ": " +
        (respuesta.hex() if respuesta else "TIMEOUT")
    )

def direccion(addr):

    a = addr.to_bytes(4, "big")

    enviar(
        a + bytes([reduce(xor, a, 0)])
    )

def leer_memoria(addr, n):

    exigir(
        1 <= n <= 256,
        "LONGITUD_READ_FAIL"
    )

    time.sleep(PAUSA_READ)

    enviar(b"\x11\xEE")
    ack("COMANDO_READ")

    direccion(addr)
    ack("DIRECCION_READ")

    enviar(bytes([n-1, (n-1)^0xFF]))
    ack("LONGITUD_READ")

    datos = recibir(n)

    exigir(
        len(datos) == n,
        "LECTURA_INCOMPLETA"
    )

    return datos

def leer_zona(addr, longitud):

    datos = bytearray()

    for offset in range(0, longitud, 256):

        n = min(256, longitud-offset)

        datos.extend(
            leer_memoria(addr+offset, n)
        )

    return bytes(datos)

def leer_flash():

    datos = bytearray()

    for offset in range(0, CAPACIDAD, 256):

        datos.extend(
            leer_memoria(BASE+offset, 256)
        )

        if len(datos) % 16384 == 0:

            print(
                "VERIFICADOS=%6d / %d | %5.1f%%"
                % (
                    len(datos),
                    CAPACIDAD,
                    len(datos)*100/CAPACIDAD
                )
            )

    return bytes(datos)

def borrar_sector(sector):

    global borrados

    exigir(
        0 <= sector < 13,
        "SECTOR_NO_AUTORIZADO"
    )

    time.sleep(PAUSA_WRITE)

    enviar(b"\x44\xBB")
    ack("COMANDO_ERASE")

    paquete = (
        b"\x00\x00"
        + sector.to_bytes(2, "big")
    )

    borrados += 1

    enviar(
        paquete + bytes([reduce(xor, paquete, 0)])
    )

    ack("BORRADO_SECTOR_%d" % sector, 10)

    time.sleep(PAUSA_WRITE)

    leido = leer_zona(
        BASE + sector*SECTOR,
        SECTOR
    )

    exigir(
        leido == b"\xff"*SECTOR,
        "BORRADO_VERIFICACION_FAIL"
    )

    print(
        "SECTOR=%03d BORRADO=PASS"
        % sector
    )

def escribir_bloque(addr, datos):

    global escrituras

    exigir(
        addr % 4 == 0
        and len(datos) % 4 == 0,
        "ALINEACION_WRITE_FAIL"
    )

    exigir(
        4 <= len(datos) <= 256,
        "LONGITUD_WRITE_FAIL"
    )

    exigir(
        BASE <= addr < LIMITE
        and addr + len(datos) <= LIMITE,
        "DIRECCION_NO_AUTORIZADA"
    )

    exigir(
        leer_memoria(addr, len(datos))
        == b"\xff"*len(datos),
        "BLOQUE_PREVIO_NO_BORRADO"
    )

    time.sleep(PAUSA_WRITE)

    enviar(b"\x31\xCE")
    ack("COMANDO_WRITE")

    direccion(addr)
    ack("DIRECCION_WRITE")

    paquete = bytes([len(datos)-1]) + datos

    escrituras += 1

    enviar(
        paquete + bytes([reduce(xor, paquete, 0)])
    )

    ack("ESCRITURA_BLOQUE", 5)

    time.sleep(PAUSA_WRITE)

    exigir(
        leer_memoria(addr, len(datos)) == datos,
        "VERIFICACION_BLOQUE_FAIL"
    )

    print(
        "ADDR=0x%08X BYTES=%d ACK=79 PASS"
        % (addr, len(datos))
    )
