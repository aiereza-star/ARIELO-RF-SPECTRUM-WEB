#ifndef ARIELO_RF_PLAN_H
#define ARIELO_RF_PLAN_H

#include <stdint.h>
#include "config_rf.h"
#include "arielo_r0.h"

#define RF_PLAN_PUNTOS CFG_PUNTOS

typedef struct
{
    uint32_t inicio_hz;
    uint32_t final_hz;
    uint32_t paso_hz;

    uint32_t r0[RF_PLAN_PUNTOS];

    uint8_t banda;
    uint8_t valido;

} rf_plan_t;

/*
 * Crear un nuevo plan completo.
 *
 * Si falla cualquier comprobacion,
 * el plan de destino permanece intacto.
 *
 * Cada plan pertenece exclusivamente
 * a una de las bandas autorizadas.
 */

static inline int rf_plan_crear(
    rf_plan_t *destino,
    uint8_t banda,
    uint32_t inicio,
    uint32_t final
)
{
    if (!destino)
        return 0;

    rf_plan_t candidato = {0};

    uint32_t paso = 0;

    if (!cfg_plan_rf(
            banda, inicio, final, &paso))
        return 0;


    candidato.banda = banda;
    candidato.inicio_hz = inicio;
    candidato.final_hz = final;
    candidato.paso_hz = paso;

    for (unsigned i = 0;
         i < RF_PLAN_PUNTOS;
         i++)
    {
        uint32_t hz = inicio + i*paso;

        if (hz < inicio || hz > final)
            return 0;

        uint32_t r0 = 0;

        if (!arielo_calcular_r0_banda(
                banda, hz, &r0))
            return 0;

        /*
         * Seguridad absoluta del formato R0:
         * exclusivamente recepcion.
         */

        if (
            (r0 & 0xF800000FU) !=
            R0_CONTROL_RX
        )
            return 0;

        if (i && r0 <= candidato.r0[i-1])
            return 0;

        candidato.r0[i] = r0;
    }

    if (
        inicio + (RF_PLAN_PUNTOS-1U)*paso
        != final
    )
        return 0;

    candidato.valido = 1;

    /*
     * Publicar solamente cuando el plan
     * completo haya superado las pruebas.
     *
     * Ejecutar entre barridos.
     */

    *destino = candidato;

    return 1;
}

static inline int rf_plan_inicial(
    rf_plan_t *destino
)
{
    return rf_plan_crear(
        destino,
        CFG_UHF,
        CFG_UHF_MIN,
        CFG_UHF_MAX
    );
}

static inline int rf_plan_hz(
    const rf_plan_t *plan,
    unsigned indice,
    uint32_t *hz
)
{
    if (
        !plan ||
        !plan->valido ||
        !hz ||
        indice >= RF_PLAN_PUNTOS
    )
        return 0;

    *hz = plan->inicio_hz +
        indice*plan->paso_hz;

    return 1;
}

static inline int rf_plan_r0(
    const rf_plan_t *plan,
    unsigned indice,
    uint32_t *r0
)
{
    if (
        !plan ||
        !plan->valido ||
        !r0 ||
        indice >= RF_PLAN_PUNTOS
    )
        return 0;

    uint32_t palabra = plan->r0[indice];

    if (
        (palabra & 0xF800000FU)
        != R0_CONTROL_RX
    )
        return 0;

    *r0 = palabra;

    return 1;
}

/*
 * Autorizar exclusivamente palabras R0
 * pertenecientes al plan activo.
 */

static inline int rf_plan_autorizado(
    const rf_plan_t *plan,
    uint32_t palabra
)
{
    if (
        !plan ||
        !plan->valido ||
        (palabra & 0xF800000FU)
        != R0_CONTROL_RX
    )
        return 0;

    unsigned inferior = 0;
    unsigned superior = RF_PLAN_PUNTOS;

    while (inferior < superior)
    {
        unsigned medio = inferior +
            (superior-inferior)/2U;

        uint32_t valor = plan->r0[medio];

        if (palabra == valor)
            return 1;

        if (palabra < valor)
            superior = medio;
        else
            inferior = medio+1U;
    }

    return 0;
}

#endif
