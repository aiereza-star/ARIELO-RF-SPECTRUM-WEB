/*
 * ARIELO RF SPECTRUM WEB V2.0
 * EA7JTP
 *
 * Copiar este archivo como wifi_privado.h
 * e introducir las credenciales de su propia red.
 *
 * SSID: maximo 31 bytes en esta plantilla.
 * Password WPA/WPA2: entre 8 y 63 bytes.
 *
 * No publicar wifi_privado.h.
 */

#ifndef WIFI_PRIVADO_H
#define WIFI_PRIVADO_H

#include <stdint.h>

static const uint8_t wifi_ssid[] = "TU_RED_WIFI";
static const uint8_t wifi_password[] = "TU_PASSWORD_WIFI";

_Static_assert(
    sizeof(wifi_ssid) <= 32,
    "SSID demasiado largo"
);

_Static_assert(
    sizeof(wifi_password) >= 9 &&
    sizeof(wifi_password) <= 64,
    "Longitud password incorrecta"
);

#endif
