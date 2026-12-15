#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_err.h"
#include "esp_timer.h"
#include "esp_http_server.h"

#include "web_espectro.h"
#include "rssi_conversion.h"
#include "config_rf.h"
#include "rf_metadatos.h"

#define WEB_PUNTOS 101U
#define WEB_BYTES 202U

typedef struct
{
    uint8_t raw[WEB_BYTES];
    uint16_t secuencia;
    uint16_t crc;
    uint32_t inicio_hz;
    uint32_t paso_hz;
    int64_t tiempo_us;
    bool valido;

} web_snapshot_t;

static web_snapshot_t ultimo;

static config_gestor_t gestor_rf;

static uint64_t gestor_ultimo_ms;

_Static_assert(
    WEB_PUNTOS == CFG_PUNTOS,
    "Numero de puntos incompatible"
);

static portMUX_TYPE bloqueo =
    portMUX_INITIALIZER_UNLOCKED;

static httpd_handle_t servidor = NULL;

/*
 * Obtener el tiempo fuera del bloqueo.
 */

static uint64_t web_config_ahora_ms(void)
{
    return (uint64_t)esp_timer_get_time()
        / 1000ULL;
}

/*
 * Llamar exclusivamente bajo bloqueo.
 * Evita invertir el tiempo logico cuando
 * dos tareas llegan en diferente orden.
 */

static uint64_t web_config_tiempo_bloqueado(
    uint64_t ahora
)
{
    if (ahora > gestor_ultimo_ms)
        gestor_ultimo_ms = ahora;

    return gestor_ultimo_ms;
}

int web_config_solicitar(
    uint8_t banda,
    uint32_t inicio,
    uint32_t final,
    uint32_t *id
)
{
    uint64_t ahora = web_config_ahora_ms();

    portENTER_CRITICAL(&bloqueo);

    int resultado = gestor_solicitar(
        &gestor_rf,
        banda,
        inicio,
        final,
        web_config_tiempo_bloqueado(ahora),
        id
    );

    portEXIT_CRITICAL(&bloqueo);

    return resultado;
}

int web_config_responder(
    const config_rf_t *consulta,
    config_rf_t *respuesta
)
{
    uint64_t ahora = web_config_ahora_ms();

    portENTER_CRITICAL(&bloqueo);

    int resultado = gestor_responder(
        &gestor_rf,
        consulta,
        web_config_tiempo_bloqueado(ahora),
        respuesta
    );

    portEXIT_CRITICAL(&bloqueo);

    return resultado;
}

int web_config_confirmar(
    const config_rf_t *respuesta
)
{
    uint64_t ahora = web_config_ahora_ms();

    portENTER_CRITICAL(&bloqueo);

    int resultado = gestor_confirmar(
        &gestor_rf,
        respuesta,
        web_config_tiempo_bloqueado(ahora)
    );

    portEXIT_CRITICAL(&bloqueo);

    return resultado;
}

config_gestor_t web_config_copiar(void)
{
    uint64_t ahora = web_config_ahora_ms();

    config_gestor_t copia;

    portENTER_CRITICAL(&bloqueo);

    gestor_tick(
        &gestor_rf,
        web_config_tiempo_bloqueado(ahora)
    );

    copia = gestor_rf;

    portEXIT_CRITICAL(&bloqueo);

    return copia;
}


/*
 * Publicar solo espectros completos
 * aceptados por el receptor I2C.
 */

void web_espectro_publicar(
    const uint8_t *raw,
    uint16_t secuencia,
    uint16_t crc,
    uint32_t inicio_hz,
    uint32_t paso_hz
)
{
    if (!raw ||
        !rf_metadatos_validar(
            inicio_hz, paso_hz, NULL, NULL))
    {
        return;
    }

    int64_t ahora = esp_timer_get_time();

    portENTER_CRITICAL(&bloqueo);

    if (!gestor_observar(
            &gestor_rf,
            inicio_hz,
            paso_hz,
            web_config_tiempo_bloqueado(
                (uint64_t)ahora / 1000ULL)))
    {
        portEXIT_CRITICAL(&bloqueo);
        return;
    }

    memcpy(ultimo.raw, raw, WEB_BYTES);

    ultimo.secuencia = secuencia;
    ultimo.crc = crc;
    ultimo.inicio_hz = inicio_hz;
    ultimo.paso_hz = paso_hz;
    ultimo.tiempo_us = ahora;
    ultimo.valido = true;

    portEXIT_CRITICAL(&bloqueo);
}

/*
 * Obtener copia coherente.
 * No mantener bloqueo durante conversion
 * RSSI ni durante comunicaciones HTTP.
 */

static web_snapshot_t web_copiar(void)
{
    web_snapshot_t copia;

    portENTER_CRITICAL(&bloqueo);

    memcpy(&copia, &ultimo, sizeof(copia));

    portEXIT_CRITICAL(&bloqueo);

    return copia;
}

/*
 * API de espectro completo.
 */

static esp_err_t api_espectro(
    httpd_req_t *req
)
{
    web_snapshot_t copia = web_copiar();

    httpd_resp_set_type(
        req, "application/json"
    );

    httpd_resp_set_hdr(
        req, "Cache-Control", "no-store"
    );

    if (!copia.valido)
    {
        httpd_resp_set_status(
            req, "503 Service Unavailable"
        );

        return httpd_resp_sendstr(
            req,
            "{\"valido\":false}"
        );
    }

    int dbm2[WEB_PUNTOS] = {0};
    int estados[WEB_PUNTOS];

    int pico = -1;

    for (unsigned i = 0;
         i < WEB_PUNTOS;
         i++)
    {
        uint16_t raw =
            (uint16_t)copia.raw[2U*i]
            |
            ((uint16_t)copia.raw[2U*i+1] << 8);

        estados[i] = rssi_convertir(
            raw, &dbm2[i]
        );

        if (estados[i] &&
            (pico < 0 || dbm2[i] > dbm2[pico]))
        {
            pico = (int)i;
        }
    }

    int64_t edad_ms =
        (esp_timer_get_time() -
         copia.tiempo_us) / 1000;

    char json[2304];
    size_t usados = 0;

#define A(...) do {                                      \
    int n = snprintf(                                   \
        json + usados,                                  \
        sizeof(json) - usados,                          \
        __VA_ARGS__                                     \
    );                                                  \
    if (n < 0 ||                                        \
        (size_t)n >= sizeof(json)-usados)                \
        return httpd_resp_send_err(                     \
            req, HTTPD_500_INTERNAL_SERVER_ERROR,       \
            "JSON_OVERFLOW"                             \
        );                                              \
    usados += (size_t)n;                                \
} while (0)

    A(
        "{\"valido\":true,"
        "\"firmware\":\"01H12D9\","
        "\"seq\":%u,"
        "\"crc\":\"%04X\","
        "\"inicio_hz\":%u,"
        "\"final_hz\":%u,"
        "\"paso_hz\":%u,"
        "\"puntos\":101,"
        "\"edad_ms\":%lld,"
        "\"actualizado\":%s,",

        (unsigned)copia.secuencia,
        (unsigned)copia.crc,
        (unsigned)copia.inicio_hz,
        (unsigned)(copia.inicio_hz +
            copia.paso_hz*(WEB_PUNTOS-1U)),
        (unsigned)copia.paso_hz,
        (long long)edad_ms,
        edad_ms <= 4000 ? "true" : "false"
    );

    if (pico >= 0)
    {
        A(
            "\"pico_hz\":%u,"
            "\"pico_dbm2\":%d,"
            "\"pico_estado\":%d,",

            (unsigned)(copia.inicio_hz +
                (uint32_t)pico*copia.paso_hz),
            dbm2[pico],
            estados[pico]
        );
    }
    else
    {
        A(
            "\"pico_hz\":null,"
            "\"pico_dbm2\":null,"
            "\"pico_estado\":0,"
        );
    }

    A("\"raw\":\"");

    for (unsigned i = 0;
         i < WEB_BYTES;
         i++)
    {
        A("%02X", (unsigned)copia.raw[i]);
    }

    A("\",\"dbm2\":[");

    for (unsigned i = 0;
         i < WEB_PUNTOS;
         i++)
    {
        if (i)
            A(",");

        if (estados[i])
            A("%d", dbm2[i]);
        else
            A("null");
    }

    A("],\"estado\":[");

    for (unsigned i = 0;
         i < WEB_PUNTOS;
         i++)
    {
        A("%s%d", i ? "," : "", estados[i]);
    }

    A("]}");

#undef A

    return httpd_resp_send(
        req, json, usados
    );
}

/*
 * Pagina inicial de diagnostico.
 * Sin bibliotecas ni servicios externos.
 */

static const char pagina[] =
"<!DOCTYPE html>\n"
"<html lang=\"es\">\n"
"<head>\n"
"<meta charset=\"utf-8\">\n"
"<meta name=\"viewport\"\n"
"      content=\"width=device-width,initial-scale=1\">\n"
"<title>ARIELO RF SPECTRUM WEB V2.0</title>\n"
"\n"
"<style>\n"
"*{box-sizing:border-box}\n"
"body{\n"
"    margin:0;\n"
"    background:#e9eef3;\n"
"    color:#101827;\n"
"    font:16px Arial,sans-serif;\n"
"}\n"
"main{\n"
"    max-width:1500px;\n"
"    margin:auto;\n"
"    padding:14px;\n"
"}\n"
"header{\n"
"    background:#fff;\n"
"    border:2px solid #263648;\n"
"    border-radius:10px;\n"
"    padding:16px;\n"
"}\n"
"h1{\n"
"    font-size:clamp(20px,3vw,30px);\n"
"    margin:0 0 8px;\n"
"}\n"
".panel{\n"
"    background:white;\n"
"    border:2px solid #263648;\n"
"    border-radius:10px;\n"
"    padding:12px;\n"
"    margin-top:12px;\n"
"}\n"
".estado{\n"
"    font-weight:bold;\n"
"    padding:8px;\n"
"    border:1px solid #263648;\n"
"    border-radius:6px;\n"
"    margin-top:10px;\n"
"}\n"
".datos{\n"
"    display:grid;\n"
"    grid-template-columns:repeat(auto-fit,minmax(125px,1fr));\n"
"    gap:10px;\n"
"}\n"
".tarjeta{\n"
"    padding:10px;\n"
"    background:#f0f3f6;\n"
"    border:1px solid #64748b;\n"
"    border-radius:6px;\n"
"}\n"
".tarjeta small{\n"
"    display:block;\n"
"    margin-bottom:8px;\n"
"}\n"
".valor{\n"
"    font-size:clamp(17px,2.4vw,25px);\n"
"    font-weight:bold;\n"
"    overflow-wrap:anywhere;\n"
"}\n"
"canvas{\n"
"    display:block;\n"
"    width:100%;\n"
"    height:clamp(280px,48vh,540px);\n"
"    background:white;\n"
"    touch-action:pan-y;\n"
"}\n"
".controles{\n"
"    display:flex;\n"
"    flex-wrap:wrap;\n"
"    gap:8px;\n"
"    margin:10px 0;\n"
"}\n"
"button{\n"
"    background:#fff;\n"
"    color:#111827;\n"
"    border:2px solid #263648;\n"
"    padding:10px 14px;\n"
"    font-size:15px;\n"
"    font-weight:bold;\n"
"    border-radius:6px;\n"
"    cursor:pointer;\n"
"}\n"
"button[aria-pressed=\"true\"]{\n"
"    background:#173453;\n"
"    color:white;\n"
"}\n"
".leyenda{\n"
"    font-size:14px;\n"
"    line-height:1.9;\n"
"}\n"
".instantanea{color:#164d91;font-weight:bold}\n"
".hold{color:#333;font-weight:bold}\n"
"footer{\n"
"    padding:15px 4px;\n"
"    font-size:13px;\n"
"}\n"
"#tituloConfig{\n"
"    font-size:19px;\n"
"    margin:0 0 14px;\n"
"}\n"
".cfg-grid{\n"
"    display:grid;\n"
"    grid-template-columns:repeat(auto-fit,minmax(170px,1fr));\n"
"    gap:12px;\n"
"}\n"
".cfg-grid label{\n"
"    display:block;\n"
"    font-weight:bold;\n"
"    font-size:14px;\n"
"}\n"
".cfg-grid input,.cfg-grid select{\n"
"    display:block;\n"
"    width:100%;\n"
"    margin-top:7px;\n"
"    border:2px solid #263648;\n"
"    border-radius:6px;\n"
"    background:#fff;\n"
"    color:#101827;\n"
"    padding:11px 9px;\n"
"    font:600 19px Arial,sans-serif;\n"
"}\n"
".cfg-info{\n"
"    margin-top:10px;\n"
"    font-size:14px;\n"
"    line-height:1.6;\n"
"    overflow-wrap:anywhere;\n"
"}\n"
".cfg-grid input:focus,.cfg-grid select:focus,\n"
"button:focus-visible{\n"
"    outline:3px solid #164d91;\n"
"    outline-offset:3px;\n"
"}\n"
"#cfgAplicar{\n"
"    background:#173453;\n"
"    color:white;\n"
"}\n"
"#cfgAplicar:disabled,\n"
"#cfgCompleto:disabled,\n"
".cfg-grid input:disabled,\n"
".cfg-grid select:disabled{\n"
"    background:#e2e8f0;\n"
"    color:#475569;\n"
"    cursor:not-allowed;\n"
"}\n"
"</style>\n"
"</head>\n"
"\n"
"<body>\n"
"<main>\n"
"\n"
"<header>\n"
"<h1>ARIELO RF SPECTRUM WEB V2.0</h1>\n"
"<strong>EA7JTP | 01H12D9 | VHF / UHF</strong>\n"
"<div id=\"conexion\" class=\"estado\" role=\"status\">\n"
"CONECTANDO...\n"
"</div>\n"
"</header>\n"
"\n"
"<section class=\"panel\" aria-labelledby=\"tituloConfig\">\n"
"<h2 id=\"tituloConfig\">CONFIGURACION RF</h2>\n"
"\n"
"<div class=\"cfg-grid\">\n"
"\n"
"<label for=\"cfgBanda\">\n"
"BANDA\n"
"<select id=\"cfgBanda\" disabled>\n"
"<option value=\"1\">UHF - 70 cm</option>\n"
"<option value=\"2\">VHF - 2 m</option>\n"
"</select>\n"
"</label>\n"
"\n"
"<label for=\"cfgInicio\">\n"
"INICIO MHz\n"
"<input id=\"cfgInicio\" type=\"text\"\n"
" inputmode=\"decimal\" maxlength=\"10\"\n"
" value=\"433.000000\" autocomplete=\"off\" disabled>\n"
"</label>\n"
"\n"
"<label for=\"cfgFinal\">\n"
"FINAL MHz\n"
"<input id=\"cfgFinal\" type=\"text\"\n"
" inputmode=\"decimal\" maxlength=\"10\"\n"
" value=\"438.000000\" autocomplete=\"off\" disabled>\n"
"</label>\n"
"\n"
"</div>\n"
"\n"
"<div id=\"cfgLimites\" class=\"cfg-info\">\n"
"Consultando limites del receptor...\n"
"</div>\n"
"\n"
"<div id=\"cfgCalculo\" class=\"cfg-info\">\n"
"ANCHO: --- | PASO: --- | PUNTOS: 101\n"
"</div>\n"
"\n"
"<div class=\"controles\">\n"
"<button id=\"cfgAplicar\" type=\"button\" disabled>\n"
"APLICAR\n"
"</button>\n"
"\n"
"<button id=\"cfgCompleto\" type=\"button\" disabled>\n"
"RANGO COMPLETO\n"
"</button>\n"
"</div>\n"
"\n"
"<div id=\"cfgEstado\" class=\"estado\" role=\"status\">\n"
"CONECTANDO CONFIGURACION...\n"
"</div>\n"
"\n"
"<div id=\"cfgAviso\" class=\"cfg-info\" role=\"status\"></div>\n"
"\n"
"<div class=\"cfg-info\">\n"
"La grafica representa exclusivamente el espectro recibido.\n"
"</div>\n"
"\n"
"</section>\n"
"\n"
"<section class=\"panel\">\n"
"<div class=\"estado\" id=\"bandaObservada\">SIN ESPECTRO OBSERVADO</div>\n"
"<div class=\"datos\" style=\"margin-top:10px\">\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>INICIO OBSERVADO</small>\n"
"<div class=\"valor\" id=\"rangoInicio\">---</div>\n"
"</div>\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>CENTRO</small>\n"
"<div class=\"valor\" id=\"rangoCentro\">---</div>\n"
"</div>\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>FINAL</small>\n"
"<div class=\"valor\" id=\"rangoFinal\">---</div>\n"
"</div>\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>ANCHO</small>\n"
"<div class=\"valor\" id=\"rangoSpan\">---</div>\n"
"</div>\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>PASO</small>\n"
"<div class=\"valor\" id=\"rangoPaso\">---</div>\n"
"</div>\n"
"\n"
"</div>\n"
"</section>\n"
"\n"
"<section class=\"panel\">\n"
"\n"
"<strong>ESPECTRO RF EN TIEMPO REAL</strong>\n"
"\n"
"<div class=\"controles\">\n"
"<button id=\"hold\" aria-pressed=\"false\">\n"
"MAX HOLD: OFF\n"
"</button>\n"
"\n"
"<button id=\"borrar\">BORRAR HOLD</button>\n"
"\n"
"<button id=\"auto\" aria-pressed=\"true\">\n"
"MARCADOR AUTO\n"
"</button>\n"
"</div>\n"
"\n"
"<canvas id=\"grafica\"\n"
" aria-label=\"Espectro de radiofrecuencia VHF o UHF\">\n"
"</canvas>\n"
"\n"
"<div class=\"leyenda\">\n"
"<span class=\"instantanea\">&#9473;&#9473; RF ACTUAL</span>\n"
"&nbsp; | &nbsp;\n"
"<span class=\"hold\">- - - MAX HOLD NORMAL</span>\n"
"<br>\n"
"&#9650; SATURACION &nbsp; | &nbsp;\n"
"&#9633; ADC LIMITE &nbsp; | &nbsp;\n"
"Hueco: lectura invalida\n"
"</div>\n"
"\n"
"</section>\n"
"\n"
"<section class=\"panel\">\n"
"<div class=\"datos\">\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>PICO MAXIMO</small>\n"
"<div class=\"valor\" id=\"pico\">---</div>\n"
"<div id=\"picoHz\">---</div>\n"
"<div id=\"picoEstado\">---</div>\n"
"</div>\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>MARCADOR</small>\n"
"<div class=\"valor\" id=\"marcaDbm\">---</div>\n"
"<div id=\"marcaHz\">---</div>\n"
"<div id=\"marcaEstado\">---</div>\n"
"</div>\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>COMUNICACION</small>\n"
"Secuencia: <b id=\"seq\">---</b><br>\n"
"CRC16: <b id=\"crc\">---</b><br>\n"
"Puntos: <b id=\"puntos\">---</b><br>\n"
"Edad: <b id=\"edad\">---</b>\n"
"</div>\n"
"\n"
"<div class=\"tarjeta\">\n"
"<small>MUESTRAS RF</small>\n"
"Normales: <b id=\"normales\">---</b><br>\n"
"Invalidas: <b id=\"invalidas\">---</b><br>\n"
"SAT: <b id=\"sat\">---</b><br>\n"
"LIM: <b id=\"lim\">---</b>\n"
"</div>\n"
"\n"
"</div>\n"
"</section>\n"
"\n"
"<footer>\n"
"ARIELO RF SPECTRUM WEB V2.0 - EA7JTP<br>\n"
"AT32 + ADF7021 + ESP32<br>\n"
"RSSI nominal. Instrumento no calibrado.\n"
"</footer>\n"
"\n"
"</main>\n"
"\n"
"<script>\n"
"\"use strict\";\n"
"\n"
"const el=id=>document.getElementById(id);\n"
"const canvas=el(\"grafica\");\n"
"const ctx=canvas.getContext(\"2d\");\n"
"\n"
"const N=101;\n"
"let INICIO=433000000;\n"
"let PASO=50000;\n"
"let bandaGrafica=0;\n"
"const MIN=-100;\n"
"const MAX=-45;\n"
"\n"
"const estados=[\n"
"    \"SIN DATOS\",\n"
"    \"NORMAL\",\n"
"    \"SATURACION\",\n"
"    \"ADC LIMITE\"\n"
"];\n"
"\n"
"let datos=null;\n"
"let maxHold=Array(N).fill(null);\n"
"let holdActivo=false;\n"
"let automatico=true;\n"
"let marcador=50;\n"
"\n"
"let ultimaSeq=null;\n"
"let ultimoCrc=null;\n"
"let fresco=false;\n"
"\n"
"let W=0,H=0;\n"
"let L=0,R=0,T=0,B=0;\n"
"\n"
"function x(i){\n"
"    return L+(R-L)*i/(N-1);\n"
"}\n"
"\n"
"function y(dbm){\n"
"    const v=Math.max(MIN,Math.min(MAX,dbm));\n"
"    return B-(B-T)*(v-MIN)/(MAX-MIN);\n"
"}\n"
"\n"
"function mhz(hz){\n"
"    return (hz/1e6).toFixed(6)\n"
"        .replace(/0+$/,\"\")\n"
"        .replace(/[.]$/,\"\");\n"
"}\n"
"\n"
"function frecuencia(i){\n"
"    return mhz(INICIO+i*PASO)+\" MHz\";\n"
"}\n"
"\n"
"function bandaDeRango(inicio,final){\n"
"    if(inicio>=433000000&&final<=438000000)\n"
"        return 1;\n"
"    if(inicio>=144000000&&final<=146000000)\n"
"        return 2;\n"
"    return 0;\n"
"}\n"
"\n"
"function rangoValido(inicio,final,paso){\n"
"    return Number.isInteger(inicio)&&\n"
"           Number.isInteger(final)&&\n"
"           Number.isInteger(paso)&&\n"
"           paso>=5000&&\n"
"           final===inicio+paso*(N-1)&&\n"
"           bandaDeRango(inicio,final)!==0;\n"
"}\n"
"\n"
"function mostrarRango(){\n"
"    const final=INICIO+PASO*(N-1);\n"
"\n"
"    el(\"rangoInicio\").textContent=mhz(INICIO)+\" MHz\";\n"
"    el(\"rangoCentro\").textContent=\n"
"        mhz((INICIO+final)/2)+\" MHz\";\n"
"    el(\"rangoFinal\").textContent=mhz(final)+\" MHz\";\n"
"    el(\"rangoSpan\").textContent=\n"
"        mhz(final-INICIO)+\" MHz\";\n"
"    el(\"rangoPaso\").textContent=\n"
"        String(PASO/1000)+\" kHz\";\n"
"\n"
"    const banda=bandaGrafica===1?\"UHF\":\"VHF\";\n"
"\n"
"    el(\"bandaObservada\").textContent=\n"
"        \"BANDA OBSERVADA: \"+banda;\n"
"\n"
"    canvas.setAttribute(\n"
"        \"aria-label\",\n"
"        \"Espectro \"+banda+\" de \"+\n"
"        mhz(INICIO)+\" a \"+mhz(final)+\" MHz\"\n"
"    );\n"
"}\n"
"\n"
"function traza(valores,color,discontinua){\n"
"\n"
"    ctx.strokeStyle=color;\n"
"    ctx.lineWidth=discontinua?1.6:2;\n"
"    ctx.setLineDash(discontinua?[7,5]:[]);\n"
"\n"
"    ctx.beginPath();\n"
"\n"
"    let anterior=false;\n"
"\n"
"    for(let i=0;i<N;i++){\n"
"\n"
"        if(valores[i]===null){\n"
"            anterior=false;\n"
"            continue;\n"
"        }\n"
"\n"
"        const px=x(i);\n"
"        const py=y(valores[i]/2);\n"
"\n"
"        if(anterior)ctx.lineTo(px,py);\n"
"        else ctx.moveTo(px,py);\n"
"\n"
"        anterior=true;\n"
"    }\n"
"\n"
"    ctx.stroke();\n"
"    ctx.setLineDash([]);\n"
"}\n"
"\n"
"function simbolo(px,py,estado){\n"
"\n"
"    ctx.strokeStyle=\"#111827\";\n"
"    ctx.fillStyle=\"#111827\";\n"
"    ctx.lineWidth=1.5;\n"
"\n"
"    if(estado===2){\n"
"\n"
"        ctx.beginPath();\n"
"        ctx.moveTo(px,py-6);\n"
"        ctx.lineTo(px-5,py+4);\n"
"        ctx.lineTo(px+5,py+4);\n"
"        ctx.closePath();\n"
"        ctx.fill();\n"
"\n"
"    }else if(estado===3){\n"
"\n"
"        ctx.strokeRect(px-3,py-3,6,6);\n"
"    }\n"
"}\n"
"\n"
"function dibujar(){\n"
"\n"
"    W=canvas.clientWidth;\n"
"    H=canvas.clientHeight;\n"
"\n"
"    if(W<100||H<100)return;\n"
"\n"
"    const dpr=window.devicePixelRatio||1;\n"
"\n"
"    const aw=Math.round(W*dpr);\n"
"    const ah=Math.round(H*dpr);\n"
"\n"
"    if(canvas.width!==aw||canvas.height!==ah){\n"
"        canvas.width=aw;\n"
"        canvas.height=ah;\n"
"    }\n"
"\n"
"    ctx.setTransform(dpr,0,0,dpr,0,0);\n"
"    ctx.clearRect(0,0,W,H);\n"
"\n"
"    L=52;\n"
"    R=W-15;\n"
"    T=22;\n"
"    B=H-35;\n"
"\n"
"    ctx.font=\"12px Arial\";\n"
"    ctx.lineWidth=1;\n"
"    ctx.textAlign=\"right\";\n"
"    ctx.textBaseline=\"middle\";\n"
"\n"
"    for(let v=MIN;v<=MAX;v+=5){\n"
"\n"
"        const py=y(v);\n"
"\n"
"        ctx.strokeStyle=\"#d1d5db\";\n"
"        ctx.beginPath();\n"
"        ctx.moveTo(L,py);\n"
"        ctx.lineTo(R,py);\n"
"        ctx.stroke();\n"
"\n"
"        ctx.fillStyle=\"#111827\";\n"
"        ctx.fillText(v,L-7,py);\n"
"    }\n"
"\n"
"    const divisiones=W<520?2:W<1000?5:10;\n"
"\n"
"    ctx.textAlign=\"center\";\n"
"\n"
"    for(let i=0;i<=divisiones;i++){\n"
"\n"
"        const indice=i*(N-1)/divisiones;\n"
"        const px=x(indice);\n"
"\n"
"        ctx.strokeStyle=\"#d1d5db\";\n"
"        ctx.beginPath();\n"
"        ctx.moveTo(px,T);\n"
"        ctx.lineTo(px,B);\n"
"        ctx.stroke();\n"
"\n"
"        ctx.fillStyle=\"#111827\";\n"
"\n"
"        if(i===0)ctx.textAlign=\"left\";\n"
"        else if(i===divisiones)ctx.textAlign=\"right\";\n"
"        else ctx.textAlign=\"center\";\n"
"\n"
"        ctx.fillText(\n"
"            bandaGrafica?mhz(INICIO+indice*PASO):\"\",\n"
"            px,B+18\n"
"        );\n"
"    }\n"
"\n"
"    ctx.fillStyle=\"#111827\";\n"
"    ctx.textAlign=\"left\";\n"
"    ctx.fillText(\"dBm\",5,8);\n"
"\n"
"    ctx.textAlign=\"right\";\n"
"    ctx.fillText(\"MHz\",R,8);\n"
"\n"
"    ctx.strokeStyle=\"#263648\";\n"
"    ctx.strokeRect(L,T,R-L,B-T);\n"
"\n"
"    if(!datos||!fresco){\n"
"\n"
"        ctx.font=\"bold 17px Arial\";\n"
"        ctx.textAlign=\"center\";\n"
"        ctx.fillText(\n"
"            datos?\"DATOS NO ACTUALIZADOS\":\"ESPERANDO ESPECTRO\",\n"
"            (L+R)/2,(T+B)/2\n"
"        );\n"
"        return;\n"
"    }\n"
"\n"
"    ctx.save();\n"
"\n"
"    ctx.beginPath();\n"
"    ctx.rect(L,T,R-L,B-T);\n"
"    ctx.clip();\n"
"\n"
"    if(holdActivo){\n"
"        traza(maxHold,\"#333333\",true);\n"
"    }\n"
"\n"
"    traza(datos.dbm2,\"#164d91\",false);\n"
"\n"
"    for(let i=0;i<N;i++){\n"
"\n"
"        const v=datos.dbm2[i];\n"
"\n"
"        if(v===null)continue;\n"
"\n"
"        const px=x(i);\n"
"        const py=y(v/2);\n"
"\n"
"        ctx.fillStyle=\"#164d91\";\n"
"        ctx.fillRect(px-1,py-1,2,2);\n"
"\n"
"        simbolo(px,py,datos.estado[i]);\n"
"\n"
"        // Indicar muestras fuera de la escala visible.\n"
"        if(v/2<MIN||v/2>MAX){\n"
"\n"
"            const direccion=v/2<MIN?-1:1;\n"
"\n"
"            ctx.strokeStyle=\"#111827\";\n"
"            ctx.beginPath();\n"
"            ctx.moveTo(px,py);\n"
"            ctx.lineTo(px-3,py+direccion*6);\n"
"            ctx.moveTo(px,py);\n"
"            ctx.lineTo(px+3,py+direccion*6);\n"
"            ctx.stroke();\n"
"        }\n"
"    }\n"
"\n"
"    if(marcador>=0){\n"
"\n"
"        const px=x(marcador);\n"
"\n"
"        ctx.strokeStyle=\"#111827\";\n"
"        ctx.setLineDash([3,3]);\n"
"        ctx.beginPath();\n"
"        ctx.moveTo(px,T);\n"
"        ctx.lineTo(px,B);\n"
"        ctx.stroke();\n"
"        ctx.setLineDash([]);\n"
"\n"
"        const v=datos.dbm2[marcador];\n"
"\n"
"        if(v!==null){\n"
"\n"
"            ctx.lineWidth=2;\n"
"            ctx.beginPath();\n"
"            ctx.arc(px,y(v/2),5,0,Math.PI*2);\n"
"            ctx.stroke();\n"
"        }\n"
"    }\n"
"\n"
"    ctx.restore();\n"
"}\n"
"\n"
"function actualizarMarcador(){\n"
"\n"
"    if(!datos||!fresco||marcador<0){\n"
"\n"
"        el(\"marcaHz\").textContent=\"---\";\n"
"        el(\"marcaDbm\").textContent=\"---\";\n"
"        el(\"marcaEstado\").textContent=\"---\";\n"
"        return;\n"
"    }\n"
"\n"
"    const v=datos.dbm2[marcador];\n"
"\n"
"    el(\"marcaHz\").textContent=frecuencia(marcador);\n"
"\n"
"    el(\"marcaDbm\").textContent=v===null?\n"
"        \"SIN DATOS\":(v/2).toFixed(1)+\" dBm\";\n"
"\n"
"    el(\"marcaEstado\").textContent=\n"
"        estados[datos.estado[marcador]];\n"
"\n"
"    el(\"auto\").setAttribute(\n"
"        \"aria-pressed\",String(automatico)\n"
"    );\n"
"\n"
"    el(\"auto\").textContent=automatico?\n"
"        \"MARCADOR AUTO\":\"ACTIVAR AUTO\";\n"
"}\n"
"\n"
"function seleccionar(e){\n"
"\n"
"    if(!datos||!fresco||R<=L)return;\n"
"\n"
"    const rect=canvas.getBoundingClientRect();\n"
"\n"
"    marcador=Math.round(\n"
"        (e.clientX-rect.left-L)/(R-L)*(N-1)\n"
"    );\n"
"\n"
"    marcador=Math.max(0,Math.min(N-1,marcador));\n"
"\n"
"    automatico=false;\n"
"\n"
"    actualizarMarcador();\n"
"    dibujar();\n"
"}\n"
"\n"
"canvas.addEventListener(\"pointerdown\",seleccionar);\n"
"\n"
"canvas.addEventListener(\"pointermove\",e=>{\n"
"    if(e.buttons===1&&e.pointerType===\"mouse\"){\n"
"        seleccionar(e);\n"
"    }\n"
"});\n"
"\n"
"function marcadorAuto(){\n"
"\n"
"    if(!datos)return;\n"
"\n"
"    marcador=datos.pico_hz===null?\n"
"        -1:Math.round((datos.pico_hz-INICIO)/PASO);\n"
"}\n"
"\n"
"el(\"auto\").onclick=()=>{\n"
"\n"
"    automatico=true;\n"
"    marcadorAuto();\n"
"    actualizarMarcador();\n"
"    dibujar();\n"
"};\n"
"\n"
"function acumularHold(){\n"
"\n"
"    if(!datos||!fresco)return;\n"
"\n"
"    for(let i=0;i<N;i++){\n"
"\n"
"        // No almacenar valores SAT o LIM como\n"
"        // mediciones exactas de MAX HOLD.\n"
"\n"
"        if(datos.estado[i]!==1)continue;\n"
"\n"
"        const v=datos.dbm2[i];\n"
"\n"
"        if(maxHold[i]===null||v>maxHold[i]){\n"
"            maxHold[i]=v;\n"
"        }\n"
"    }\n"
"}\n"
"\n"
"el(\"hold\").onclick=()=>{\n"
"\n"
"    holdActivo=!holdActivo;\n"
"\n"
"    maxHold.fill(null);\n"
"\n"
"    if(holdActivo)acumularHold();\n"
"\n"
"    el(\"hold\").textContent=\n"
"        \"MAX HOLD: \"+(holdActivo?\"ON\":\"OFF\");\n"
"\n"
"    el(\"hold\").setAttribute(\n"
"        \"aria-pressed\",String(holdActivo)\n"
"    );\n"
"\n"
"    dibujar();\n"
"};\n"
"\n"
"el(\"borrar\").onclick=()=>{\n"
"    maxHold.fill(null);\n"
"    dibujar();\n"
"};\n"
"\n"
"function limpiarDatos(){\n"
"\n"
"    for(const id of [\n"
"        \"pico\",\"picoHz\",\"picoEstado\",\n"
"        \"seq\",\"crc\",\"puntos\",\"edad\",\n"
"        \"normales\",\"invalidas\",\"sat\",\"lim\"\n"
"    ]){\n"
"        el(id).textContent=\"---\";\n"
"    }\n"
"\n"
"    actualizarMarcador();\n"
"}\n"
"\n"
"function procesarEspectro(d){\n"
"    if(\n"
"        d.valido!==true||\n"
"        d.firmware!==\"01H12D9\"||\n"
"        d.puntos!==N||\n"
"        !rangoValido(\n"
"            d.inicio_hz,\n"
"            d.final_hz,\n"
"            d.paso_hz\n"
"        )||\n"
"        !Array.isArray(d.dbm2)||\n"
"        !Array.isArray(d.estado)||\n"
"        d.dbm2.length!==N||\n"
"        d.estado.length!==N||\n"
"        !Number.isInteger(d.seq)||\n"
"        d.seq<0||d.seq>65535||\n"
"        !Number.isInteger(d.edad_ms)||\n"
"        d.edad_ms<0||\n"
"        typeof d.actualizado!==\"boolean\"||\n"
"        typeof d.crc!==\"string\"||\n"
"        !/^[0-9A-Fa-f]{4}$/.test(d.crc)\n"
"    ){\n"
"        throw Error(\"FORMATO\");\n"
"    }\n"
"\n"
"    for(let i=0;i<N;i++){\n"
"\n"
"        const e=d.estado[i];\n"
"        const v=d.dbm2[i];\n"
"\n"
"        if(\n"
"            !Number.isInteger(e)||\n"
"            e<0||e>3||\n"
"            (e===0&&v!==null)||\n"
"            (e!==0&&!Number.isInteger(v))\n"
"        ){\n"
"            throw Error(\"MUESTRA\");\n"
"        }\n"
"    }\n"
"\n"
"    const indicePico=\n"
"        d.pico_hz===null?-1:\n"
"        (d.pico_hz-d.inicio_hz)/d.paso_hz;\n"
"\n"
"    if(d.pico_hz===null){\n"
"        if(d.pico_dbm2!==null||\n"
"           d.estado.some(e=>e!==0)){\n"
"            throw Error(\"PICO\");\n"
"        }\n"
"    }else{\n"
"        if(!Number.isInteger(indicePico)||\n"
"           indicePico<0||indicePico>=N||\n"
"           d.estado[indicePico]===0||\n"
"           d.pico_estado!==d.estado[indicePico]||\n"
"           d.pico_dbm2!==d.dbm2[indicePico]||\n"
"           d.dbm2.some(v=>\n"
"               v!==null&&v>d.pico_dbm2)){\n"
"            throw Error(\"PICO\");\n"
"        }\n"
"    }\n"
"\n"
"    fresco=d.actualizado===true&&\n"
"           d.edad_ms>=0&&d.edad_ms<=4000;\n"
"\n"
"    if(!fresco){\n"
"\n"
"        el(\"conexion\").textContent=\"DATOS ANTIGUOS\";\n"
"\n"
"        el(\"bandaObservada\").textContent=\n"
"            bandaGrafica?\n"
"            \"ULTIMA BANDA OBSERVADA: \"+\n"
"                (bandaGrafica===1?\"UHF\":\"VHF\")+\n"
"                \" | DATOS ANTIGUOS\":\n"
"            \"SIN ESPECTRO ACTUALIZADO\";\n"
"\n"
"        limpiarDatos();\n"
"        return;\n"
"    }\n"
"\n"
"    const banda=bandaDeRango(\n"
"        d.inicio_hz,d.final_hz\n"
"    );\n"
"\n"
"    const cambio=\n"
"        banda!==bandaGrafica||\n"
"        d.inicio_hz!==INICIO||\n"
"        d.paso_hz!==PASO;\n"
"\n"
"    if(cambio){\n"
"        INICIO=d.inicio_hz;\n"
"        PASO=d.paso_hz;\n"
"        bandaGrafica=banda;\n"
"\n"
"        maxHold.fill(null);\n"
"\n"
"        ultimaSeq=null;\n"
"        ultimoCrc=null;\n"
"\n"
"        marcador=automatico?-1:50;\n"
"    }\n"
"\n"
"    datos=d;\n"
"    mostrarRango();\n"
"\n"
"    const nuevo=d.seq!==ultimaSeq||\n"
"                d.crc!==ultimoCrc;\n"
"\n"
"    if(nuevo){\n"
"\n"
"        if(ultimaSeq!==null){\n"
"\n"
"            const avance=(d.seq-ultimaSeq+65536)%65536;\n"
"\n"
"            // Posible reinicio o discontinuidad grande.\n"
"            if(avance===0||avance>100){\n"
"                maxHold.fill(null);\n"
"            }\n"
"        }\n"
"\n"
"        ultimaSeq=d.seq;\n"
"        ultimoCrc=d.crc;\n"
"\n"
"        if(holdActivo)acumularHold();\n"
"    }\n"
"\n"
"    if(automatico)marcadorAuto();\n"
"\n"
"    el(\"conexion\").textContent=\"EN LINEA\";\n"
"\n"
"    el(\"seq\").textContent=d.seq;\n"
"    el(\"crc\").textContent=d.crc;\n"
"    el(\"puntos\").textContent=N;\n"
"    el(\"edad\").textContent=d.edad_ms+\" ms\";\n"
"\n"
"    el(\"pico\").textContent=d.pico_dbm2===null?\n"
"        \"SIN DATOS\":(d.pico_dbm2/2).toFixed(1)+\" dBm\";\n"
"\n"
"    el(\"picoHz\").textContent=d.pico_hz===null?\n"
"        \"---\":mhz(d.pico_hz)+\" MHz\";\n"
"\n"
"    el(\"picoEstado\").textContent=\n"
"        estados[d.pico_estado]||\"SIN DATOS\";\n"
"\n"
"    const cuenta=[0,0,0,0];\n"
"\n"
"    for(const e of d.estado)cuenta[e]++;\n"
"\n"
"    el(\"invalidas\").textContent=cuenta[0];\n"
"    el(\"normales\").textContent=cuenta[1];\n"
"    el(\"sat\").textContent=cuenta[2];\n"
"    el(\"lim\").textContent=cuenta[3];\n"
"\n"
"    actualizarMarcador();\n"
"}\n"
"\n"
"/*\n"
" * Configuracion RF independiente de la\n"
" * escala espectral realmente observada.\n"
" */\n"
"\n"
"let cfgServidor=null;\n"
"let cfgEnviando=false;\n"
"let cfgConsultando=false;\n"
"let cfgInicializada=false;\n"
"let cfgGeneracion=0;\n"
"\n"
"/*\n"
" * Conversion exacta MHz -> Hz.\n"
" * Sin multiplicaciones en coma flotante.\n"
" * Admitir punto o coma decimal.\n"
" */\n"
"\n"
"function cfgLeerHz(texto){\n"
"    const m=/^([0-9]{3})(?:[.,]([0-9]{1,6}))?$/\n"
"        .exec(String(texto).trim());\n"
"\n"
"    if(!m)return null;\n"
"\n"
"    return Number(m[1])*1000000+\n"
"        Number((m[2]||\"\").padEnd(6,\"0\"));\n"
"}\n"
"\n"
"function cfgTextoMHz(hz){\n"
"    return (hz/1000000).toFixed(6);\n"
"}\n"
"\n"
"function cfgLimitesBanda(banda){\n"
"    if(banda===1)return [433000000,438000000];\n"
"    if(banda===2)return [144000000,146000000];\n"
"    return null;\n"
"}\n"
"\n"
"function cfgPlanEditable(){\n"
"    const banda=Number(el(\"cfgBanda\").value);\n"
"\n"
"    const inicio=cfgLeerHz(el(\"cfgInicio\").value);\n"
"    const final=cfgLeerHz(el(\"cfgFinal\").value);\n"
"\n"
"    const limites=cfgLimitesBanda(banda);\n"
"\n"
"    if(!limites||inicio===null||final===null)\n"
"        return null;\n"
"\n"
"    if(inicio<limites[0]||final>limites[1])\n"
"        return null;\n"
"\n"
"    const ancho=final-inicio;\n"
"\n"
"    if(ancho<500000||ancho%100!==0)\n"
"        return null;\n"
"\n"
"    const paso=ancho/100;\n"
"\n"
"    if(!rangoValido(inicio,final,paso))\n"
"        return null;\n"
"\n"
"    if(bandaDeRango(inicio,final)!==banda)\n"
"        return null;\n"
"\n"
"    return {banda,inicio,final,ancho,paso};\n"
"}\n"
"\n"
"function cfgPonerCompleto(){\n"
"    const limites=cfgLimitesBanda(\n"
"        Number(el(\"cfgBanda\").value)\n"
"    );\n"
"\n"
"    if(!limites)return;\n"
"\n"
"    el(\"cfgInicio\").value=cfgTextoMHz(limites[0]);\n"
"    el(\"cfgFinal\").value=cfgTextoMHz(limites[1]);\n"
"}\n"
"\n"
"function cfgBloqueado(){\n"
"    return cfgEnviando||\n"
"           !cfgServidor||\n"
"           cfgServidor.ocupado;\n"
"}\n"
"\n"
"function cfgRefrescarEdicion(){\n"
"    const bloqueado=cfgBloqueado();\n"
"\n"
"    const banda=Number(el(\"cfgBanda\").value);\n"
"    const limites=cfgLimitesBanda(banda);\n"
"    const plan=cfgPlanEditable();\n"
"\n"
"    el(\"cfgBanda\").disabled=bloqueado;\n"
"    el(\"cfgInicio\").disabled=bloqueado;\n"
"    el(\"cfgFinal\").disabled=bloqueado;\n"
"    el(\"cfgCompleto\").disabled=bloqueado;\n"
"\n"
"    el(\"cfgAplicar\").disabled=\n"
"        bloqueado||!plan;\n"
"\n"
"    el(\"cfgLimites\").textContent=limites?\n"
"        \"LIMITES: \"+mhz(limites[0])+\n"
"        \" - \"+mhz(limites[1])+\n"
"        \" MHz | ANCHO MINIMO: 500 kHz\":\n"
"        \"BANDA NO VALIDA\";\n"
"\n"
"    el(\"cfgCalculo\").textContent=plan?\n"
"        \"ANCHO: \"+mhz(plan.ancho)+\n"
"        \" MHz | PASO: \"+String(plan.paso/1000)+\n"
"        \" kHz | PUNTOS: 101\":\n"
"        \"RANGO INVALIDO: revise frecuencias, ancho y paso.\";\n"
"}\n"
"\n"
"function cfgEstadoValido(g){\n"
"    if(!g||typeof g!==\"object\")return false;\n"
"\n"
"    const estadosValidos=[\n"
"        \"SIN_ORDEN\",\"PENDIENTE\",\"CONFIRMADA\",\n"
"        \"ACTIVA\",\"RECHAZADA\",\"SIN_CONFIRMACION\"\n"
"    ];\n"
"\n"
"    if(!estadosValidos.includes(g.estado)||\n"
"       typeof g.ocupado!==\"boolean\"||\n"
"       typeof g.confirmada_at32!==\"boolean\"||\n"
"       typeof g.espectro_valido!==\"boolean\"||\n"
"       typeof g.actualizado!==\"boolean\"||\n"
"       typeof g.rango_coincide!==\"boolean\"||\n"
"       !Number.isInteger(g.id)||\n"
"       g.id<0||g.id>4294967295||\n"
"       g.vhf_habilitada!==true||\n"
"       g.puntos!==101||\n"
"       g.span_minimo_hz!==500000||\n"
"       g.uhf_minimo_hz!==433000000||\n"
"       g.uhf_maximo_hz!==438000000||\n"
"       g.vhf_minimo_hz!==144000000||\n"
"       g.vhf_maximo_hz!==146000000)\n"
"        return false;\n"
"\n"
"    if(g.ocupado!==\n"
"       (g.estado===\"PENDIENTE\"||\n"
"        g.estado===\"CONFIRMADA\"))\n"
"        return false;\n"
"\n"
"    if(g.espectro_valido){\n"
"        if(!rangoValido(\n"
"            g.activo_inicio_hz,\n"
"            g.activo_final_hz,\n"
"            g.activo_paso_hz\n"
"        ))return false;\n"
"\n"
"        if(bandaDeRango(\n"
"            g.activo_inicio_hz,\n"
"            g.activo_final_hz\n"
"        )!==g.activo_banda)\n"
"            return false;\n"
"    }else{\n"
"        if(g.activo_banda!==0||g.actualizado)\n"
"            return false;\n"
"    }\n"
"\n"
"    return true;\n"
"}\n"
"\n"
"function cfgMostrarEstado(g){\n"
"    let texto=\"ESTADO DE LA ORDEN: \";\n"
"\n"
"    switch(g.estado){\n"
"        case \"SIN_ORDEN\":\n"
"            texto+=\"SIN ORDEN\";\n"
"            break;\n"
"\n"
"        case \"PENDIENTE\":\n"
"            texto+=\"PENDIENTE DE AT32\";\n"
"            break;\n"
"\n"
"        case \"CONFIRMADA\":\n"
"            texto+=\"CONFIRMADA | ESPERANDO ESPECTRO\";\n"
"            break;\n"
"\n"
"        case \"ACTIVA\":\n"
"            texto+=\"RANGO SOLICITADO OBSERVADO\";\n"
"\n"
"            if(!g.confirmada_at32)\n"
"                texto+=\" | SIN ACK\";\n"
"\n"
"            if(!g.rango_coincide)\n"
"                texto+=\" | RANGO ACTUAL DIFERENTE\";\n"
"            else if(!g.actualizado)\n"
"                texto+=\" | DATOS ANTIGUOS\";\n"
"            break;\n"
"\n"
"        case \"RECHAZADA\":\n"
"            texto+=\"RECHAZADA POR AT32\";\n"
"            break;\n"
"\n"
"        case \"SIN_CONFIRMACION\":\n"
"            texto+=\"PLAZO AGOTADO\";\n"
"\n"
"            if(g.rango_coincide&&g.actualizado)\n"
"                texto+=\" | RANGO SOLICITADO OBSERVADO\";\n"
"            break;\n"
"    }\n"
"\n"
"    if(g.id)texto+=\" | ID \"+g.id;\n"
"\n"
"    el(\"cfgEstado\").textContent=texto;\n"
"}\n"
"\n"
"/*\n"
" * Adoptar la configuracion observada\n"
" * solamente en la primera lectura.\n"
" * Nunca sobrescribir una edicion posterior.\n"
" */\n"
"\n"
"function cfgAdoptarEstado(g){\n"
"    if(!cfgEstadoValido(g))\n"
"        throw Error(\"CONFIG_INVALIDA\");\n"
"\n"
"    cfgServidor=g;\n"
"\n"
"    if(!cfgInicializada){\n"
"        if(g.espectro_valido&&g.actualizado){\n"
"            el(\"cfgBanda\").value=String(g.activo_banda);\n"
"            el(\"cfgInicio\").value=\n"
"                cfgTextoMHz(g.activo_inicio_hz);\n"
"            el(\"cfgFinal\").value=\n"
"                cfgTextoMHz(g.activo_final_hz);\n"
"        }\n"
"\n"
"        cfgInicializada=true;\n"
"    }\n"
"\n"
"    cfgMostrarEstado(g);\n"
"    cfgRefrescarEdicion();\n"
"}\n"
"\n"
"async function cfgConsultar(){\n"
"    if(cfgEnviando||cfgConsultando)return;\n"
"\n"
"    cfgConsultando=true;\n"
"\n"
"    const generacion=cfgGeneracion;\n"
"    const controlador=new AbortController();\n"
"\n"
"    const temporizador=setTimeout(\n"
"        ()=>controlador.abort(),3000\n"
"    );\n"
"\n"
"    try{\n"
"        const r=await fetch(\"/api/configuracion\",{\n"
"            cache:\"no-store\",\n"
"            signal:controlador.signal\n"
"        });\n"
"\n"
"        if(!r.ok)throw Error(\"HTTP_CONFIG\");\n"
"\n"
"        const g=await r.json();\n"
"\n"
"        if(generacion===cfgGeneracion&&!cfgEnviando)\n"
"            cfgAdoptarEstado(g);\n"
"\n"
"    }catch(e){\n"
"        if(generacion===cfgGeneracion&&!cfgEnviando){\n"
"            cfgServidor=null;\n"
"\n"
"            el(\"cfgEstado\").textContent=\n"
"                \"CONFIGURACION SIN COMUNICACION\";\n"
"\n"
"            cfgRefrescarEdicion();\n"
"        }\n"
"    }finally{\n"
"        clearTimeout(temporizador);\n"
"        cfgConsultando=false;\n"
"    }\n"
"}\n"
"\n"
"async function cfgEnviar(){\n"
"    if(cfgBloqueado())return;\n"
"\n"
"    const plan=cfgPlanEditable();\n"
"\n"
"    if(!plan)return;\n"
"\n"
"    cfgEnviando=true;\n"
"\n"
"    /*\n"
"     * Invalidar cualquier GET anterior\n"
"     * que todavia este en curso.\n"
"     */\n"
"\n"
"    cfgGeneracion++;\n"
"\n"
"    cfgServidor=null;\n"
"\n"
"    cfgRefrescarEdicion();\n"
"\n"
"    el(\"cfgEstado\").textContent=\"ENVIANDO SOLICITUD...\";\n"
"    el(\"cfgAviso\").textContent=\"\";\n"
"\n"
"    const controlador=new AbortController();\n"
"\n"
"    const temporizador=setTimeout(\n"
"        ()=>controlador.abort(),4000\n"
"    );\n"
"\n"
"    try{\n"
"        const cuerpo=\n"
"            String(plan.inicio).padStart(9,\"0\")+\",\"+\n"
"            String(plan.final).padStart(9,\"0\");\n"
"\n"
"        if(cuerpo.length!==19)\n"
"            throw Error(\"LONGITUD\");\n"
"\n"
"        const r=await fetch(\"/api/configuracion\",{\n"
"            method:\"POST\",\n"
"            cache:\"no-store\",\n"
"            headers:{\n"
"                \"Content-Type\":\"text/plain\",\n"
"                \"X-Arielo-RF\":\"1\"\n"
"            },\n"
"            body:cuerpo,\n"
"            signal:controlador.signal\n"
"        });\n"
"\n"
"        const g=await r.json();\n"
"\n"
"        if(r.status===409){\n"
"            el(\"cfgAviso\").textContent=\n"
"                \"ORDEN PENDIENTE: espere su resultado.\";\n"
"\n"
"        }else if(r.status===400||r.status===403){\n"
"            el(\"cfgAviso\").textContent=\n"
"                \"SOLICITUD RECHAZADA POR EL SERVIDOR.\";\n"
"\n"
"        }else{\n"
"            if(r.status!==202||\n"
"               g.aceptada!==true||\n"
"               !Number.isInteger(g.id)||g.id<=0||\n"
"               g.banda!==plan.banda||\n"
"               g.inicio_hz!==plan.inicio||\n"
"               g.final_hz!==plan.final||\n"
"               g.paso_hz!==plan.paso||\n"
"               g.puntos!==101)\n"
"                throw Error(\"RESPUESTA_POST\");\n"
"\n"
"            el(\"cfgAviso\").textContent=\n"
"                \"SOLICITUD ACEPTADA | ID \"+g.id;\n"
"        }\n"
"\n"
"    }catch(e){\n"
"        /*\n"
"         * La orden podria haber llegado.\n"
"         * No repetir automaticamente el POST.\n"
"         */\n"
"\n"
"        el(\"cfgAviso\").textContent=\n"
"            \"RESULTADO INCIERTO. Consulte el estado \"+\n"
"            \"antes de volver a aplicar.\";\n"
"\n"
"    }finally{\n"
"        clearTimeout(temporizador);\n"
"\n"
"        cfgEnviando=false;\n"
"        cfgServidor=null;\n"
"\n"
"        el(\"cfgEstado\").textContent=\n"
"            \"ESPERANDO ESTADO DEL SERVIDOR...\";\n"
"\n"
"        cfgRefrescarEdicion();\n"
"    }\n"
"}\n"
"\n"
"el(\"cfgBanda\").onchange=()=>{\n"
"    if(cfgBloqueado())return;\n"
"\n"
"    cfgPonerCompleto();\n"
"    cfgRefrescarEdicion();\n"
"};\n"
"\n"
"el(\"cfgInicio\").oninput=cfgRefrescarEdicion;\n"
"el(\"cfgFinal\").oninput=cfgRefrescarEdicion;\n"
"\n"
"el(\"cfgCompleto\").onclick=()=>{\n"
"    if(cfgBloqueado())return;\n"
"\n"
"    cfgPonerCompleto();\n"
"    cfgRefrescarEdicion();\n"
"};\n"
"\n"
"el(\"cfgAplicar\").onclick=cfgEnviar;\n"
"\n"
"\n"
"async function actualizar(){\n"
"\n"
"    const controlador=new AbortController();\n"
"\n"
"    const temporizador=setTimeout(\n"
"        ()=>controlador.abort(),3000\n"
"    );\n"
"\n"
"    try{\n"
"\n"
"        const r=await fetch(\"/api/espectro\",{\n"
"            cache:\"no-store\",\n"
"            signal:controlador.signal\n"
"        });\n"
"\n"
"        if(!r.ok)throw Error(\"HTTP\");\n"
"\n"
"        const d=await r.json();\n"
"\n"
"        procesarEspectro(d);\n"
"\n"
"    }catch(e){\n"
"\n"
"        fresco=false;\n"
"\n"
"        el(\"conexion\").textContent=\"SIN COMUNICACION\";\n"
"\n"
"        el(\"bandaObservada\").textContent=\n"
"            bandaGrafica?\n"
"            \"ULTIMA BANDA OBSERVADA: \"+\n"
"                (bandaGrafica===1?\"UHF\":\"VHF\")+\n"
"                \" | SIN COMUNICACION\":\n"
"            \"SIN ESPECTRO OBSERVADO\";\n"
"\n"
"        limpiarDatos();\n"
"\n"
"    }finally{\n"
"\n"
"        clearTimeout(temporizador);\n"
"        dibujar();\n"
"\n"
"        await cfgConsultar();\n"
"        setTimeout(actualizar,600);\n"
"    }\n"
"}\n"
"\n"
"window.addEventListener(\"resize\",dibujar);\n"
"\n"
"if(window.ResizeObserver){\n"
"    new ResizeObserver(dibujar).observe(canvas);\n"
"}\n"
"\n"
"dibujar();\n"
"actualizar();\n"
"</script>\n"
"\n"
"</body>\n"
"</html>\n";


/*
 * API de configuracion RF.
 *
 * El navegador solicita rangos.
 * El AT32 conserva el control del receptor.
 * La escala real procede del espectro valido.
 */

static const char *api_config_estado(
    gestor_estado_t estado
)
{
    switch (estado)
    {
        case GESTOR_SIN_ORDEN:
            return "SIN_ORDEN";

        case GESTOR_PENDIENTE:
            return "PENDIENTE";

        case GESTOR_CONFIRMADA:
            return "CONFIRMADA";

        case GESTOR_ACTIVA:
            return "ACTIVA";

        case GESTOR_RECHAZADA:
            return "RECHAZADA";

        case GESTOR_SIN_CONFIRMACION:
            return "SIN_CONFIRMACION";

        default:
            return "DESCONOCIDO";
    }
}

static esp_err_t api_config_enviar(
    httpd_req_t *req,
    const char *estado,
    const char *json
)
{
    httpd_resp_set_type(
        req, "application/json"
    );

    httpd_resp_set_hdr(
        req, "Cache-Control", "no-store"
    );

    httpd_resp_set_status(req, estado);

    return httpd_resp_sendstr(req, json);
}

static esp_err_t api_config_get(
    httpd_req_t *req
)
{
    config_gestor_t g =
        web_config_copiar();

    uint64_t ahora =
        web_config_ahora_ms();

    int64_t edad = -1;

    if (g.espectro_valido)
    {
        edad = ahora >= g.espectro_ms ?
            (int64_t)(ahora-g.espectro_ms) : 0;
    }

    bool actualizado =
        g.espectro_valido &&
        edad >= 0 &&
        edad <= 4000;

    bool coincide =
        g.espectro_valido &&
        g.orden.id != 0 &&
        g.orden.banda == g.activo_banda &&
        g.orden.inicio_hz ==
            g.activo_inicio_hz &&
        g.orden.final_hz ==
            g.activo_final_hz;

    char json[1024];

    int n = snprintf(
        json, sizeof(json),

        "{\"estado\":\"%s\","
        "\"ocupado\":%s,"
        "\"id\":%u,"
        "\"intentos\":%u,"
        "\"confirmada_at32\":%s,"

        "\"solicitado_banda\":%u,"
        "\"solicitado_inicio_hz\":%u,"
        "\"solicitado_final_hz\":%u,"

        "\"espectro_valido\":%s,"
        "\"actualizado\":%s,"
        "\"edad_ms\":%lld,"

        "\"activo_banda\":%u,"
        "\"activo_inicio_hz\":%u,"
        "\"activo_final_hz\":%u,"
        "\"activo_paso_hz\":%u,"
        "\"rango_coincide\":%s,"

        "\"minimo_hz\":%u,"
        "\"maximo_hz\":%u,"
        "\"uhf_minimo_hz\":%u,"
        "\"uhf_maximo_hz\":%u,"
        "\"vhf_minimo_hz\":%u,"
        "\"vhf_maximo_hz\":%u,"
        "\"span_minimo_hz\":%u,"
        "\"puntos\":%u,"
        "\"vhf_habilitada\":%s}",

        api_config_estado(g.estado),

        gestor_ocupado(&g) ?
            "true" : "false",

        (unsigned)g.orden.id,
        g.intentos,

        g.confirmada_at32 ?
            "true" : "false",

        (unsigned)g.orden.banda,
        (unsigned)g.orden.inicio_hz,
        (unsigned)g.orden.final_hz,

        g.espectro_valido ?
            "true" : "false",

        actualizado ? "true" : "false",

        (long long)edad,

        (unsigned)g.activo_banda,
        (unsigned)g.activo_inicio_hz,
        (unsigned)g.activo_final_hz,
        (unsigned)g.activo_paso_hz,

        coincide ? "true" : "false",

        (unsigned)CFG_UHF_MIN,
        (unsigned)CFG_UHF_MAX,
        (unsigned)CFG_UHF_MIN,
        (unsigned)CFG_UHF_MAX,
        (unsigned)CFG_VHF_MIN,
        (unsigned)CFG_VHF_MAX,
        (unsigned)CFG_SPAN_MIN,
        (unsigned)CFG_PUNTOS,
        CFG_VHF_HABILITADA ?
            "true" : "false"
    );

    if (n < 0 ||
        (size_t)n >= sizeof(json))
    {
        return api_config_enviar(
            req,
            "500 Internal Server Error",
            "{\"error\":\"JSON_OVERFLOW\"}"
        );
    }

    return api_config_enviar(
        req, "200 OK", json
    );
}

/*
 * Formato POST estricto:
 *
 * 435250000,435750000
 *
 * Exactamente 19 bytes ASCII.
 * Sin espacios, signos ni decimales.
 */

static int api_config_leer_hz(
    const char *p,
    uint32_t *valor
)
{
    uint32_t v = 0;

    for (unsigned i = 0; i < 9U; i++)
    {
        if (p[i] < '0' || p[i] > '9')
            return 0;

        v = v*10U +
            (uint32_t)(p[i]-'0');
    }

    *valor = v;

    return 1;
}

static int api_config_plan(
    uint32_t inicio,
    uint32_t final,
    uint8_t *banda,
    uint32_t *paso
)
{
    if (cfg_plan_rf(
            CFG_UHF, inicio, final, paso))
    {
        *banda = CFG_UHF;
        return 1;
    }

    if (cfg_plan_rf(
            CFG_VHF, inicio, final, paso))
    {
        *banda = CFG_VHF;
        return 1;
    }

    return 0;
}

static esp_err_t api_config_post(
    httpd_req_t *req
)
{
    /*
     * Cabecera requerida para distinguir
     * solicitudes explicitas de nuestra WEB.
     * No constituye autenticacion.
     */

    char control[8] = {0};

    if (httpd_req_get_hdr_value_str(
            req,
            "X-Arielo-RF",
            control,
            sizeof(control)) != ESP_OK ||
        strcmp(control, "1") != 0)
    {
        api_config_enviar(
            req,
            "403 Forbidden",
            "{\"error\":\"CABECERA_CONTROL\"}"
        );

        /* Cerrar si queda cuerpo sin leer. */
        return ESP_FAIL;
    }

    if (req->content_len != 19U)
    {
        api_config_enviar(
            req,
            "400 Bad Request",
            "{\"error\":\"LONGITUD_INVALIDA\"}"
        );

        return ESP_FAIL;
    }

    char cuerpo[19];

    size_t recibidos = 0;

    /*
     * HTTP puede entregar el cuerpo
     * en varios fragmentos.
     */

    while (recibidos < sizeof(cuerpo))
    {
        int n = httpd_req_recv(
            req,
            cuerpo+recibidos,
            sizeof(cuerpo)-recibidos
        );

        if (n <= 0 ||
            (size_t)n >
                sizeof(cuerpo)-recibidos)
        {
            return ESP_FAIL;
        }

        recibidos += (size_t)n;
    }

    uint32_t inicio = 0;
    uint32_t final = 0;
    uint32_t paso = 0;
    uint8_t banda = 0;

    if (cuerpo[9] != ',' ||
        !api_config_leer_hz(
            cuerpo, &inicio) ||
        !api_config_leer_hz(
            cuerpo+10, &final) ||
        !api_config_plan(
            inicio,
            final,
            &banda,
            &paso))
    {
        return api_config_enviar(
            req,
            "400 Bad Request",
            "{\"error\":\"PLAN_RF_INVALIDO\"}"
        );
    }

    uint32_t id = 0;

    int resultado =
        web_config_solicitar(
            banda,
            inicio,
            final,
            &id
        );

    if (resultado < 0)
    {
        return api_config_enviar(
            req,
            "409 Conflict",
            "{\"error\":\"ORDEN_PENDIENTE\"}"
        );
    }

    if (resultado != 1 || !id)
    {
        return api_config_enviar(
            req,
            "400 Bad Request",
            "{\"error\":\"SOLICITUD_INVALIDA\"}"
        );
    }

    char json[256];

    int n = snprintf(
        json, sizeof(json),

        "{\"aceptada\":true,"
        "\"id\":%u,"
        "\"banda\":%u,"
        "\"inicio_hz\":%u,"
        "\"final_hz\":%u,"
        "\"paso_hz\":%u,"
        "\"puntos\":%u}",

        (unsigned)id,
        (unsigned)banda,
        (unsigned)inicio,
        (unsigned)final,
        (unsigned)paso,
        (unsigned)CFG_PUNTOS
    );

    if (n < 0 ||
        (size_t)n >= sizeof(json))
    {
        return api_config_enviar(
            req,
            "500 Internal Server Error",
            "{\"error\":\"JSON_OVERFLOW\"}"
        );
    }

    printf(
        "WEB_CFG=ACEPTADA "
        "ID=%u INICIO=%u FINAL=%u PASO=%u\n",
        (unsigned)id,
        (unsigned)inicio,
        (unsigned)final,
        (unsigned)paso
    );

    return api_config_enviar(
        req, "202 Accepted", json
    );
}

static esp_err_t web_inicio(
    httpd_req_t *req
)
{
    httpd_resp_set_type(
        req, "text/html; charset=utf-8"
    );

    httpd_resp_set_hdr(
        req, "Cache-Control", "no-store"
    );

    return httpd_resp_sendstr(req, pagina);
}

void web_espectro_iniciar(void)
{
    if (servidor)
        return;

    httpd_config_t cfg =
        HTTPD_DEFAULT_CONFIG();

    cfg.server_port = 80;
    cfg.max_uri_handlers = 8;
    cfg.stack_size = 8192;
    cfg.max_open_sockets = 4;
    cfg.lru_purge_enable = true;
    cfg.recv_wait_timeout = 3;
    cfg.send_wait_timeout = 3;

    esp_err_t resultado =
        httpd_start(&servidor, &cfg);

    if (resultado != ESP_OK)
    {
        servidor = NULL;

        printf(
            "WEB_HTTP_ERROR=START %s\n",
            esp_err_to_name(resultado)
        );

        return;
    }

    const httpd_uri_t inicio = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = web_inicio
    };

    const httpd_uri_t espectro = {
        .uri = "/api/espectro",
        .method = HTTP_GET,
        .handler = api_espectro
    };

    const httpd_uri_t configuracion_get = {
        .uri = "/api/configuracion",
        .method = HTTP_GET,
        .handler = api_config_get
    };

    const httpd_uri_t configuracion_post = {
        .uri = "/api/configuracion",
        .method = HTTP_POST,
        .handler = api_config_post
    };

    if (
        httpd_register_uri_handler(
            servidor, &inicio
        ) != ESP_OK
        ||
        httpd_register_uri_handler(
            servidor, &espectro
        ) != ESP_OK
        ||
        httpd_register_uri_handler(
            servidor, &configuracion_get
        ) != ESP_OK
        ||
        httpd_register_uri_handler(
            servidor, &configuracion_post
        ) != ESP_OK
    )
    {
        httpd_stop(servidor);
        servidor = NULL;

        printf(
            "WEB_HTTP_ERROR=REGISTRAR_URI\n"
        );

        return;
    }

    printf("WEB_HTTP=LISTO\n");
    printf("WEB_PUERTO=80\n");
    printf("WEB_API=/api/espectro\n");
    printf("WEB_API_CONFIG=/api/configuracion\n");
    printf("WEB_MODO=CONFIGURACION_DINAMICA\n");
}
