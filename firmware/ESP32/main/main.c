#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "driver/gpio.h"
#include "driver/i2c_slave.h"
#include "esp_err.h"
#include "spectrum_rx.h"
#include "web_espectro.h"
#include "wifi_prueba.h"
#include "config_i2c_prueba.h"

#define PIN_SDA GPIO_NUM_21
#define PIN_SCL GPIO_NUM_22
#define DIRECCION_ESP32 0x42
#define MAX_TRAMA 32

typedef struct {
    uint32_t longitud;
    uint8_t datos[MAX_TRAMA];
} trama_t;

static QueueHandle_t cola_rx;
static spectrum_rx_t espectro;

static i2c_slave_dev_handle_t esclavo;

static volatile uint32_t descartadas;

/*
 * Callback ejecutado en contexto ISR.
 * Copiamos los datos inmediatamente.
 * No imprimimos ni esperamos dentro de la ISR.
 */

static bool recibir(
    i2c_slave_dev_handle_t dispositivo,
    const i2c_slave_rx_done_event_data_t *evento,
    void *arg)
{
    (void)dispositivo;
    (void)arg;

    BaseType_t despertar = pdFALSE;

    if (!evento || evento->length == 0)
        return false;

    if (!evento->buffer ||
        evento->length > MAX_TRAMA)
    {
        descartadas++;
        return false;
    }

    trama_t trama = {0};

    trama.longitud = evento->length;

    for (uint32_t i = 0;
         i < trama.longitud; i++)
    {
        trama.datos[i] = evento->buffer[i];
    }

    if (xQueueSendFromISR(
            cola_rx,
            &trama,
            &despertar
        ) != pdTRUE)
    {
        descartadas++;
    }

    return despertar == pdTRUE;
}

static void preparar_esclavo(void)
{
    cola_rx = xQueueCreate(
        16, sizeof(trama_t)
    );

    if (!cola_rx)
    {
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    }

    i2c_slave_config_t cfg = {
        .i2c_port = 0,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,

        .slave_addr = DIRECCION_ESP32,
        .addr_bit_len = I2C_ADDR_BIT_LEN_7,

        .send_buf_depth = 128,
        .receive_buf_depth = 256,

        .flags.enable_internal_pullup = false
    };

    ESP_ERROR_CHECK(
        i2c_new_slave_device(
            &cfg, &esclavo
        )
    );

    i2c_slave_event_callbacks_t callbacks = {
        .on_receive = recibir
    };

    ESP_ERROR_CHECK(
        i2c_slave_register_event_callbacks(
            esclavo,
            &callbacks,
            NULL
        )
    );
}

void app_main(void)
{
    preparar_esclavo();

    printf("\n");
    printf("==================================\n");
    printf("ARIELO RF SPECTRUM WEB\n");
    printf("EA7JTP - ESP32 01H12D6\n");
    printf("==================================\n");

    printf("MODO=I2C_ESCLAVO_V2\n");
    printf("DIRECCION=0x42\n");
    printf("SDA=GPIO21\n");
    printf("SCL=GPIO22\n");
    printf("PULLUP_INTERNA=NO\n");
    printf("MAESTRO_ESP32=NO\n");
    printf("WIFI=ARRANQUE_DIFERIDO\n");
    printf("BLUETOOTH=NO_INICIALIZADO\n");
    printf("ESCLAVO_I2C=LISTO\n");
    printf("PROTOCOLO_ESPECTRAL=V1\n");
    printf("COMPATIBILIDAD_ARIELO=SI\n");
    printf("CFG_I2C=HABILITADO\n");
    printf("CFG_MODO=CONFIGURACION_DINAMICA\n");
    wifi_prueba_iniciar();

    unsigned recibidas = 0;
    unsigned bytes = 0;
    unsigned pruebas_ok = 0;
    unsigned pruebas_error = 0;

    TickType_t ultimo = xTaskGetTickCount();

    for (;;)
    {
        trama_t trama;

        if (xQueueReceive(
                cola_rx,
                &trama,
                pdMS_TO_TICKS(200)
            ) == pdTRUE)
        {
            recibidas++;
            bytes += trama.longitud;

            if (trama.datos[0] == CFG_MAGIC)
            {
                config_i2c_procesar(
                    esclavo,
                    trama.datos,
                    trama.longitud
                );

                continue;
            }


            if (trama.datos[0] == SPEC_MAGIC)
            {
                int resultado = spectrum_feed(
                    &espectro,
                    trama.datos,
                    trama.longitud
                );

                if (resultado == 1)
                {
                    web_espectro_publicar(
                        espectro.ultimo,
                        espectro.ultima_secuencia,
                        espectro.ultimo_crc,
                        espectro.inicio_hz,
                        espectro.paso_hz
                    );


                    /*
                     * Exportar exclusivamente el ultimo
                     * espectro completo y verificado.
                     */

                    static char hexadecimal[405];

                    static const char digitos[] =
                        "0123456789ABCDEF";

                    for (unsigned i = 0;
                         i < SPEC_RAW_BYTES;
                         i++)
                    {
                        uint8_t valor =
                            espectro.ultimo[i];

                        hexadecimal[2U*i] =
                            digitos[valor >> 4];

                        hexadecimal[2U*i+1] =
                            digitos[valor & 0x0F];
                    }

                    hexadecimal[404] = '\0';

                    printf(
                        "ESPECTRO_RAW "
                        "SEQ=%u CRC=%04X DATA=%s\n",

                        (unsigned)
                            espectro.ultima_secuencia,

                        (unsigned)
                            espectro.ultimo_crc,

                        hexadecimal
                    );

                    printf(
                        "ESPECTRO_I2C=PASS "
                        "SEQ=%u TOTAL=%u "
                        "INICIO=%u PASO=%u "
                        "PUNTOS=101 CRC=%04X\n",

                        (unsigned)
                            espectro.ultima_secuencia,

                        espectro.completos,

                        (unsigned)
                            espectro.inicio_hz,

                        (unsigned)
                            espectro.paso_hz,

                        (unsigned)
                            espectro.ultimo_crc
                    );
                }
                else if (resultado < 0)
                {
                    printf(
                        "ESPECTRO_I2C=ERROR "
                        "ERRORES=%u "
                        "ABANDONADOS=%u\n",

                        espectro.errores,
                        espectro.abandonados
                    );
                }

                continue;
            }


            printf(
                "I2C_RX NUM=%u LEN=%u HEX=",
                recibidas,
                (unsigned)trama.longitud
            );

            for (unsigned i = 0;
                 i < trama.longitud; i++)
            {
                printf(
                    "%02X ",
                    (unsigned)trama.datos[i]
                );
            }

            printf("ASCII=");

            for (unsigned i = 0;
                 i < trama.longitud; i++)
            {
                unsigned c = trama.datos[i];

                printf(
                    "%c",
                    c >= 32 && c <= 126 ?
                    (int)c : '.'
                );
            }

            printf("\n");

            /*
             * Protocolo provisional:
             *
             * 6 bytes ASCII "ARIELO"
             * 2 bytes contador little endian
             */

            if (trama.longitud == 8 &&
                memcmp(
                    trama.datos,
                    "ARIELO",
                    6
                ) == 0)
            {
                unsigned secuencia =
                    (unsigned)trama.datos[6] |
                    ((unsigned)trama.datos[7] << 8);

                pruebas_ok++;

                printf(
                    "PRUEBA_AT32=PASS "
                    "SECUENCIA=%u TOTAL=%u\n",
                    secuencia,
                    pruebas_ok
                );
            }
            else
            {
                pruebas_error++;

                printf(
                    "PRUEBA_AT32=FORMATO_DESCONOCIDO "
                    "TOTAL=%u\n",
                    pruebas_error
                );
            }
        }

        TickType_t ahora = xTaskGetTickCount();

        if (ahora - ultimo >=
            pdMS_TO_TICKS(1000))
        {
            ultimo = ahora;

            printf(
                "VIVO I2C=0x42 RX=%u "
                "BYTES=%u OK=%u ERROR=%u "
                "DESCARTADAS=%u "
                "SCL=%d SDA=%d\n",

                recibidas,
                bytes,
                pruebas_ok,
                pruebas_error,
                (unsigned)descartadas,

                gpio_get_level(PIN_SCL),
                gpio_get_level(PIN_SDA)
            );
        }
    }
}
