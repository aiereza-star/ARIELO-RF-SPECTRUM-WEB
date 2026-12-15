# Manual de usuario

ARIELO RF SPECTRUM WEB V2.0 — EA7JTP

## 1. Acceso a la interfaz

Abrir en el navegador la dirección IP del ESP32.

El ordenador, móvil o tableta debe encontrarse
en la misma red local o en una red con acceso
al servidor del ESP32.

No requiere instalar aplicaciones adicionales.

## 2. Bandas disponibles

| Banda | Inicio | Final |
|---|---|---|
| VHF — 2 metros | 144 MHz | 146 MHz |
| UHF — 70 centímetros | 433 MHz | 438 MHz |

El equipo arranca inicialmente en UHF.

## 3. Configuración de frecuencia

Seleccionar la banda deseada.

Introducir las frecuencias inicial y final
en MHz, o seleccionar el rango completo.

Pulsar APLICAR.

El ancho mínimo permitido es de 500 kHz.

El ancho debe ser divisible por 100 Hz,
ya que el barrido contiene 101 puntos
separados por 100 intervalos.

La gráfica adapta su escala cuando recibe
un espectro correspondiente al nuevo rango.

## 4. Ejemplos de barrido

| Banda | Inicio MHz | Final MHz | Ancho | Paso |
|---|---:|---:|---:|---:|
| VHF | 144.000 | 146.000 | 2 MHz | 20 kHz |
| VHF | 145.000 | 145.500 | 500 kHz | 5 kHz |
| UHF | 433.000 | 438.000 | 5 MHz | 50 kHz |
| UHF | 433.000 | 433.500 | 500 kHz | 5 kHz |
| UHF | 435.000 | 436.000 | 1 MHz | 10 kHz |

Los 101 puntos incluyen ambos extremos.

El paso de barrido no equivale al ancho
de banda de resolución del receptor.

## 5. Estado de las órdenes

La WEB informa del proceso de configuración.

- Pendiente: solicitud todavía en curso.
- Confirmada: orden aceptada por el AT32.
- Activa: se ha recibido un espectro del rango solicitado.
- Rechazada: el AT32 no admite la solicitud.
- Sin confirmación: no se ha completado la operación.

Un rango observado no implica necesariamente
que se haya recibido una confirmación explícita
del AT32.

Consultar siempre la banda y el rango observados,
no solamente los valores introducidos.

## 6. Marcador automático

Localiza el pico de mayor nivel entre
las muestras consideradas válidas.

Permite identificar rápidamente una portadora.

## 7. Marcador manual

Permite seleccionar un punto del espectro
y consultar su frecuencia y nivel relativo.

## 8. MAX HOLD

Conserva el mayor nivel observado en cada punto
durante los barridos sucesivos.

Resulta útil para observar señales intermitentes.

Al cambiar el rango de frecuencia se reinicia
la acumulación para evitar mezclar escalas.

La función de borrado permite iniciar
una nueva acumulación.

## 9. Pantalla OLED

Presenta localmente el espectro y la información
de frecuencia del barrido activo.

Se actualiza al cambiar la configuración RF.

## 10. Interpretación de niveles RSSI

Los niveles mostrados en dBm son nominales.

No representan una medición absoluta calibrada.

El suelo de ruido puede variar entre VHF y UHF
por la antena, adaptación y respuesta del receptor,
así como por el entorno radioeléctrico.

La finalidad del equipo es detectar portadoras
y comparar niveles relativos de señal.

## 11. Datos no actualizados

Si se interrumpe la comunicación entre el AT32
y el ESP32, la WEB puede indicar que los datos
no están actualizados.

No interpretar una gráfica antigua como
una medición en tiempo real.

## 12. Seguridad de red

La interfaz no dispone de autenticación
de usuario y está destinada a redes de confianza.

No abrir puertos del router hacia el analizador.

## 13. Reinicio

El firmware V2.0 inicia nuevamente el rango
UHF de 433 a 438 MHz tras un arranque completo.

No conserva necesariamente la última
configuración seleccionada.

---

73 de EA7JTP.
