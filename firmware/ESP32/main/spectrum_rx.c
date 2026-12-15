#include "spectrum_rx.h"
#include "rf_metadatos.h"
#include <string.h>

uint16_t spectrum_crc16(
    const uint8_t *datos,
    size_t longitud
)
{
    uint16_t crc = 0xFFFFU;

    for (size_t i = 0; i < longitud; i++)
    {
        crc ^= (uint16_t)datos[i] << 8;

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

static uint16_t leer16(const uint8_t *p)
{
    return (uint16_t)(
        (uint16_t)p[0] |
        ((uint16_t)p[1] << 8)
    );
}

static uint32_t leer32(const uint8_t *p)
{
    return
        (uint32_t)p[0] |
        ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) |
        ((uint32_t)p[3] << 24);
}

static int rechazar(spectrum_rx_t *s)
{
    s->errores++;

    if (s->activo)
        s->abandonados++;

    s->activo = 0;
    s->siguiente = 0;
    s->temporal_inicio_hz = 0;
    s->temporal_paso_hz = 0;

    /* No modificar el ultimo espectro valido. */

    return -1;
}

int spectrum_feed(
    spectrum_rx_t *s,
    const uint8_t *p,
    size_t n
)
{
    if (!p || n < 8 || n > 28)
        return rechazar(s);

    if (p[0] != SPEC_MAGIC)
        return rechazar(s);

    if (spectrum_crc16(p, n-2) != leer16(p+n-2))
        return rechazar(s);

    uint16_t secuencia = leer16(p+2);

    unsigned offset = p[4];
    unsigned cantidad = p[5];

    if (p[1] == SPEC_META)
    {
        if (n != 18 ||
            offset != 0 ||
            cantidad != SPEC_POINTS)
            return rechazar(s);

        uint32_t inicio = leer32(p+6);
        uint32_t paso = leer32(p+10);

        /*
         * Validar metadatos RF bibanda.
         */

        if (!rf_metadatos_validar(
                inicio, paso, NULL, NULL))
            return rechazar(s);

        if (s->activo)
            s->abandonados++;

        s->activo = 1;
        s->secuencia = secuencia;
        s->crc_esperado = leer16(p+14);
        s->temporal_inicio_hz = inicio;
        s->temporal_paso_hz = paso;
        s->siguiente = 0;

        return 0;
    }

    if (p[1] != SPEC_DATA)
        return rechazar(s);

    if (!s->activo ||
        secuencia != s->secuencia)
        return rechazar(s);

    if (offset >= SPEC_POINTS ||
        offset != s->siguiente)
        return rechazar(s);

    unsigned restantes = SPEC_POINTS - offset;

    unsigned esperado =
        restantes > SPEC_CHUNK ?
        SPEC_CHUNK : restantes;

    if (cantidad != esperado ||
        n != 8U + 2U * cantidad)
        return rechazar(s);

    memcpy(
        s->temporal + 2U * offset,
        p + 6,
        2U * cantidad
    );

    s->siguiente += cantidad;

    if (s->siguiente < SPEC_POINTS)
        return 0;

    uint16_t crc = spectrum_crc16(
        s->temporal,
        SPEC_RAW_BYTES
    );

    if (crc != s->crc_esperado)
        return rechazar(s);

    /*
     * Publicacion exclusivamente cuando
     * todo el espectro esta verificado.
     */

    memcpy(
        s->ultimo,
        s->temporal,
        SPEC_RAW_BYTES
    );

    s->ultima_secuencia = secuencia;
    s->ultimo_crc = crc;

    s->inicio_hz = s->temporal_inicio_hz;
    s->paso_hz = s->temporal_paso_hz;

    s->valido = 1;
    s->completos++;

    s->activo = 0;
    s->siguiente = 0;
    s->temporal_inicio_hz = 0;
    s->temporal_paso_hz = 0;

    return 1;
}
