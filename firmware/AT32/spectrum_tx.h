#ifndef SPECTRUM_TX_H
#define SPECTRUM_TX_H

#include <stdint.h>
#include <stddef.h>

#define TX_MAGIC       0xA7U
#define TX_META        0x01U
#define TX_DATA        0x02U

#define TX_POINTS      101U
#define TX_RAW_BYTES   202U
#define TX_CHUNK       10U

#define TX_START_HZ    433000000UL
#define TX_STEP_HZ     50000UL

typedef int (*spectrum_sender_t)(
    const uint8_t *,
    size_t
);

static uint16_t tx_crc16(
    const uint8_t *p,
    size_t n
)
{
    uint16_t crc = 0xFFFFU;

    for (size_t i = 0; i < n; i++)
    {
        crc ^= (uint16_t)p[i] << 8;

        for (unsigned j = 0; j < 8; j++)
        {
            crc = (uint16_t)(
                (crc << 1) ^
                ((crc & 0x8000U) ? 0x1021U : 0U)
            );
        }
    }

    return crc;
}

static void tx_put16(
    uint8_t *p,
    uint16_t valor
)
{
    p[0] = (uint8_t)valor;
    p[1] = (uint8_t)(valor >> 8);
}

static void tx_put32(
    uint8_t *p,
    uint32_t valor
)
{
    for (unsigned i = 0; i < 4; i++)
        p[i] = (uint8_t)(valor >> (8*i));
}

static void tx_sellar(
    uint8_t *p,
    size_t n
)
{
    tx_put16(p+n-2, tx_crc16(p, n-2));
}

/*
 * Devuelve 1 si todas las transacciones
 * fueron confirmadas.
 *
 * Devuelve 0 ante el primer fallo.
 * Sin reintentos.
 */

static int spectrum_tx_send(
    uint16_t secuencia,
    const uint8_t *raw,
    spectrum_sender_t enviar
)
{
    uint8_t p[28];

    /* Cabecera espectral. */

    p[0] = TX_MAGIC;
    p[1] = TX_META;

    tx_put16(p+2, secuencia);

    p[4] = 0;
    p[5] = TX_POINTS;

    tx_put32(p+6, TX_START_HZ);
    tx_put32(p+10, TX_STEP_HZ);

    tx_put16(
        p+14,
        tx_crc16(raw, TX_RAW_BYTES)
    );

    tx_sellar(p, 18);

    if (!enviar(p, 18))
        return 0;

    /* Fragmentos de muestras RF. */

    for (unsigned offset = 0;
         offset < TX_POINTS;
         offset += TX_CHUNK)
    {
        unsigned cantidad = TX_POINTS - offset;

        if (cantidad > TX_CHUNK)
            cantidad = TX_CHUNK;

        size_t n = 8U + 2U * cantidad;

        p[0] = TX_MAGIC;
        p[1] = TX_DATA;

        tx_put16(p+2, secuencia);

        p[4] = (uint8_t)offset;
        p[5] = (uint8_t)cantidad;

        for (unsigned i = 0;
             i < 2U * cantidad;
             i++)
        {
            p[6+i] = raw[2U*offset+i];
        }

        tx_sellar(p, n);

        if (!enviar(p, n))
            return 0;
    }

    return 1;
}

#endif
