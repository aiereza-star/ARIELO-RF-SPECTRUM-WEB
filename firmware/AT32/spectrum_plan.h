#ifndef ARIELO_SPECTRUM_PLAN_H
#define ARIELO_SPECTRUM_PLAN_H

#include <stdint.h>
#include "rf_plan.h"

#define ESPECTRO_PUNTOS RF_PLAN_PUNTOS

/*
 * Unico plan RF activo.
 * Modificar exclusivamente entre barridos.
 */

static rf_plan_t espectro_plan_activo;

static inline uint32_t espectro_hz(unsigned i)
{
    uint32_t hz = 0;

    if (!rf_plan_hz(
            &espectro_plan_activo,
            i,
            &hz))
        return 0;

    return hz;
}

static inline int espectro_r0_permitido(
    uint32_t palabra
)
{
    return rf_plan_autorizado(
        &espectro_plan_activo,
        palabra
    );
}

#endif
