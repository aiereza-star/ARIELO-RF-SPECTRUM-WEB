"""
ARIELO RF SPECTRUM WEB V2.0
EA7JTP

Planificador offline de FLASH AT32F415.
No contiene accesos al puerto serie.
"""

import hashlib

CAPACIDAD = 131072
SECTOR = 1024
BLOQUE = 256
SECTORES = 13
ZONA = SECTOR * SECTORES

FIRMWARE_BYTES = 12516

FIRMWARE_SHA256 = (
    "d384e12315d79074f69f15f01428d2d854"
    "a20afa508a82ee71dad17600bcbe2a"
)


def exigir(condicion, mensaje):

    if not condicion:
        raise ValueError(mensaje)


def crear_imagen(actual, firmware):

    exigir(
        len(actual) == CAPACIDAD,
        "CAPACIDAD_FLASH_INVALIDA"
    )

    exigir(
        len(firmware) == FIRMWARE_BYTES,
        "TAMANO_FIRMWARE_INVALIDO"
    )

    exigir(
        hashlib.sha256(firmware).hexdigest()
        == FIRMWARE_SHA256,
        "FIRMWARE_NO_AUTORIZADO"
    )

    objetivo = bytearray(actual)

    objetivo[:len(firmware)] = firmware

    return bytes(objetivo)


def crear_plan(actual, objetivo):

    exigir(
        len(actual) == CAPACIDAD
        and len(objetivo) == CAPACIDAD,
        "CAPACIDAD_FLASH_INVALIDA"
    )

    exigir(
        actual[ZONA:] == objetivo[ZONA:],
        "ZONA_PROTEGIDA_MODIFICADA"
    )

    offsets = [
        o for o in range(BLOQUE, ZONA, BLOQUE)
        if objetivo[o:o+BLOQUE] != b"\xff"*BLOQUE
    ]

    # Los vectores se programan al final.
    # Si estaban borrados, se conservan borrados.

    if objetivo[:BLOQUE] != b"\xff"*BLOQUE:
        offsets.append(0)

    bloques = [
        (o, objetivo[o:o+BLOQUE])
        for o in offsets
    ]

    sectores = tuple(range(SECTORES))

    simulada = bytearray(actual)

    for sector in sectores:

        inicio = sector * SECTOR

        simulada[inicio:inicio+SECTOR] = \
            b"\xff"*SECTOR

    for offset, datos in bloques:

        exigir(
            offset % BLOQUE == 0
            and 0 <= offset < ZONA
            and offset + len(datos) <= ZONA
            and len(datos) == BLOQUE,
            "BLOQUE_FUERA_DE_LIMITES"
        )

        exigir(
            simulada[offset:offset+BLOQUE]
            == b"\xff"*BLOQUE,
            "BLOQUE_NO_BORRADO"
        )

        simulada[offset:offset+BLOQUE] = datos

    exigir(
        bytes(simulada) == objetivo,
        "SIMULACION_NO_COINCIDE"
    )

    return sectores, bloques
