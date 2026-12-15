#ifndef ARIELO_RF_METADATOS_H
#define ARIELO_RF_METADATOS_H

#include <stdint.h>
#include "config_rf.h"

/*
 * Identificar la banda por las frecuencias.
 *
 * No modificar salidas si el plan es invalido.
 * No admitir desbordamientos aritmeticos.
 */

static inline int rf_metadatos_validar(
    uint32_t inicio,
    uint32_t paso,
    uint8_t *banda,
    uint32_t *final_hz)
{
    if (!paso ||
        paso >
            (UINT32_MAX-inicio) /
            (CFG_PUNTOS-1U))
    {
        return 0;
    }

    uint32_t final =
        inicio + paso*(CFG_PUNTOS-1U);

    uint32_t calculado = 0;
    uint8_t encontrada = 0;

    if (cfg_plan_rf(
            CFG_UHF,
            inicio,
            final,
            &calculado))
    {
        encontrada = CFG_UHF;
    }
    else if (cfg_plan_rf(
                 CFG_VHF,
                 inicio,
                 final,
                 &calculado))
    {
        encontrada = CFG_VHF;
    }

    if (!encontrada ||
        calculado != paso)
    {
        return 0;
    }

    if (banda)
        *banda = encontrada;

    if (final_hz)
        *final_hz = final;

    return 1;
}

#endif
