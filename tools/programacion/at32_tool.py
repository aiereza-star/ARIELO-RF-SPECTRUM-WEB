#!/usr/bin/env python3
"""
ARIELO RF SPECTRUM WEB V2.0
EA7JTP

Herramienta ISP AT32F415.
Backup, instalacion y recuperacion.
Linux - Python 3 - UART 9600 8E1.
"""

import argparse
import os
import tty
import termios
import select
import time
import json
import hashlib

from pathlib import Path
from contextlib import contextmanager

import at32_isp as isp
import at32_plan as plan


def exigir(condicion, mensaje):
    if not condicion:
        raise RuntimeError(mensaje)


def sha(datos):
    return hashlib.sha256(datos).hexdigest()


def ruta_privada(ruta):

    ruta = Path(ruta).expanduser().resolve()
    repo = Path(__file__).resolve().parents[2]

    exigir(
        ruta != repo and repo not in ruta.parents,
        "GUARDAR_BACKUP_FUERA_DEL_REPOSITORIO"
    )

    return ruta


def guardar_archivo(ruta, datos):

    with ruta.open("xb") as f:

        f.write(datos)
        f.flush()
        os.fsync(f.fileno())

    exigir(
        ruta.read_bytes() == datos,
        "ERROR_VERIFICACION_ARCHIVO"
    )


def guardar_backup(ruta, flash, usd):

    ruta = ruta_privada(ruta)

    exigir(
        len(flash) == plan.CAPACIDAD,
        "FLASH_BACKUP_INVALIDA"
    )

    exigir(
        len(usd) == 16,
        "USD_BACKUP_INVALIDA"
    )

    ruta.mkdir(mode=0o700, exist_ok=False)

    guardar_archivo(ruta / "flash.bin", flash)
    guardar_archivo(ruta / "usd.bin", usd)

    manifiesto = {
        "formato": 1,
        "device_id": "0410",
        "flash_bytes": len(flash),
        "flash_sha256": sha(flash),
        "usd_bytes": len(usd),
        "usd_sha256": sha(usd)
    }

    guardar_archivo(
        ruta / "manifest.json",
        (
            json.dumps(manifiesto, indent=2) + "\n"
        ).encode()
    )

    comprobada, usd_comprobada = cargar_backup(ruta)

    exigir(
        comprobada == flash and usd_comprobada == usd,
        "BACKUP_VERIFICACION_FAIL"
    )

    for p in ruta.iterdir():
        p.chmod(0o400)

    ruta.chmod(0o500)

    print("BACKUP_FISICO_VERIFICADO=PASS")
    print("FLASH_SHA256=" + sha(flash))


def cargar_backup(ruta):

    ruta = ruta_privada(ruta)

    meta = json.loads(
        (ruta / "manifest.json").read_text()
    )

    flash = (ruta / "flash.bin").read_bytes()
    usd = (ruta / "usd.bin").read_bytes()

    exigir(
        meta["formato"] == 1
        and meta["device_id"] == "0410"
        and meta["flash_bytes"] == plan.CAPACIDAD
        and meta["usd_bytes"] == 16,
        "FORMATO_BACKUP_INVALIDO"
    )

    exigir(
        len(flash) == plan.CAPACIDAD
        and len(usd) == 16,
        "LONGITUD_BACKUP_INVALIDA"
    )

    exigir(
        sha(flash) == meta["flash_sha256"]
        and sha(usd) == meta["usd_sha256"],
        "INTEGRIDAD_BACKUP_FAIL"
    )

    return flash, usd


@contextmanager
def conexion(puerto):

    exigir(
        isp.fd is None,
        "PUERTO_YA_ABIERTO"
    )

    isp.borrados = 0
    isp.escrituras = 0

    isp.fd = os.open(
        puerto,
        os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK
    )

    try:

        tty.setraw(isp.fd)

        cfg = termios.tcgetattr(isp.fd)

        cfg[2] &= ~(
            termios.PARODD |
            termios.CSTOPB |
            termios.CSIZE |
            getattr(termios, "CRTSCTS", 0)
        )

        cfg[2] |= (
            termios.CS8 |
            termios.PARENB |
            termios.CLOCAL |
            termios.CREAD
        )

        cfg[4] = termios.B9600
        cfg[5] = termios.B9600

        termios.tcsetattr(
            isp.fd, termios.TCSANOW, cfg
        )

        print("UART=9600 8E1")
        print("BOOT0=3V3")
        print("BOOT1=GND")

        input(
            "Realiza RESET del AT32, "
            "libera NRST y pulsa ENTER: "
        )

        time.sleep(0.3)

        termios.tcflush(
            isp.fd, termios.TCIOFLUSH
        )

        isp.enviar(b"\x7f")
        isp.ack("SINCRONIZACION_ISP")

        isp.enviar(b"\x02\xfd")
        isp.ack("GET_ID")

        exigir(
            isp.recibir(1) == b"\x01",
            "LONGITUD_ID_INVALIDA"
        )

        exigir(
            isp.recibir(2) == b"\x04\x10",
            "DEVICE_ID_NO_ADMITIDO"
        )

        isp.ack("GET_ID_FIN")

        exigir(
            isp.leer_memoria(0x1ffff7e0, 2)
            == b"\x80\x00",
            "CAPACIDAD_FLASH_NO_ADMITIDA"
        )

        print("DEVICE_ID=0x0410")
        print("CAPACIDAD_FLASH=128KB")
        print("IDENTIFICACION_ISP=PASS")

        yield

    finally:

        os.close(isp.fd)
        isp.fd = None

        print("COMANDOS_BORRADO:", isp.borrados)
        print("COMANDOS_ESCRITURA:", isp.escrituras)


def reposo():

    listos, _, _ = select.select(
        [isp.fd], [], [], 0.2
    )

    exigir(
        not listos,
        "DATOS_SERIE_INESPERADOS"
    )


def leer_estado():

    usd_antes = isp.leer_memoria(isp.USD_ADDR, 16)

    actual = isp.leer_flash()

    usd_despues = isp.leer_memoria(isp.USD_ADDR, 16)

    exigir(
        len(actual) == plan.CAPACIDAD
        and len(usd_antes) == 16
        and usd_antes == usd_despues,
        "LECTURA_ESTADO_INVALIDA"
    )

    reposo()

    return actual, usd_antes


def intervenir(
    modo,
    original,
    usd_original,
    firmware=None,
    confirmar=input
):

    actual, usd_actual = leer_estado()

    exigir(
        usd_actual == usd_original,
        "USD_NO_COINCIDE_CON_BACKUP"
    )

    exigir(
        actual[plan.ZONA:] == original[plan.ZONA:],
        "ZONA_PROTEGIDA_NO_COINCIDE"
    )

    if modo == "flash":

        exigir(
            actual == original,
            "FLASH_ACTUAL_NO_COINCIDE_CON_BACKUP"
        )

        objetivo = plan.crear_imagen(
            original, firmware
        )

        permiso = "GRABAR_V2_0"

    elif modo == "restore":

        objetivo = original
        permiso = "RECUPERAR_BACKUP"

    else:
        raise RuntimeError("MODO_INVALIDO")

    if actual == objetivo:

        print("IMAGEN_YA_PRESENTE=PASS")
        print("MODIFICACIONES=0")

        return

    sectores, bloques = plan.crear_plan(
        actual, objetivo
    )

    print("SHA256_ORIGEN=" + sha(actual))
    print("SHA256_DESTINO=" + sha(objetivo))
    print("SECTORES_AUTORIZADOS=0..12")
    print("BLOQUES_PLANIFICADOS=" + str(len(bloques)))
    print("BORRADO_MASIVO=PROHIBIDO")
    print("USD=NO_MODIFICAR")
    print("CONFIRMA_QUE_ES_LA_MISMA_PLACA_DEL_BACKUP")

    exigir(
        confirmar("Escribe " + permiso + ": ").strip()
        == permiso,
        "OPERACION_NO_AUTORIZADA"
    )

    # Revalidacion inmediatamente antes de escribir.

    exigir(
        isp.leer_zona(isp.BASE, plan.ZONA)
        == actual[:plan.ZONA],
        "ZONA_PREVIA_MODIFICADA"
    )

    exigir(
        isp.leer_memoria(isp.USD_ADDR, 16)
        == usd_original,
        "USD_PREVIA_MODIFICADA"
    )

    testigo = actual[
        plan.ZONA:plan.ZONA+plan.SECTOR
    ]

    exigir(
        isp.leer_zona(
            isp.BASE + plan.ZONA,
            plan.SECTOR
        ) == testigo,
        "SECTOR_TESTIGO_PREVIO_FAIL"
    )

    reposo()

    print("=== BORRADO SELECTIVO ===")

    for sector in sectores:
        isp.borrar_sector(sector)

    exigir(
        isp.leer_zona(isp.BASE, plan.ZONA)
        == b"\xff"*plan.ZONA,
        "ZONA_BORRADA_FAIL"
    )

    exigir(
        isp.leer_zona(
            isp.BASE + plan.ZONA,
            plan.SECTOR
        ) == testigo,
        "SECTOR_TESTIGO_MODIFICADO"
    )

    print("=== PROGRAMACION CODIGO ===")

    for offset, datos in bloques:

        if offset != 0:

            isp.escribir_bloque(
                isp.BASE + offset,
                datos
            )

    previa = isp.leer_zona(
        isp.BASE, plan.ZONA
    )

    exigir(
        previa[:plan.BLOQUE]
        == b"\xff"*plan.BLOQUE
        and previa[plan.BLOQUE:]
        == objetivo[plan.BLOQUE:plan.ZONA],
        "VERIFICACION_ANTES_VECTORES_FAIL"
    )

    print("CODIGO_VERIFICADO=PASS")

    # Escribir el bloque de vectores al final.

    for offset, datos in bloques:

        if offset == 0:

            isp.escribir_bloque(
                isp.BASE,
                datos
            )

    print("=== VERIFICACION FLASH COMPLETA ===")

    final = isp.leer_flash()

    exigir(
        final == objetivo,
        "FLASH_FINAL_NO_COINCIDE"
    )

    exigir(
        isp.leer_memoria(isp.USD_ADDR, 16)
        == usd_original,
        "USD_FINAL_MODIFICADA"
    )

    exigir(
        isp.borrados == len(sectores)
        and isp.escrituras == len(bloques),
        "CONTADORES_INCORRECTOS"
    )

    print("FLASH_COMPLETA_VERIFICADA=PASS")
    print("SECTORES_13_A_127_INTACTOS=PASS")
    print("USD_INTACTA=PASS")
    print("SHA256_FINAL=" + sha(final))
    print("OPERACION_" + modo.upper() + "=PASS")


def main():

    os.umask(0o077)

    parser = argparse.ArgumentParser(
        description="ARIELO RF SPECTRUM WEB - AT32 ISP"
    )

    parser.add_argument("--port", required=True)

    sub = parser.add_subparsers(
        dest="modo", required=True
    )

    for modo in ("backup", "flash", "restore"):

        p = sub.add_parser(modo)

        p.add_argument("--backup", required=True)

        if modo == "flash":
            p.add_argument("--firmware", required=True)

    args = parser.parse_args()

    respaldo = ruta_privada(args.backup)

    if args.modo == "backup":

        exigir(
            not respaldo.exists(),
            "BACKUP_YA_EXISTE_NO_SOBRESCRIBIR"
        )

        with conexion(args.port):

            flash, usd = leer_estado()

            exigir(
                isp.borrados == 0
                and isp.escrituras == 0,
                "BACKUP_SOLO_LECTURA_FAIL"
            )

            guardar_backup(respaldo, flash, usd)

        return

    original, usd = cargar_backup(respaldo)

    firmware = None

    if args.modo == "flash":

        firmware = Path(args.firmware).read_bytes()

        # Validar el firmware antes de abrir el puerto.

        plan.crear_imagen(original, firmware)

    print("BACKUP_INTEGRIDAD=PASS")

    with conexion(args.port):

        intervenir(
            args.modo,
            original,
            usd,
            firmware
        )


if __name__ == "__main__":

    try:
        main()

    except (Exception, KeyboardInterrupt) as error:

        print("ERROR:", error)
        print("OPERACION_DETENIDA")
        print("NO_REPETIR_SIN_DIAGNOSTICO")
        print("SI_HUBO_ESCRITURAS_NO_ARRANCAR_AT32")

        raise SystemExit(1)
