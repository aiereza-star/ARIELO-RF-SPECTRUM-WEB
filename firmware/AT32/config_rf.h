#ifndef ARIELO_CONFIG_RF_H
#define ARIELO_CONFIG_RF_H

#include <stdint.h>
#include <stddef.h>

#define CFG_MAGIC       0xA8U
#define CFG_VERSION     1U
#define CFG_BYTES       22U

#define CFG_CONSULTAR   1U
#define CFG_SIN_ORDEN   2U
#define CFG_CONFIGURAR  3U
#define CFG_APLICADA    4U
#define CFG_RECHAZADA   5U

#define CFG_UHF         1U
#define CFG_VHF         2U

#define CFG_PUNTOS      101U

#define CFG_UHF_MIN     433000000U
#define CFG_UHF_MAX     438000000U

#define CFG_VHF_MIN     144000000U
#define CFG_VHF_MAX     146000000U

#define CFG_SPAN_MIN    500000U

#define CFG_VHF_HABILITADA 1U

typedef struct
{
    uint8_t tipo;
    uint8_t banda;

    uint32_t consulta;
    uint32_t id;

    uint32_t inicio_hz;
    uint32_t final_hz;

} config_rf_t;

static inline uint16_t cfg_crc16(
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

static inline void cfg_put32(
    uint8_t *p,
    uint32_t valor
)
{
    for (unsigned i = 0; i < 4; i++)
        p[i] = (uint8_t)(valor >> (8U*i));
}

static inline uint32_t cfg_get32(
    const uint8_t *p
)
{
    uint32_t valor = 0;

    for (unsigned i = 0; i < 4; i++)
        valor |= (uint32_t)p[i] << (8U*i);

    return valor;
}

/*
 * Validacion de estructura.
 *
 * No significa que una frecuencia
 * este autorizada fisicamente.
 */

static inline int cfg_forma(
    const config_rf_t *c
)
{
    if (!c || !c->consulta)
        return 0;

    switch (c->tipo)
    {
        case CFG_CONSULTAR:
        case CFG_SIN_ORDEN:

            return
                c->banda == 0 &&
                c->id == 0 &&
                c->inicio_hz == 0 &&
                c->final_hz == 0;

        case CFG_CONFIGURAR:
        case CFG_APLICADA:
        case CFG_RECHAZADA:

            return c->id != 0;

        default:
            return 0;
    }
}

static inline int cfg_codificar(
    const config_rf_t *c,
    uint8_t *p,
    size_t n
)
{
    if (!p || n != CFG_BYTES || !cfg_forma(c))
        return 0;

    p[0] = CFG_MAGIC;
    p[1] = CFG_VERSION;
    p[2] = c->tipo;
    p[3] = c->banda;

    cfg_put32(p+4, c->consulta);
    cfg_put32(p+8, c->id);
    cfg_put32(p+12, c->inicio_hz);
    cfg_put32(p+16, c->final_hz);

    uint16_t crc = cfg_crc16(p, 20);

    p[20] = (uint8_t)crc;
    p[21] = (uint8_t)(crc >> 8);

    return 1;
}

static inline int cfg_decodificar(
    const uint8_t *p,
    size_t n,
    config_rf_t *salida
)
{
    if (!p || !salida || n != CFG_BYTES)
        return 0;

    if (
        p[0] != CFG_MAGIC ||
        p[1] != CFG_VERSION
    )
        return 0;

    uint16_t crc =
        (uint16_t)p[20] |
        ((uint16_t)p[21] << 8);

    if (cfg_crc16(p, 20) != crc)
        return 0;

    config_rf_t c = {
        .tipo = p[2],
        .banda = p[3],
        .consulta = cfg_get32(p+4),
        .id = cfg_get32(p+8),
        .inicio_hz = cfg_get32(p+12),
        .final_hz = cfg_get32(p+16)
    };

    if (!cfg_forma(&c))
        return 0;

    *salida = c;

    return 1;
}

/*
 * Comprobar que la respuesta corresponde
 * a la consulta actual.
 */

static inline int cfg_respuesta_actual(
    const config_rf_t *c,
    uint32_t consulta
)
{
    return cfg_forma(c) &&
        consulta != 0 &&
        c->consulta == consulta &&
        (
            c->tipo == CFG_SIN_ORDEN ||
            c->tipo == CFG_CONFIGURAR
        );
}

/*
 * Correlacion de confirmacion con la orden.
 */

static inline int cfg_confirmacion(
    const config_rf_t *orden,
    const config_rf_t *respuesta
)
{
    return
        cfg_forma(orden) &&
        cfg_forma(respuesta) &&
        orden->tipo == CFG_CONFIGURAR &&
        (
            respuesta->tipo == CFG_APLICADA ||
            respuesta->tipo == CFG_RECHAZADA
        ) &&
        orden->consulta == respuesta->consulta &&
        orden->id == respuesta->id &&
        orden->banda == respuesta->banda &&
        orden->inicio_hz == respuesta->inicio_hz &&
        orden->final_hz == respuesta->final_hz;
}

/*
 * Validar el plan RF.
 *
 * VHF previsto, pero no habilitado
 * hasta disponer de perfil RF validado.
 */

static inline int cfg_plan_rf(
    uint8_t banda,
    uint32_t inicio,
    uint32_t final,
    uint32_t *paso
)
{
    if (!paso)
        return 0;

    uint32_t minimo;
    uint32_t maximo;

    switch (banda)
    {
        case CFG_UHF:

            minimo = CFG_UHF_MIN;
            maximo = CFG_UHF_MAX;
            break;

        case CFG_VHF:

            if (!CFG_VHF_HABILITADA)
                return 0;

            minimo = CFG_VHF_MIN;
            maximo = CFG_VHF_MAX;
            break;

        default:
            return 0;
    }

    if (
        inicio < minimo ||
        final > maximo ||
        final <= inicio
    )
        return 0;

    uint32_t span = final - inicio;

    if (span < CFG_SPAN_MIN)
        return 0;

    /*
     * No redondear silenciosamente.
     * Los 101 puntos deben alcanzar
     * exactamente la frecuencia final nominal.
     */

    if (span % (CFG_PUNTOS-1U))
        return 0;

    *paso = span / (CFG_PUNTOS-1U);

    return 1;
}

#endif
