#include "config_gestor.h"
#include "rf_metadatos.h"

int gestor_ocupado(
    const config_gestor_t *g)
{
    return g->estado == GESTOR_PENDIENTE ||
           g->estado == GESTOR_CONFIRMADA;
}

void gestor_tick(
    config_gestor_t *g,
    uint64_t ahora)
{
    if (gestor_ocupado(g) &&
        ahora >= g->solicitud_ms &&
        ahora - g->solicitud_ms >=
            GESTOR_PLAZO_MS)
    {
        g->estado =
            GESTOR_SIN_CONFIRMACION;
    }
}

int gestor_solicitar(
    config_gestor_t *g,
    uint8_t banda,
    uint32_t inicio,
    uint32_t final,
    uint64_t ahora,
    uint32_t *id)
{
    uint32_t paso;

    gestor_tick(g, ahora);

    if (!id ||
        !cfg_plan_rf(
            banda, inicio, final, &paso))
    {
        return 0;
    }

    if (gestor_ocupado(g))
        return -1;

    g->ultimo_id++;

    if (!g->ultimo_id)
        g->ultimo_id = 1U;

    g->orden = (config_rf_t) {
        .tipo = CFG_CONFIGURAR,
        .banda = banda,
        .consulta = 0U,
        .id = g->ultimo_id,
        .inicio_hz = inicio,
        .final_hz = final
    };

    g->solicitud_ms = ahora;
    g->intentos = 0;
    g->confirmada_at32 = 0;
    g->estado = GESTOR_PENDIENTE;

    *id = g->ultimo_id;

    return 1;
}

int gestor_responder(
    config_gestor_t *g,
    const config_rf_t *consulta,
    uint64_t ahora,
    config_rf_t *respuesta)
{
    gestor_tick(g, ahora);

    if (!respuesta ||
        !cfg_forma(consulta) ||
        consulta->tipo != CFG_CONSULTAR)
    {
        return 0;
    }

    *respuesta = (config_rf_t) {
        .tipo = CFG_SIN_ORDEN,
        .consulta = consulta->consulta
    };

    if (g->estado == GESTOR_PENDIENTE &&
        g->intentos < GESTOR_MAX_INTENTOS)
    {
        g->orden.consulta =
            consulta->consulta;

        *respuesta = g->orden;

        g->intentos++;
    }

    return 1;
}

int gestor_confirmar(
    config_gestor_t *g,
    const config_rf_t *respuesta,
    uint64_t ahora)
{
    gestor_tick(g, ahora);

    if (g->estado != GESTOR_PENDIENTE ||
        !g->intentos ||
        !cfg_confirmacion(
            &g->orden, respuesta))
    {
        return 0;
    }

    if (respuesta->tipo == CFG_RECHAZADA)
    {
        g->estado = GESTOR_RECHAZADA;

        return 1;
    }

    g->confirmada_at32 = 1;

    g->estado = GESTOR_CONFIRMADA;

    return 1;
}

int gestor_observar(
    config_gestor_t *g,
    uint32_t inicio,
    uint32_t paso,
    uint64_t ahora)
{
    uint8_t banda = 0;
    uint32_t final = 0;

    gestor_tick(g, ahora);

    if (!rf_metadatos_validar(
            inicio, paso, &banda, &final))
    {
        return 0;
    }

    g->espectro_valido = 1;
    g->activo_banda = banda;
    g->activo_inicio_hz = inicio;
    g->activo_final_hz = final;
    g->activo_paso_hz = paso;
    g->espectro_ms = ahora;

    /*
     * La escala observada es independiente
     * del estado de la ultima solicitud.
     */

    if (gestor_ocupado(g) &&
        g->intentos &&
        g->orden.banda == banda &&
        g->orden.inicio_hz == inicio &&
        g->orden.final_hz == final)
    {
        g->estado = GESTOR_ACTIVA;
    }

    return 1;
}
