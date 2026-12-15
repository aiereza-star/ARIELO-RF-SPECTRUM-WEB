# Historial de versiones

## V2.0 - 14/12/2026

Primera versión funcional bibanda.

### AT32

- Firmware 01H12E.
- Barrido espectral dinámico de 101 puntos.
- Recepción VHF y UHF.
- Conmutación remota de banda.
- Actualización dinámica del OLED.
- Transporte espectral con comprobación de integridad.

### ESP32

- Firmware 01H12E.
- Interfaz WEB 01H12D9.
- Gestión de configuraciones RF.
- Confirmación de órdenes y rangos observados.
- Marcadores automático y manual.
- MAX HOLD.
- Escala de frecuencia dinámica.

### Validación

- Recepción real de portadoras VHF y UHF.
- Conmutación real en ambos sentidos.
- Verificación binaria de ambos firmwares.
- Copias físicas privadas de recuperación.

## Preparación del repositorio público - 15/12/2026

- Separación del desarrollo original.
- Exclusión de credenciales y salvas privadas.
- Plantilla WiFi personalizable.
- Compilación reproducible del firmware AT32.
- Compilación ESP32 con credenciales ficticias.
- Programador ISP independiente.
- Pruebas simuladas de programación y recuperación.
