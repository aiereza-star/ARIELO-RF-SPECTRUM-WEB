#ifndef SPECTRUM_RX_H
#define SPECTRUM_RX_H

#include <stdint.h>
#include <stddef.h>
#include "config_rf.h"

#define SPEC_MAGIC       0xA7U
#define SPEC_META        0x01U
#define SPEC_DATA        0x02U

#define SPEC_POINTS      101U
#define SPEC_RAW_BYTES   202U
#define SPEC_CHUNK       10U

#if SPEC_POINTS != CFG_PUNTOS
#error "Numero de puntos RF incompatible"
#endif

typedef struct {

    /* Espectro en construccion. */

    uint8_t activo;
    uint16_t secuencia;
    uint16_t crc_esperado;
    unsigned siguiente;

    uint32_t temporal_inicio_hz;
    uint32_t temporal_paso_hz;

    uint8_t temporal[SPEC_RAW_BYTES];

    /* Ultimo espectro completo valido. */

    uint8_t valido;
    uint16_t ultima_secuencia;
    uint16_t ultimo_crc;

    uint32_t inicio_hz;
    uint32_t paso_hz;

    uint8_t ultimo[SPEC_RAW_BYTES];

    /* Estadisticas. */

    unsigned completos;
    unsigned errores;
    unsigned abandonados;

} spectrum_rx_t;

uint16_t spectrum_crc16(
    const uint8_t *datos,
    size_t longitud
);

/*
 * Retorno:
 *  1 = espectro completo y valido
 *  0 = recepcion en progreso
 * -1 = trama incorrecta
 */

int spectrum_feed(
    spectrum_rx_t *s,
    const uint8_t *p,
    size_t n
);

#endif
