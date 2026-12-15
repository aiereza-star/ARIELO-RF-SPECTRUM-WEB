#ifndef ARIELO_RF_PERFIL_H
#define ARIELO_RF_PERFIL_H

#include <stdint.h>
#include "config_rf.h"

#define RF_R1_UHF 0x00575041UL
#define RF_R1_VHF 0x021F5041UL

/*
 * Seleccion del perfil.
 * Este modulo no escribe en el hardware.
 */

static inline int rf_perfil_r1(
    uint8_t banda,
    uint32_t *r1
)
{
    if (!r1)
        return 0;

    switch (banda)
    {
        case CFG_UHF:
            *r1 = RF_R1_UHF;
            return 1;

        case CFG_VHF:
            if (!CFG_VHF_HABILITADA)
                return 0;

            *r1 = RF_R1_VHF;
            return 1;

        default:
            return 0;
    }
}

#endif
