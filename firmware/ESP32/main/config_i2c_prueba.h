#ifndef ARIELO_CONFIG_I2C_PRUEBA_H
#define ARIELO_CONFIG_I2C_PRUEBA_H

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

#include "driver/i2c_slave.h"
#include "esp_err.h"
#include "config_rf.h"
#include "web_espectro.h"

/*
 * Transporte bidireccional dinamico.
 *
 * El AT32 conserva el control del bus.
 * El ESP32 entrega planes RF validados.
 * No modifica registros del ADF7021.
 * No ejecuta operaciones desde una ISR.
 */

static void config_i2c_procesar(
    i2c_slave_dev_handle_t dispositivo,
    const uint8_t *datos,
    size_t longitud
)
{
    config_rf_t consulta;

    if (!cfg_decodificar(
            datos, longitud, &consulta))
    {
        printf("CFG_RX=RECHAZADA CRC_O_FORMATO\n");
        return;
    }

    if (consulta.tipo == CFG_APLICADA ||
        consulta.tipo == CFG_RECHAZADA)
    {
        int aceptada =
            web_config_confirmar(&consulta);

        printf(
            "CFG_ACK=%s TIPO=%s "
            "CONSULTA=%u ID=%u\n",
            aceptada ? "VALIDA" : "IGNORADA",
            consulta.tipo == CFG_APLICADA ?
                "APLICADA" : "RECHAZADA",
            (unsigned)consulta.consulta,
            (unsigned)consulta.id
        );

        return;
    }

    if (consulta.tipo != CFG_CONSULTAR)
    {
        printf("CFG_RX=TIPO_NO_AUTORIZADO\n");
        return;
    }

    config_rf_t respuesta = {0};

    if (!web_config_responder(
            &consulta, &respuesta) ||
        !cfg_respuesta_actual(
            &respuesta, consulta.consulta))
    {
        printf("CFG_TX=RESPUESTA_INVALIDA\n");
        return;
    }

    /*
     * Defensa adicional antes de entregar
     * una orden de configuracion.
     */

    if (respuesta.tipo == CFG_CONFIGURAR)
    {
        uint32_t paso = 0;

        if (!cfg_plan_rf(
                respuesta.banda,
                respuesta.inicio_hz,
                respuesta.final_hz,
                &paso))
        {
            printf("CFG_TX=PLAN_RF_INVALIDO\n");
            return;
        }
    }

    uint8_t trama[CFG_BYTES];

    if (!cfg_codificar(
            &respuesta, trama, sizeof(trama)))
    {
        printf("CFG_TX=ERROR_CODIFICACION\n");
        return;
    }

    uint32_t escritos = 0;

    /*
     * Precargar los 22 bytes antes de
     * que el AT32 solicite la lectura.
     */

    esp_err_t resultado = i2c_slave_write(
        dispositivo,
        trama,
        sizeof(trama),
        &escritos,
        20
    );

    if (resultado != ESP_OK ||
        escritos != sizeof(trama))
    {
        printf(
            "CFG_TX=ERROR CONSULTA=%u "
            "BYTES=%u CODIGO=%s\n",
            (unsigned)consulta.consulta,
            (unsigned)escritos,
            esp_err_to_name(resultado)
        );

        return;
    }

    uint16_t crc = cfg_crc16(
        trama, CFG_BYTES-2U
    );

    printf(
        "CFG_TX=PREPARADA "
        "CONSULTA=%u TIPO=%s "
        "ID=%u INICIO=%u FINAL=%u "
        "BYTES=%u CRC=%04X\n",
        (unsigned)consulta.consulta,
        respuesta.tipo == CFG_CONFIGURAR ?
            "CONFIGURAR" : "SIN_ORDEN",
        (unsigned)respuesta.id,
        (unsigned)respuesta.inicio_hz,
        (unsigned)respuesta.final_hz,
        (unsigned)escritos,
        (unsigned)crc
    );
}

#endif
