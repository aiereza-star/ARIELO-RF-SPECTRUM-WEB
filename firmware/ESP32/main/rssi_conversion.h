
#ifndef ARIELO_RSSI_CONVERSION_H
#define ARIELO_RSSI_CONVERSION_H

#include <stdint.h>

/*
 * Resultado:
 * 0 = lectura invalida
 * 1 = lectura normal
 * 2 = saturacion con ganancia minima
 * 3 = ADC en su limite
 */

static int rssi_convertir(uint16_t raw, int *dbm2)
{
    unsigned adc = raw & 0x7FU;
    unsigned gain = (raw >> 7) & 0x0FU;
    int correccion;

    switch (gain)
    {
        case 0xA: correccion = 0;  break;
        case 0x6: correccion = 24; break;
        case 0x5: correccion = 38; break;
        case 0x4: correccion = 58; break;
        case 0x0: correccion = 86; break;
        default: return 0;
    }

    if (adc > 80)
        return 0;

    *dbm2 = -260 + (int)adc + correccion;

    if (adc == 80)
        return gain == 0 ? 2 : 3;

    return 1;
}

static void rssi_formato(int dbm2, char *texto)
{
    unsigned n = (unsigned)(-dbm2);
    unsigned entero = n / 2;
    unsigned i = 0;

    texto[i++] = '-';

    if (entero >= 100)
        texto[i++] = '0' + entero / 100;

    if (entero >= 10)
        texto[i++] = '0' + (entero / 10) % 10;

    texto[i++] = '0' + entero % 10;
    texto[i++] = '.';
    texto[i++] = (n & 1U) ? '5' : '0';
    texto[i] = '\0';
}

#endif
