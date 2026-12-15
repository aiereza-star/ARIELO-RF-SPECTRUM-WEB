#ifndef ARIELO_CONFIG_I2C_MAESTRO_H
#define ARIELO_CONFIG_I2C_MAESTRO_H

#include "config_rf.h"
#include "spectrum_plan.h"

#define CFG_ESPERA_RESPUESTA_MS 50U

/*
 * Leer un byte desde un esclavo I2C.
 *
 * ACK=1 confirma y solicita otro byte.
 * ACK=0 finaliza la lectura mediante NACK.
 *
 * No modificar la configuracion GPIO.
 * SDA siempre se libera para recibir datos.
 */

static int i2c_read(
    uint8_t *salida,
    int ack
)
{
    uint8_t valor = 0;

    GPIOB_SCR = SDA;

    for (unsigned bit = 0; bit < 8; bit++)
    {
        i2c_delay();

        if (!scl_high())
        {
            i2c_release();
            return 0;
        }

        valor <<= 1;

        if (GPIOB_IDT & SDA)
            valor |= 1U;

        GPIOB_CLR = SCL;
        i2c_delay();
    }

    /*
     * El maestro genera el noveno pulso.
     */

    if (ack)
        GPIOB_CLR = SDA;
    else
        GPIOB_SCR = SDA;

    i2c_delay();

    if (!scl_high())
    {
        i2c_release();
        return 0;
    }

    GPIOB_CLR = SCL;
    i2c_delay();

    GPIOB_SCR = SDA;
    i2c_delay();

    *salida = valor;

    return 1;
}

/*
 * Leer exactamente una respuesta de
 * configuracion del ESP32.
 */

static int web_i2c_recibir(
    uint8_t *datos,
    size_t longitud
)
{
    if (!datos || longitud != CFG_BYTES)
        return 0;

    if (!i2c_start())
    {
        i2c_release();
        return 0;
    }

    /*
     * Direccion 0x42 con bit de lectura.
     * Byte de direccion = 0x85.
     */

    int correcto =
        i2c_write(
            (WEB_I2C_ADDR << 1) | 1U
        ) == 1;

    for (size_t i = 0;
         correcto && i < longitud;
         i++)
    {
        int ack = i + 1U < longitud;

        if (!i2c_read(datos+i, ack))
            correcto = 0;
    }

    int stop = i2c_stop();

    i2c_release();

    return correcto && stop;
}

/*
 * Confirmacion de diagnostico.
 *
 * Reutiliza el protocolo ARIELO de 8 bytes
 * ya soportado por el ESP32.
 *
 * No contiene ninguna orden RF.
 */

static void cfg_confirmar_prueba(
    uint32_t consulta
)
{
    uint8_t prueba[8] = {
        'A','R','I','E','L','O',
        (uint8_t)consulta,
        (uint8_t)(consulta >> 8)
    };

    if (!web_i2c_enviar(
            prueba, sizeof(prueba)))
    {
        uart_text(
            "CFG_CONFIRMACION=FAIL\r\n"
        );
    }
}

/*
 * Consultar al ESP32 al finalizar
 * un barrido completo.
 *
 * Configuracion RF dinamica UHF.
 * Aplicar exclusivamente entre barridos.
 */

static void cfg_aplicar_orden(
    const config_rf_t *orden
)
{
    /*
     * Esta funcion se ejecuta exclusivamente
     * despues de finalizar y publicar
     * el barrido completo.
     */

    config_rf_t confirmacion = *orden;

    uint8_t trama[CFG_BYTES];

    /*
     * El motor protegido conserva el plan
     * activo si el candidato no es valido.
     */

    if (rf_aplicar_configuracion(orden))
    {
        confirmacion.tipo = CFG_APLICADA;

        uart_text(
            "CFG_PLAN=APLICADO\r\n"
        );
    }
    else
    {
        confirmacion.tipo = CFG_RECHAZADA;

        uart_text(
            "CFG_PLAN=RECHAZADO\r\n"
        );
    }

    /*
     * Conservar consulta, ID, banda
     * y frecuencias de la orden original.
     */

    if (!cfg_confirmacion(
            orden,
            &confirmacion))
    {
        uart_text(
            "CFG_CONFIRMACION=ERROR\r\n"
        );

        return;
    }

    if (!cfg_codificar(
            &confirmacion,
            trama,
            sizeof(trama)))
    {
        uart_text(
            "CFG_CODIFICACION=FAIL\r\n"
        );

        return;
    }

    if (!web_i2c_enviar(
            trama,
            sizeof(trama)))
    {
        uart_text(
            "CFG_CONFIRMACION_RF=FAIL\r\n"
        );

        return;
    }

    uart_text(
        "CFG_CONFIRMACION_RF=PASS\r\n"
    );
}

static void cfg_consultar(void)
{
    static uint32_t identificador = 0;

    identificador++;

    if (!identificador)
        identificador = 1;

    config_rf_t consulta = {
        .tipo = CFG_CONSULTAR,
        .consulta = identificador
    };

    uint8_t tx[CFG_BYTES];
    uint8_t rx[CFG_BYTES];

    if (!cfg_codificar(
            &consulta, tx, sizeof(tx)))
    {
        uart_text("CFG_CONSULTA=ERROR\r\n");
        return;
    }

    if (!web_i2c_enviar(tx, sizeof(tx)))
    {
        uart_text("CFG_ENVIO=FAIL\r\n");
        return;
    }

    /*
     * El ESP32 debe tener tiempo de
     * precargar la respuesta antes
     * de comenzar la lectura.
     */

    delay_ms(CFG_ESPERA_RESPUESTA_MS);

    if (!web_i2c_recibir(rx, sizeof(rx)))
    {
        uart_text("CFG_LECTURA=FAIL\r\n");
        return;
    }

    config_rf_t respuesta;

    if (!cfg_decodificar(
            rx, sizeof(rx), &respuesta))
    {
        uart_text("CFG_RESPUESTA=CRC_O_FORMATO\r\n");
        return;
    }

    if (!cfg_respuesta_actual(
            &respuesta, identificador))
    {
        uart_text("CFG_RESPUESTA=NO_CORRELACIONADA\r\n");
        return;
    }

    if (respuesta.tipo == CFG_CONFIGURAR)
    {
        cfg_aplicar_orden(&respuesta);
        return;
    }

    if (respuesta.tipo != CFG_SIN_ORDEN)
        return;

    /*
     * Solamente llegar aqui si:
     *
     * - Lectura completa de 22 bytes.
     * - CRC16 correcto.
     * - Version correcta.
     * - Identificador coincidente.
     * - Respuesta SIN_ORDEN.
     */

    cfg_confirmar_prueba(identificador);
}

#endif
