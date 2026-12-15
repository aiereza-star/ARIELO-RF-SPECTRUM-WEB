#ifndef ARIELO_CONFIG_GESTOR_H
#define ARIELO_CONFIG_GESTOR_H

#include <stdint.h>
#include "config_rf.h"

#define GESTOR_MAX_INTENTOS 3U
#define GESTOR_PLAZO_MS 15000ULL

typedef enum {
    GESTOR_SIN_ORDEN = 0,
    GESTOR_PENDIENTE,
    GESTOR_CONFIRMADA,
    GESTOR_ACTIVA,
    GESTOR_RECHAZADA,
    GESTOR_SIN_CONFIRMACION
} gestor_estado_t;

typedef struct {
    gestor_estado_t estado;

    uint32_t ultimo_id;

    config_rf_t orden;

    uint64_t solicitud_ms;

    unsigned intentos;
    uint8_t confirmada_at32;

    /* Ultimo rango realmente observado. */

    uint8_t espectro_valido;
    uint8_t activo_banda;
    uint32_t activo_inicio_hz;
    uint32_t activo_final_hz;
    uint32_t activo_paso_hz;
    uint64_t espectro_ms;

} config_gestor_t;

/*
 * El llamador debe serializar los accesos.
 * Tiempo monotono expresado en milisegundos.
 */

int gestor_ocupado(
    const config_gestor_t *g
);

void gestor_tick(
    config_gestor_t *g,
    uint64_t ahora
);

/*
 *  1 = solicitud aceptada
 *  0 = solicitud invalida
 * -1 = existe otra solicitud pendiente
 */

int gestor_solicitar(
    config_gestor_t *g,
    uint8_t banda,
    uint32_t inicio,
    uint32_t final,
    uint64_t ahora,
    uint32_t *id
);

int gestor_responder(
    config_gestor_t *g,
    const config_rf_t *consulta,
    uint64_t ahora,
    config_rf_t *respuesta
);

int gestor_confirmar(
    config_gestor_t *g,
    const config_rf_t *respuesta,
    uint64_t ahora
);

int gestor_observar(
    config_gestor_t *g,
    uint32_t inicio,
    uint32_t paso,
    uint64_t ahora
);

#endif
