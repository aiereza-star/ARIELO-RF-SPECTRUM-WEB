#ifndef ARIELO_R0_H
#define ARIELO_R0_H

#include <stdint.h>
#include "config_rf.h"

#define RX_MIN_HZ 430000000U
#define RX_MAX_HZ 440000000U
#define RX_IF_HZ     100000U

#define R0_CONTROL_RX 0x88000000U

static inline int arielo_calcular_r0_banda(
    uint8_t banda,
    uint32_t frecuencia,
    uint32_t *registro
)
{
    if (!registro)
        return 0;

    switch (banda)
    {
        case CFG_UHF:

            if (frecuencia < RX_MIN_HZ ||
                frecuencia > RX_MAX_HZ)
                return 0;

            break;

        case CFG_VHF:

            if (frecuencia < CFG_VHF_MIN ||
                frecuencia > CFG_VHF_MAX)
                return 0;

            break;

        default:
            return 0;
    }

    uint32_t lo = frecuencia - RX_IF_HZ;

    /*
     * PFD = 3686400 Hz
     * Divisor RF = 2
     * Modulo fraccional = 32768
     *
     * Resolucion = 225/4 Hz
     */

    uint32_t total =
        (lo * 4U + 112U) / 225U;

    uint32_t n = total >> 15;
    uint32_t f = total & 0x7FFFU;

    if (n < 23U || n > 255U)
        return 0;

    uint32_t r0 =
        R0_CONTROL_RX |
        (n << 19) |
        (f << 4);

    /* Seguridad: exclusivamente RX. */

    if ((r0 & 0xF800000FU)
        != R0_CONTROL_RX)
        return 0;

    *registro = r0;

    return 1;
}

static inline int arielo_calcular_r0(
    uint32_t frecuencia,
    uint32_t *registro
)
{
    return arielo_calcular_r0_banda(
        CFG_UHF,
        frecuencia,
        registro
    );
}

#endif
