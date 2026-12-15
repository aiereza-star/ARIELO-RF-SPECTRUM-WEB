
#ifndef ARIELO_SPECTRUM_GRAPH_H
#define ARIELO_SPECTRUM_GRAPH_H

#include "spectrum_plan.h"
#include "rssi_conversion.h"

#define GRAFICO_Y_MIN 10
#define GRAFICO_Y_MAX 46

#define GRAFICO_DBM2_MIN (-200)
#define GRAFICO_DBM2_MAX (-94)
#define GRAFICO_RANGO_DBM2 \
    (GRAFICO_DBM2_MAX-GRAFICO_DBM2_MIN)

struct espectro_resultado
{
    int indice;
    int dbm2;
    int estado;
    unsigned invalidas;
};

static int espectro_y(int dbm2)
{
    int nivel = dbm2 - GRAFICO_DBM2_MIN;

    if (nivel < 0)
        nivel = 0;

    if (nivel > GRAFICO_RANGO_DBM2)
        nivel = GRAFICO_RANGO_DBM2;

    return GRAFICO_Y_MAX -
        nivel * (GRAFICO_Y_MAX-GRAFICO_Y_MIN)
        / GRAFICO_RANGO_DBM2;
}

static struct espectro_resultado espectro_resumir(
    const uint16_t *datos
)
{
    struct espectro_resultado r = {
        -1, 0, 0, 0
    };

    for (unsigned i = 0; i < ESPECTRO_PUNTOS; i++)
    {
        int dbm2 = 0;
        int estado = rssi_convertir(
            datos[i], &dbm2
        );

        if (!estado)
        {
            r.invalidas++;
            continue;
        }

        if (r.indice < 0 || dbm2 > r.dbm2)
        {
            r.indice = (int)i;
            r.dbm2 = dbm2;
            r.estado = estado;
        }
    }

    return r;
}

#endif
