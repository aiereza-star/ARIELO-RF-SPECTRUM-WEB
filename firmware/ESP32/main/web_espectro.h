#ifndef WEB_ESPECTRO_H
#define WEB_ESPECTRO_H

#include <stdint.h>
#include "config_gestor.h" 

void web_espectro_publicar(
    const uint8_t *raw,
    uint16_t secuencia,
    uint16_t crc,
    uint32_t inicio_hz,
    uint32_t paso_hz
);

/*
 * Operaciones sincronizadas del gestor RF.
 */

int web_config_solicitar(
    uint8_t banda,
    uint32_t inicio,
    uint32_t final,
    uint32_t *id
);

int web_config_responder(
    const config_rf_t *consulta,
    config_rf_t *respuesta
);

int web_config_confirmar(
    const config_rf_t *respuesta
);

config_gestor_t web_config_copiar(void);

void web_espectro_iniciar(void);

#endif
