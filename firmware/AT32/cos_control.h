
#ifndef ARIELO_COS_CONTROL_H
#define ARIELO_COS_CONTROL_H

#include "rssi_conversion.h"

#define COS_ON_DBM2  (-140)
#define COS_OFF_DBM2 (-152)

static int cos_siguiente(uint16_t raw, int anterior)
{
    int dbm2 = 0;
    int estado = rssi_convertir(raw, &dbm2);

    if (estado == 0)
        return 0;

    if (estado == 2)
        return 1;

    if (dbm2 >= COS_ON_DBM2)
        return 1;

    if (dbm2 <= COS_OFF_DBM2)
        return 0;

    return anterior ? 1 : 0;
}

#endif
