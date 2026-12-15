#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#include "wifi_privado.h"
#include "wifi_prueba.h"
#include "web_espectro.h"

#define CONECTAR_BIT BIT0

static EventGroupHandle_t eventos_wifi;

static int comprobar(
    esp_err_t resultado,
    const char *etapa
)
{
    if (resultado == ESP_OK)
        return 1;

    printf(
        "WIFI_PRUEBA_ERROR=%s CODIGO=%s\n",
        etapa,
        esp_err_to_name(resultado)
    );

    return 0;
}

static void evento_wifi(
    void *arg,
    esp_event_base_t base,
    int32_t id,
    void *datos
)
{
    (void)arg;

    if (base == WIFI_EVENT)
    {
        if (id == WIFI_EVENT_STA_START)
        {
            printf("WIFI_PRUEBA=STA_INICIADA\n");

            xEventGroupSetBits(
                eventos_wifi,
                CONECTAR_BIT
            );
        }

        else if (id == WIFI_EVENT_STA_CONNECTED)
        {
            printf(
                "WIFI_PRUEBA=ASOCIADO\n"
            );
        }

        else if (id == WIFI_EVENT_STA_DISCONNECTED)
        {
            wifi_event_sta_disconnected_t *e =
                datos;

            printf(
                "WIFI_PRUEBA=DESCONECTADO "
                "MOTIVO=%u\n",
                e ? (unsigned)e->reason : 0U
            );

            xEventGroupSetBits(
                eventos_wifi,
                CONECTAR_BIT
            );
        }
    }

    else if (base == IP_EVENT &&
             id == IP_EVENT_STA_GOT_IP)
    {
        ip_event_got_ip_t *e = datos;

        printf(
            "WIFI_PRUEBA=CONECTADO\n"
            "WIFI_PRUEBA_IP=" IPSTR "\n",
            IP2STR(&e->ip_info.ip)
        );
        web_espectro_iniciar();
    }
}

static int wifi_configurar(void)
{
    eventos_wifi = xEventGroupCreate();

    if (!eventos_wifi)
    {
        printf(
            "WIFI_PRUEBA_ERROR=EVENT_GROUP\n"
        );

        return 0;
    }

    /*
     * No borrar NVS si existe un error.
     * El analizador debe seguir trabajando.
     */

    if (!comprobar(
        nvs_flash_init(), "NVS"
    ))
        return 0;

    if (!comprobar(
        esp_netif_init(), "NETIF"
    ))
        return 0;

    if (!comprobar(
        esp_event_loop_create_default(),
        "EVENT_LOOP"
    ))
        return 0;

    if (!esp_netif_create_default_wifi_sta())
    {
        printf(
            "WIFI_PRUEBA_ERROR=STA_NETIF\n"
        );

        return 0;
    }

    wifi_init_config_t init =
        WIFI_INIT_CONFIG_DEFAULT();

    if (!comprobar(
        esp_wifi_init(&init), "INIT"
    ))
        return 0;

    /*
     * No guardar las credenciales
     * de esta prueba en NVS.
     */

    if (!comprobar(
        esp_wifi_set_storage(WIFI_STORAGE_RAM),
        "STORAGE_RAM"
    ))
        return 0;

    if (!comprobar(
        esp_event_handler_register(
            WIFI_EVENT,
            ESP_EVENT_ANY_ID,
            evento_wifi,
            NULL
        ),
        "EVENTO_WIFI"
    ))
        return 0;

    if (!comprobar(
        esp_event_handler_register(
            IP_EVENT,
            IP_EVENT_STA_GOT_IP,
            evento_wifi,
            NULL
        ),
        "EVENTO_IP"
    ))
        return 0;

    wifi_config_t config = {0};

    memcpy(
        config.sta.ssid,
        wifi_ssid,
        sizeof(wifi_ssid)
    );

    memcpy(
        config.sta.password,
        wifi_password,
        sizeof(wifi_password)
    );

    config.sta.threshold.authmode =
        WIFI_AUTH_WPA2_PSK;

    if (!comprobar(
        esp_wifi_set_mode(WIFI_MODE_STA),
        "MODO_STA"
    ))
        return 0;

    if (!comprobar(
        esp_wifi_set_config(
            WIFI_IF_STA,
            &config
        ),
        "CONFIG_STA"
    ))
        return 0;

    if (!comprobar(
        esp_wifi_start(),
        "START"
    ))
        return 0;

    /*
     * Primera medicion con ahorro
     * energetico desactivado.
     */

    if (!comprobar(
        esp_wifi_set_ps(WIFI_PS_NONE),
        "POWER_SAVE"
    ))
        return 0;

    printf("WIFI_POWER_SAVE=NO\n");
    printf("WIFI_PRUEBA=LISTO\n");

    return 1;
}

static void wifi_tarea(void *arg)
{
    (void)arg;

    if (!wifi_configurar())
    {
        printf(
            "WIFI_PRUEBA=NO_DISPONIBLE\n"
        );

        vTaskDelete(NULL);
        return;
    }

    unsigned intentos = 0;

    for (;;)
    {
        xEventGroupWaitBits(
            eventos_wifi,
            CONECTAR_BIT,
            pdTRUE,
            pdFALSE,
            portMAX_DELAY
        );

        if (intentos)
        {
            vTaskDelay(
                pdMS_TO_TICKS(5000)
            );
        }

        intentos++;

        printf(
            "WIFI_INTENTO_CONEXION=%u\n",
            intentos
        );

        if (!comprobar(
            esp_wifi_connect(),
            "CONNECT"
        ))
        {
            xEventGroupSetBits(
                eventos_wifi,
                CONECTAR_BIT
            );
        }
    }
}

void wifi_prueba_iniciar(void)
{
    if (xTaskCreate(
        wifi_tarea,
        "wifi_prueba",
        4096,
        NULL,
        3,
        NULL
    ) != pdPASS)
    {
        printf(
            "WIFI_PRUEBA_ERROR=CREAR_TAREA\n"
        );
    }
}
