import os
import tempfile
import unittest

from pathlib import Path
from unittest.mock import patch

import at32_tool as tool
import at32_plan as plan


class ISP_Falso:

    BASE = 0x08000000
    USD_ADDR = 0x1ffff800

    def __init__(self, flash, usd):

        self.memoria = bytearray(flash)
        self.usd = usd

        self.borrados = 0
        self.escrituras = 0

        self.offsets = []
        self.fallo = False

    def leer_flash(self):
        return bytes(self.memoria)

    def leer_memoria(self, addr, n):

        if addr == self.USD_ADDR:
            return self.usd[:n]

        return self.leer_zona(addr, n)

    def leer_zona(self, addr, n):

        o = addr - self.BASE

        assert 0 <= o <= len(self.memoria)-n

        return bytes(self.memoria[o:o+n])

    def borrar_sector(self, sector):

        assert 0 <= sector < 13

        o = sector * plan.SECTOR

        self.memoria[o:o+plan.SECTOR] = \
            b"\xff"*plan.SECTOR

        self.borrados += 1

    def escribir_bloque(self, addr, datos):

        o = addr - self.BASE

        assert 0 <= o
        assert o + len(datos) <= plan.ZONA

        assert self.memoria[o:o+len(datos)] \
            == b"\xff"*len(datos)

        if self.fallo and self.escrituras == 3:
            raise RuntimeError("FALLO_SIMULADO")

        self.memoria[o:o+len(datos)] = datos

        self.escrituras += 1
        self.offsets.append(o)


class Pruebas(unittest.TestCase):

    @classmethod
    def setUpClass(cls):

        repo = Path(__file__).resolve().parents[2]

        cls.firmware = (
            repo /
            "firmware/AT32/build/"
            "ARIELO_RF_SPECTRUM_01H12E.bin"
        ).read_bytes()

        cls.original = bytes(
            (i*37+19) % 256
            for i in range(plan.CAPACIDAD)
        )

        cls.usd = bytes(range(16))

    def ejecutar(self, isp, modo, permiso):

        with patch.object(tool, "isp", isp), \
             patch.object(tool, "reposo"):

            tool.intervenir(
                modo,
                self.original,
                self.usd,
                self.firmware,
                confirmar=lambda _: permiso
            )

    def test_01_programacion(self):

        isp = ISP_Falso(self.original, self.usd)

        self.ejecutar(isp, "flash", "GRABAR_V2_0")

        esperado = plan.crear_imagen(
            self.original, self.firmware
        )

        self.assertEqual(isp.leer_flash(), esperado)
        self.assertEqual(isp.borrados, 13)
        self.assertEqual(isp.offsets[-1], 0)

    def test_02_recuperacion(self):

        objetivo = plan.crear_imagen(
            self.original, self.firmware
        )

        isp = ISP_Falso(objetivo, self.usd)

        self.ejecutar(
            isp, "restore", "RECUPERAR_BACKUP"
        )

        self.assertEqual(
            isp.leer_flash(), self.original
        )

    def test_03_recuperacion_interrumpida(self):

        isp = ISP_Falso(self.original, self.usd)

        isp.fallo = True

        with self.assertRaises(RuntimeError):

            self.ejecutar(
                isp, "flash", "GRABAR_V2_0"
            )

        self.assertNotEqual(
            isp.leer_flash(), self.original
        )

        isp = ISP_Falso(
            isp.leer_flash(), self.usd
        )

        self.ejecutar(
            isp, "restore", "RECUPERAR_BACKUP"
        )

        self.assertEqual(
            isp.leer_flash(), self.original
        )

    def test_04_permiso_incorrecto(self):

        isp = ISP_Falso(self.original, self.usd)

        with self.assertRaises(RuntimeError):

            self.ejecutar(isp, "flash", "NO")

        self.assertEqual(isp.borrados, 0)
        self.assertEqual(isp.escrituras, 0)

    def test_05_usd_distinta(self):

        isp = ISP_Falso(
            self.original, b"\xff"*16
        )

        with self.assertRaises(RuntimeError):

            self.ejecutar(
                isp, "flash", "GRABAR_V2_0"
            )

        self.assertEqual(isp.borrados, 0)
        self.assertEqual(isp.escrituras, 0)

    def test_06_zona_protegida_distinta(self):

        memoria = bytearray(self.original)
        memoria[plan.ZONA] ^= 1

        isp = ISP_Falso(memoria, self.usd)

        with self.assertRaises(RuntimeError):

            self.ejecutar(
                isp, "restore", "RECUPERAR_BACKUP"
            )

        self.assertEqual(isp.borrados, 0)
        self.assertEqual(isp.escrituras, 0)

    def test_07_origen_incorrecto(self):

        memoria = bytearray(self.original)
        memoria[100] ^= 1

        isp = ISP_Falso(memoria, self.usd)

        with self.assertRaises(RuntimeError):

            self.ejecutar(
                isp, "flash", "GRABAR_V2_0"
            )

        self.assertEqual(isp.borrados, 0)
        self.assertEqual(isp.escrituras, 0)

    def test_08_backup_integridad(self):

        with tempfile.TemporaryDirectory() as tmp:

            ruta = Path(tmp) / "backup"

            try:

                tool.guardar_backup(
                    ruta,
                    self.original,
                    self.usd
                )

                self.assertEqual(
                    tool.cargar_backup(ruta),
                    (self.original, self.usd)
                )

                p = ruta / "flash.bin"
                p.chmod(0o600)

                memoria = bytearray(p.read_bytes())
                memoria[100] ^= 1
                p.write_bytes(memoria)

                with self.assertRaises(RuntimeError):
                    tool.cargar_backup(ruta)

            finally:

                if ruta.exists():

                    ruta.chmod(0o700)

                    for p in ruta.iterdir():
                        p.chmod(0o600)

    def test_09_backup_dentro_repo(self):

        repo = Path(__file__).resolve().parents[2]

        with self.assertRaises(RuntimeError):

            tool.ruta_privada(repo / "backup")

    def test_10_restauracion_innecesaria(self):

        isp = ISP_Falso(self.original, self.usd)

        self.ejecutar(
            isp, "restore", "RECUPERAR_BACKUP"
        )

        self.assertEqual(isp.borrados, 0)
        self.assertEqual(isp.escrituras, 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
