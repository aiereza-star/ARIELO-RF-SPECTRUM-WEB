#include <stdint.h>

#define REG32(a) (*(volatile uint32_t *)(a))

#define CRM_APB2EN   REG32(0x40021018)
#define GPIOA_CFGHR  REG32(0x40010804)

#define USART1_STS   REG32(0x40013800)
#define USART1_DT    REG32(0x40013804)
#define USART1_BAUDR REG32(0x40013808)
#define USART1_CTRL1 REG32(0x4001380C)
#define USART1_CTRL2 REG32(0x40013810)
#define USART1_CTRL3 REG32(0x40013814)

#define SYST_CSR     REG32(0xE000E010)
#define SYST_RVR     REG32(0xE000E014)
#define SYST_CVR     REG32(0xE000E018)

#define SCB_VTOR     REG32(0xE000ED08)

#define RELOJ_HZ     8000000UL
#define BAUDRATE     9600UL

/*
 * ARIELO RF SCANNER
 * 01C01_UART
 *
 * Arranque minimo desde FLASH.
 * Reloj interno por defecto.
 * No inicializa ninguna etapa RF.
 */

void SystemInit(void)
{
    SCB_VTOR = 0x08000000UL;

    __asm volatile ("dsb" ::: "memory");
    __asm volatile ("isb" ::: "memory");
}

/*
 * Firmware C sin constructores estaticos.
 */
void __libc_init_array(void)
{
}

static void uart_init(void)
{
    /* Habilitar IOMUX, GPIOA y USART1 */
    CRM_APB2EN |= (1UL << 0)
                | (1UL << 2)
                | (1UL << 14);

    (void)CRM_APB2EN;

    /*
     * PA9: USART1 TX
     * Funcion alternativa push-pull.
     * PA10 y restantes GPIO sin modificar.
     */
    GPIOA_CFGHR &= ~(0xFUL << 4);
    GPIOA_CFGHR |=  (0xAUL << 4);

    USART1_CTRL1 = 0;
    USART1_CTRL2 = 0;
    USART1_CTRL3 = 0;

    USART1_BAUDR =
        (RELOJ_HZ + BAUDRATE / 2) / BAUDRATE;

    /* Habilitar USART y transmisor */
    USART1_CTRL1 = (1UL << 13) | (1UL << 3);
}

static void uart_putc(char c)
{
    while (!(USART1_STS & (1UL << 7)))
    {
    }

    USART1_DT = (uint8_t)c;
}

static void uart_text(const char *texto)
{
    while (*texto)
    {
        uart_putc(*texto++);
    }
}

static void delay_ms(uint32_t ms)
{
    SYST_CSR = 0;
    SYST_RVR = (RELOJ_HZ / 1000UL) - 1UL;
    SYST_CVR = 0;

    /* Reloj del procesador, sin interrupciones */
    SYST_CSR = 5;

    while (ms--)
    {
        while (!(SYST_CSR & (1UL << 16)))
        {
        }
    }

    SYST_CSR = 0;
}


/*
 * ARIELO RF SCANNER
 * 01D01 - I2C SCANNER
 *
 * PB10 = SCL
 * PB11 = SDA
 * GPIO open drain.
 * No modifica la etapa RF.
 */

#define GPIOB_CFGHR REG32(0x40010C04)
#define GPIOB_IDT   REG32(0x40010C08)
#define GPIOB_SCR   REG32(0x40010C10)
#define GPIOB_CLR   REG32(0x40010C14)

#define SCL (1UL << 10)
#define SDA (1UL << 11)

static void delay_us(uint32_t us)
{
    SYST_CSR = 0;
    SYST_RVR = (RELOJ_HZ / 1000000UL) * us - 1UL;
    SYST_CVR = 0;
    SYST_CSR = 5;

    while (!(SYST_CSR & (1UL << 16)))
    {
    }

    SYST_CSR = 0;
}

static void i2c_delay(void)
{
    delay_us(10);
}

static void i2c_release(void)
{
    GPIOB_SCR = SCL | SDA;
}

static void i2c_init(void)
{
    /* Habilitar exclusivamente GPIOB. */
    CRM_APB2EN |= (1UL << 3);

    (void)CRM_APB2EN;

    /* Liberar ambas lineas antes de configurar. */
    i2c_release();

    /*
     * PB10 y PB11:
     * salida GPIO open drain, fuerza normal.
     * Los restantes pines quedan intactos.
     */
    GPIOB_CFGHR =
        (GPIOB_CFGHR & ~(0xFFUL << 8))
        | (0x66UL << 8);

    delay_ms(20);
}

static int scl_high(void)
{
    GPIOB_SCR = SCL;

    /* Espera limitada si el dispositivo retiene SCL. */
    for (unsigned i = 0; i < 200; i++)
    {
        if (GPIOB_IDT & SCL)
        {
            i2c_delay();
            return 1;
        }

        delay_us(10);
    }

    return 0;
}

static int i2c_start(void)
{
    GPIOB_SCR = SDA;

    if (!scl_high())
        return 0;

    if (!(GPIOB_IDT & SDA))
        return 0;

    GPIOB_CLR = SDA;
    i2c_delay();

    GPIOB_CLR = SCL;
    i2c_delay();

    return 1;
}

static int i2c_stop(void)
{
    GPIOB_CLR = SCL | SDA;
    i2c_delay();

    if (!scl_high())
    {
        i2c_release();
        return 0;
    }

    GPIOB_SCR = SDA;
    i2c_delay();

    return (GPIOB_IDT & (SCL | SDA)) == (SCL | SDA);
}

/*
 * Devuelve:
 *  1 = ACK
 *  0 = NACK
 * -1 = error de bus
 */
static int i2c_write(uint8_t valor)
{
    for (unsigned bit = 0; bit < 8; bit++)
    {
        if (valor & 0x80)
            GPIOB_SCR = SDA;
        else
            GPIOB_CLR = SDA;

        i2c_delay();

        if (!scl_high())
        {
            i2c_release();
            return -1;
        }

        GPIOB_CLR = SCL;
        i2c_delay();

        valor <<= 1;
    }

    /* Liberar SDA para recibir ACK. */
    GPIOB_SCR = SDA;
    i2c_delay();

    if (!scl_high())
    {
        i2c_release();
        return -1;
    }

    int ack = !(GPIOB_IDT & SDA);

    GPIOB_CLR = SCL;
    i2c_delay();

    return ack;
}

static void uart_hex(uint8_t valor)
{
    const char hex[] = "0123456789ABCDEF";

    uart_text("0x");
    uart_putc(hex[valor >> 4]);
    uart_putc(hex[valor & 0x0F]);
}

static void i2c_scan(void)
{
    unsigned encontrados = 0;

    i2c_release();
    delay_ms(10);

    uart_text("\r\n=== ESCANER I2C ===\r\n");

    uart_text("SCL=");
    uart_text(
        (GPIOB_IDT & SCL) ? "HIGH\r\n" : "LOW\r\n"
    );

    uart_text("SDA=");
    uart_text(
        (GPIOB_IDT & SDA) ? "HIGH\r\n" : "LOW\r\n"
    );

    if ((GPIOB_IDT & (SCL | SDA)) != (SCL | SDA))
    {
        uart_text("BUS_I2C=BLOQUEADO\r\n");
        uart_text("I2C_SCAN=FAIL\r\n");
        return;
    }

    uart_text("BUS_I2C=PASS\r\n");
    uart_text("ESCANEANDO 0x08 - 0x77...\r\n");

    for (unsigned dir = 0x08; dir <= 0x77; dir++)
    {
        if (!i2c_start())
        {
            i2c_release();
            uart_text("ERROR_START\r\n");
            uart_text("I2C_SCAN=FAIL\r\n");
            return;
        }

        int ack = i2c_write((uint8_t)(dir << 1));

        if (ack < 0 || !i2c_stop())
        {
            i2c_release();
            uart_text("ERROR_BUS\r\n");
            uart_text("I2C_SCAN=FAIL\r\n");
            return;
        }

        if (ack == 1)
        {
            encontrados++;

            uart_text("DISPOSITIVO DETECTADO: ");
            uart_hex((uint8_t)dir);
            uart_text("\r\n");
        }
    }

    uart_text("DISPOSITIVOS HEX: ");
    uart_hex((uint8_t)encontrados);
    uart_text("\r\n");

    uart_text(
        encontrados ?
        "I2C_SCAN=PASS\r\n" :
        "I2C_SCAN=SIN_DISPOSITIVOS\r\n"
    );
}


/*
 * ARIELO RF SCANNER
 * 01D02 - CONTROL OLED
 *
 * Controlador provisional SSD1306.
 * Resolucion 128 x 64.
 * Direccion I2C 0x3C.
 *
 * I2C original validado 01D01.
 * Ninguna inicializacion RF.
 */

#include "pantalla_inicio.h"

#define OLED_ADDR 0x3C

static int oled_transferir(
    uint8_t control,
    const uint8_t *datos,
    unsigned longitud
)
{
    if (!i2c_start())
    {
        i2c_release();
        return 0;
    }

    int correcto = 1;

    if (i2c_write(OLED_ADDR << 1) != 1)
        correcto = 0;

    if (correcto && i2c_write(control) != 1)
        correcto = 0;

    for (unsigned i = 0;
         correcto && i < longitud;
         i++)
    {
        if (i2c_write(datos[i]) != 1)
            correcto = 0;
    }

    int stop = i2c_stop();

    i2c_release();

    return correcto && stop;
}

static int oled_comandos(
    const uint8_t *datos,
    unsigned longitud
)
{
    return oled_transferir(0x00, datos, longitud);
}

static int oled_datos(
    const uint8_t *datos,
    unsigned longitud
)
{
    return oled_transferir(0x40, datos, longitud);
}

static int oled_init(void)
{
    static const uint8_t comandos[] = {
        0xAE,             /* Display OFF */
        0xD5, 0x80,       /* Reloj */
        0xA8, 0x3F,       /* Multiplex 64 */
        0xD3, 0x00,       /* Offset */
        0x40,             /* Start line */
        0x8D, 0x14,       /* Charge pump */
        0x20, 0x02,       /* Page addressing */
        0xA1,             /* Segment remap */
        0xC8,             /* COM scan */
        0xDA, 0x12,       /* COM 128x64 */
        0x81, 0xFF,       /* Contraste maximo */
        0xD9, 0xF1,       /* Precharge */
        0xDB, 0x40,       /* VCOMH */
        0xA4,             /* Mostrar RAM */
        0xA6,             /* Imagen normal */
        0x2E              /* Scroll OFF */
    };

    return oled_comandos(
        comandos, sizeof(comandos)
    );
}

static int oled_presentacion(void)
{
    for (unsigned pagina = 0;
         pagina < 8;
         pagina++)
    {
        uint8_t comandos[3] = {
            (uint8_t)(0xB0 | pagina),
            0x00,
            0x10
        };

        if (!oled_comandos(comandos, 3))
            return 0;

        if (!oled_datos(
                &pantalla_inicio[pagina * 128],
                128
            ))
        {
            return 0;
        }
    }

    return 1;
}


/* =========================================
 * ARIELO RF SCANNER - 01E01
 * CONTROL DIGITAL ADF7021
 * PRUEBA DE IDENTIFICACION DEL SILICIO
 * ========================================= */

#define ADF_REG32(a) (*(volatile uint32_t *)(a))

#define ADF_CRM_APB2EN ADF_REG32(0x40021018UL)

#define ADF_GPIOB_CFGLR ADF_REG32(0x40010C00UL)
#define ADF_GPIOB_CFGHR ADF_REG32(0x40010C04UL)
#define ADF_GPIOB_IDT   ADF_REG32(0x40010C08UL)
#define ADF_GPIOB_SCR   ADF_REG32(0x40010C10UL)
#define ADF_GPIOB_CLR   ADF_REG32(0x40010C14UL)

#define ADF_GPIOC_CFGHR ADF_REG32(0x40011004UL)
#define ADF_GPIOC_SCR   ADF_REG32(0x40011010UL)
#define ADF_GPIOC_CLR   ADF_REG32(0x40011014UL)

#define ADF_CE    (1UL << 14)
#define ADF_SLE   (1UL << 8)
#define ADF_SDATA (1UL << 6)
#define ADF_SREAD (1UL << 7)
#define ADF_SCLK  (1UL << 5)

static void adf_gpio_init(void)
{
    /* Habilitar GPIOB y GPIOC. */

    ADF_CRM_APB2EN |= (1UL << 3) | (1UL << 4);

    (void)ADF_CRM_APB2EN;

    /* Precargar niveles bajos. */

    ADF_GPIOC_CLR = ADF_CE;

    ADF_GPIOB_CLR =
        ADF_SLE | ADF_SDATA | ADF_SCLK;

    /* PC14: CE, salida push-pull 2 MHz. */

    ADF_GPIOC_CFGHR =
        (ADF_GPIOC_CFGHR & ~(0xFUL << 24))
        | (0x2UL << 24);

    /* PB5: SCLK, salida push-pull.
       PB6: SDATA, salida push-pull.
       PB7: SREAD, entrada flotante. */

    ADF_GPIOB_CFGLR =
        (ADF_GPIOB_CFGLR & ~(0xFFFUL << 20))
        | (0x422UL << 20);

    /* PB8: SLE, salida push-pull. */

    ADF_GPIOB_CFGHR =
        (ADF_GPIOB_CFGHR & ~0xFUL)
        | 0x2UL;

    /* PB10/PB11 I2C permanecen intactos.
       PB3/PB4/PA15 no se modifican. */
}

static uint16_t adf_read_silicon(void)
{
    const uint16_t comando = 0x01C7;
    uint16_t resultado = 0;

    /* Reset del ADF7021. */

    ADF_GPIOC_CLR = ADF_CE;

    ADF_GPIOB_CLR =
        ADF_SLE | ADF_SDATA | ADF_SCLK;

    delay_ms(10);

    ADF_GPIOC_SCR = ADF_CE;

    /* Margen conservador para reguladores. */

    delay_ms(20);

    /* Enviar 9 bits, MSB primero. */

    for (int bit = 8; bit >= 0; bit--)
    {
        if (comando & (1U << bit))
            ADF_GPIOB_SCR = ADF_SDATA;
        else
            ADF_GPIOB_CLR = ADF_SDATA;

        delay_us(10);

        ADF_GPIOB_SCR = ADF_SCLK;

        delay_us(10);

        ADF_GPIOB_CLR = ADF_SCLK;

        delay_us(10);
    }

    ADF_GPIOB_CLR = ADF_SDATA;

    /* Activar lectura R7. */

    ADF_GPIOB_SCR = ADF_SLE;

    delay_us(10);

    /* 18 pulsos:
       Primero descartado.
       16 bits utiles.
       Ultimo devuelve SREAD a alta impedancia. */

    for (unsigned pulso = 0; pulso < 18; pulso++)
    {
        ADF_GPIOB_SCR = ADF_SCLK;

        delay_us(10);

        if (pulso >= 1 && pulso <= 16)
        {
            resultado <<= 1;

            if (ADF_GPIOB_IDT & ADF_SREAD)
                resultado |= 1U;
        }

        ADF_GPIOB_CLR = ADF_SCLK;

        delay_us(10);
    }

    ADF_GPIOB_CLR = ADF_SLE;

    delay_us(10);

    /* Apagar ADF7021 al finalizar. */

    ADF_GPIOC_CLR = ADF_CE;

    return resultado;
}

static void adf_hex16(uint16_t valor)
{
    const char hex[] = "0123456789ABCDEF";
    char texto[5];

    for (unsigned i = 0; i < 4; i++)
    {
        texto[i] = hex[
            (valor >> (12 - 4 * i)) & 0x0F
        ];
    }

    texto[4] = '\0';

    uart_text(texto);
}

static int adf_diagnostico(void)
{
    uint16_t id = adf_read_silicon();

    uart_text("\r\n=== ARIELO ADF7021 ===\r\n");

    uart_text("REGISTRO_READBACK=0x01C7\r\n");

    uart_text("SILICON_ID=0x");
    adf_hex16(id);
    uart_text("\r\n");

    uart_text("PRODUCT_CODE=0x");
    adf_hex16(id >> 4);
    uart_text("\r\n");

    uart_text("REVISION=0x");
    adf_hex16(id & 0x0F);
    uart_text("\r\n");

    if ((id >> 4) == 0x210)
        uart_text("ADF7021_IDENTIFICACION=PASS\r\n");
    else
        uart_text("ADF7021_IDENTIFICACION=FAIL\r\n");

    uart_text("REGISTROS_RF_PROGRAMADOS=0\r\n");
    uart_text("CE_FINAL=LOW\r\n");
    return ((id >> 4) == 0x210);
}



/* =========================================
 * ARIELO RF SCANNER 01E02
 * RECEPTOR UHF 435 MHz
 * EXCLUSIVAMENTE RECEPCION
 * ========================================= */

static uint16_t adf_rx_readback(uint16_t comando)
{
    uint16_t resultado = 0;
    /* Enviar 9 bits, MSB primero. */

    for (int bit = 8; bit >= 0; bit--)
    {
        if (comando & (1U << bit))
            ADF_GPIOB_SCR = ADF_SDATA;
        else
            ADF_GPIOB_CLR = ADF_SDATA;

        delay_us(10);

        ADF_GPIOB_SCR = ADF_SCLK;

        delay_us(10);

        ADF_GPIOB_CLR = ADF_SCLK;

        delay_us(10);
    }

    ADF_GPIOB_CLR = ADF_SDATA;

    /* Activar lectura R7. */

    ADF_GPIOB_SCR = ADF_SLE;

    delay_us(10);

    /* 18 pulsos:
       Primero descartado.
       16 bits utiles.
       Ultimo devuelve SREAD a alta impedancia. */

    for (unsigned pulso = 0; pulso < 18; pulso++)
    {
        ADF_GPIOB_SCR = ADF_SCLK;

        delay_us(10);

        if (pulso >= 1 && pulso <= 16)
        {
            resultado <<= 1;

            if (ADF_GPIOB_IDT & ADF_SREAD)
                resultado |= 1U;
        }

        ADF_GPIOB_CLR = ADF_SCLK;

        delay_us(10);
    }

    ADF_GPIOB_CLR = ADF_SLE;

    delay_us(10);


    return resultado;
}

/* =========================================
 * REGISTROS AUTORIZADOS
 * ========================================= */

#define RX_R1  0x00575041UL
#define RX_R3  0x2A4C80D3UL
#define RX_R4  0x85062734UL
#define RX_R6  0x05070E16UL
#define RX_R5  0x000024F5UL
#define RX_R0  0x8F5F9640UL
#define RX_R9  0x000231E9UL
#define RX_R10 0x049E472AUL

_Static_assert(
    (RX_R0 & (1UL << 27)) != 0,
    "REGISTRO_R0_NO_RX"
);

_Static_assert(
    (RX_R1 & (1UL << 18)) != 0,
    "DIVISOR_RF_INCORRECTO"
);

/* Escritura de 32 bits.
   Solo se permiten los valores RX previstos. */


#include "arielo_r0.h"

static const uint32_t arielo_frecuencias[] = {
    433500000U,
    435000000U,
    437500000U
};

#define ARIELO_NUM_FRECUENCIAS \
    (sizeof(arielo_frecuencias) / \
     sizeof(arielo_frecuencias[0]))

#include "spectrum_plan.h"
#include "rf_perfil.h"

/*
 * Banda cuyo perfil se ha programado.
 * Cero significa receptor no autorizado.
 */

static uint8_t rf_banda_hw;

/*
 * Contexto temporal durante inicializacion.
 * No modifica el plan publicado.
 */

static const rf_plan_t *rf_plan_programacion;

static uint8_t rf_cos_rearmar;

_Static_assert(
    RX_R1 == RF_R1_UHF,
    "PERFIL_UHF_MODIFICADO"
);

static int arielo_r0_autorizado(uint32_t palabra)
{
    if ((palabra & 0xF800000FU) != R0_CONTROL_RX)
        return 0;

    const rf_plan_t *plan =
        rf_plan_programacion ?
        rf_plan_programacion :
        &espectro_plan_activo;

    if (!plan->valido)
        return 0;

    /*
     * Diagnosticos historicos:
     * autorizados exclusivamente en UHF.
     */

    if (plan->banda == CFG_UHF)
    {
        if (palabra == RX_R0)
            return 1;

        for (unsigned i = 0;
             i < ARIELO_NUM_FRECUENCIAS; i++)
        {
            uint32_t r0 = 0;

            if (arielo_calcular_r0(
                    arielo_frecuencias[i], &r0)
                && r0 == palabra)
            {
                return 1;
            }
        }
    }

    return rf_plan_autorizado(plan, palabra);
}

static void arielo_hz_texto(
    uint32_t hz, char texto[10]
)
{
    texto[9] = '\0';

    for (int i = 8; i >= 0; i--)
    {
        texto[i] = '0' + hz % 10U;
        hz /= 10U;
    }
}

static void arielo_mhz_texto(
    uint32_t hz, char texto[12]
)
{
    char digitos[10];

    arielo_hz_texto(hz, digitos);

    texto[0] = digitos[0];
    texto[1] = digitos[1];
    texto[2] = digitos[2];
    texto[3] = '.';
    texto[4] = digitos[3];
    texto[5] = digitos[4];
    texto[6] = digitos[5];
    texto[7] = ' ';
    texto[8] = 'M';
    texto[9] = 'H';
    texto[10] = 'Z';
    texto[11] = '\0';
}

static int adf_rx_write(uint32_t palabra)
{
    const rf_plan_t *plan =
        rf_plan_programacion ?
        rf_plan_programacion :
        &espectro_plan_activo;

    if (!plan->valido)
        goto rechazar;

    if (!rf_plan_programacion &&
        rf_banda_hw != plan->banda)
        goto rechazar;

    switch (palabra)
    {
        case RF_R1_UHF:
        case RF_R1_VHF:
        {
            uint32_t esperado = 0;

            if (!rf_plan_programacion ||
                !rf_perfil_r1(
                    plan->banda, &esperado) ||
                palabra != esperado)
                goto rechazar;

            break;
        }

        case RX_R3:
        case RX_R4:
        case RX_R6:
        case RX_R5:
        case RX_R9:
        case RX_R10:

            break;

        default:

            if (!arielo_r0_autorizado(palabra))
                goto rechazar;

            break;
    }

    ADF_GPIOB_CLR =
        ADF_SLE | ADF_SCLK | ADF_SDATA;

    for (int bit = 31; bit >= 0; bit--)
    {
        if (palabra & (1UL << bit))
            ADF_GPIOB_SCR = ADF_SDATA;
        else
            ADF_GPIOB_CLR = ADF_SDATA;

        delay_us(10);

        ADF_GPIOB_SCR = ADF_SCLK;

        delay_us(10);

        ADF_GPIOB_CLR = ADF_SCLK;

        delay_us(10);
    }

    ADF_GPIOB_CLR = ADF_SDATA;

    delay_us(10);

    ADF_GPIOB_SCR = ADF_SLE;

    delay_us(10);

    ADF_GPIOB_CLR = ADF_SLE;

    delay_us(10);

    return 1;

rechazar:
    ADF_GPIOC_CLR = ADF_CE;
    rf_banda_hw = 0;
    return 0;
}


static int arielo_sintonizar(uint32_t hz)
{
    uint32_t r0 = 0;

    if (!arielo_calcular_r0(hz, &r0) ||
        !arielo_r0_autorizado(r0))
    {
        ADF_GPIOC_CLR = ADF_CE;
        rf_banda_hw = 0;
        return 0;
    }

    return adf_rx_write(r0);
}

/*
 * Sintonizacion exclusiva del plan activo.
 * Utilizar el R0 precalculado y validado.
 */

static int espectro_sintonizar(unsigned indice)
{
    if (!rf_banda_hw ||
        rf_banda_hw != espectro_plan_activo.banda ||
        rf_plan_programacion)
    {
        ADF_GPIOC_CLR = ADF_CE;
        rf_banda_hw = 0;
        return 0;
    }

    uint32_t r0 = 0;

    if (!rf_plan_r0(
            &espectro_plan_activo,
            indice,
            &r0) ||
        !rf_plan_autorizado(
            &espectro_plan_activo,
            r0))
    {
        ADF_GPIOC_CLR = ADF_CE;
        rf_banda_hw = 0;
        return 0;
    }

    return adf_rx_write(r0);
}

static int adf_rx_init_plan(
    const rf_plan_t *plan)
{
    uint32_t r1 = 0;
    uint32_t r0 = 0;

    rf_banda_hw = 0;
    rf_plan_programacion = 0;

    if (!plan ||
        !plan->valido ||
        !rf_perfil_r1(plan->banda, &r1) ||
        !rf_plan_r0(plan, 0, &r0) ||
        !rf_plan_autorizado(plan, r0))
    {
        ADF_GPIOC_CLR = ADF_CE;
        return 0;
    }

    uint32_t frecuencia = plan->inicio_hz;

    /*
     * Conservar inicializacion UHF original.
     * En VHF comenzar en el primer punto
     * del plan candidato.
     */

    if (plan->banda == CFG_UHF)
    {
        r0 = RX_R0;
        frecuencia = 435000000U;
    }

    const uint32_t registros[] = {
        r1,
        RX_R3,
        RX_R4,
        RX_R6,
        RX_R5,
        r0,
        RX_R9,
        RX_R10
    };

    static const uint8_t pausas_ms[] = {
        5, 1, 1, 1, 20, 20, 5, 5
    };

    uart_text(
        plan->banda == CFG_VHF ?
        "\r\n=== INICIALIZACION RX VHF ===\r\n" :
        "\r\n=== INICIALIZACION RX UHF ===\r\n"
    );

    char frecuencia_texto[10];

    arielo_hz_texto(
        frecuencia, frecuencia_texto
    );

    uart_text("FRECUENCIA_RX_HZ=");
    uart_text(frecuencia_texto);
    uart_text("\r\n");
    uart_text("TCXO_NOMINAL_HZ=14745600\r\n");
    uart_text("FILTRO_FI_HZ=25000\r\n");

    rf_plan_programacion = plan;

    ADF_GPIOC_CLR = ADF_CE;

    ADF_GPIOB_CLR =
        ADF_SLE | ADF_SDATA | ADF_SCLK;

    delay_ms(10);

    ADF_GPIOC_SCR = ADF_CE;

    delay_ms(20);

    for (unsigned i = 0;
         i < sizeof(registros)/sizeof(registros[0]);
         i++)
    {
        if (!adf_rx_write(registros[i]))
        {
            ADF_GPIOC_CLR = ADF_CE;
            rf_plan_programacion = 0;
            rf_banda_hw = 0;

            uart_text("RX_INIT=FAIL\r\n");
            return 0;
        }

        delay_ms(pausas_ms[i]);

        uart_text("REGISTRO_ENVIADO=0x");

        adf_hex16(
            (uint16_t)(registros[i] >> 16)
        );

        adf_hex16(
            (uint16_t)registros[i]
        );

        uart_text("\r\n");
    }

    delay_ms(100);

    uart_text("SECUENCIA_RX=ENVIADA\r\n");
    uart_text("CONFIGURACION_TX=NO\r\n");
    uart_text("AFC=OFF\r\n");
    uart_text("AGC=AUTO\r\n");
    uart_text("PLL_LOCK=NO_MONITORIZADO\r\n");
    uart_text("CE_RX=HIGH\r\n");

    rf_banda_hw = plan->banda;
    rf_plan_programacion = 0;

    return 1;
}

static int adf_rx_init(void)
{
    return adf_rx_init_plan(
        &espectro_plan_activo
    );
}

/* =========================================
 * PRIMERAS LECTURAS RSSI
 * ========================================= */


#include "rssi_conversion.h"

static uint8_t rssi_fb[1024];

struct rssi_glifo
{
    char letra;
    uint8_t columna[5];
};

static const struct rssi_glifo rssi_fuente[] =
{
    {'A',{0x7E,0x11,0x11,0x11,0x7E}},
    {'B',{0x7F,0x49,0x49,0x49,0x36}},
    {'C',{0x3E,0x41,0x41,0x41,0x22}},
    {'D',{0x7F,0x41,0x41,0x22,0x1C}},
    {'E',{0x7F,0x49,0x49,0x49,0x41}},
    {'F',{0x7F,0x09,0x09,0x09,0x01}},
    {'H',{0x7F,0x08,0x08,0x08,0x7F}},
    {'I',{0x00,0x41,0x7F,0x41,0x00}},
    {'L',{0x7F,0x40,0x40,0x40,0x40}},
    {'M',{0x7F,0x02,0x0C,0x02,0x7F}},
    {'N',{0x7F,0x04,0x08,0x10,0x7F}},
    {'O',{0x3E,0x41,0x41,0x41,0x3E}},
    {'R',{0x7F,0x09,0x19,0x29,0x46}},
    {'S',{0x46,0x49,0x49,0x49,0x31}},
    {'T',{0x01,0x01,0x7F,0x01,0x01}},
    {'X',{0x63,0x14,0x08,0x14,0x63}},
    {'Z',{0x61,0x51,0x49,0x45,0x43}},
    {'0',{0x3E,0x51,0x49,0x45,0x3E}},
    {'1',{0x00,0x42,0x7F,0x40,0x00}},
    {'2',{0x42,0x61,0x51,0x49,0x46}},
    {'3',{0x21,0x41,0x45,0x4B,0x31}},
    {'4',{0x18,0x14,0x12,0x7F,0x10}},
    {'5',{0x27,0x45,0x45,0x45,0x39}},
    {'6',{0x3C,0x4A,0x49,0x49,0x30}},
    {'7',{0x01,0x71,0x09,0x05,0x03}},
    {'8',{0x36,0x49,0x49,0x49,0x36}},
    {'9',{0x06,0x49,0x49,0x29,0x1E}},
    {'-',{0x08,0x08,0x08,0x08,0x08}},
    {'.',{0x00,0x60,0x60,0x00,0x00}},
    {' ',{0x00,0x00,0x00,0x00,0x00}}
};

static void rssi_pixel(int x, int y)
{
    if (x >= 0 && x < 128 && y >= 0 && y < 64)
    {
        rssi_fb[(y / 8) * 128 + x] |=
            1U << (y % 8);
    }
}

static void rssi_rect(int x, int y, int w, int h)
{
    for (int dy = 0; dy < h; dy++)
        for (int dx = 0; dx < w; dx++)
            rssi_pixel(x + dx, y + dy);
}

static void rssi_caracter(
    int x, int y, char letra, int escala
)
{
    for (unsigned i = 0;
         i < sizeof(rssi_fuente)/sizeof(rssi_fuente[0]);
         i++)
    {
        if (rssi_fuente[i].letra != letra)
            continue;

        for (int col = 0; col < 5; col++)
        {
            for (int fila = 0; fila < 7; fila++)
            {
                if (rssi_fuente[i].columna[col]
                    & (1U << fila))
                {
                    rssi_rect(
                        x + col * escala,
                        y + fila * escala,
                        escala, escala
                    );
                }
            }
        }

        return;
    }
}

static void rssi_texto(
    int x, int y, const char *texto, int escala
)
{
    while (*texto)
    {
        rssi_caracter(x, y, *texto++, escala);
        x += 6 * escala;
    }
}

static void rssi_centrado(
    int y, const char *texto, int escala
)
{
    int n = 0;

    while (texto[n])
        n++;

    int ancho = (n * 6 - 1) * escala;

    rssi_texto(
        (128 - ancho) / 2, y, texto, escala
    );
}

static int rssi_enviar_pantalla(void)
{
    for (unsigned pagina = 0; pagina < 8; pagina++)
    {
        uint8_t cmd[3] = {
            (uint8_t)(0xB0 | pagina),
            0x00,
            0x10
        };

        if (!oled_comandos(cmd, 3))
            return 0;

        if (!oled_datos(
                &rssi_fb[pagina * 128], 128))
            return 0;
    }

    return 1;
}


static void rssi_dibujar(uint16_t raw, uint32_t hz)
{
    int dbm2 = 0;
    int estado = rssi_convertir(raw, &dbm2);

    for (unsigned i = 0; i < sizeof(rssi_fb); i++)
        rssi_fb[i] = 0;

    /* Cabecera. */

    rssi_centrado(0, "ARIELO RF SCANNER", 1);

    rssi_rect(0, 9, 128, 1);

    /* Frecuencia y modo. */

    char frecuencia_texto[12];

    arielo_mhz_texto(hz, frecuencia_texto);

    rssi_texto(2, 13, frecuencia_texto, 1);
    rssi_texto(115, 13, "RX", 1);

    /* Medicion principal. */

    char texto[8];

    if (estado)
        rssi_formato(dbm2, texto);
    else
    {
        texto[0] = '-';
        texto[1] = '-';
        texto[2] = '-';
        texto[3] = '-';
        texto[4] = '\0';
    }

    rssi_centrado(23, texto, 3);

    /* Marco de la barra. */

    rssi_rect(0, 46, 128, 1);
    rssi_rect(0, 54, 128, 1);
    rssi_rect(0, 46, 1, 9);
    rssi_rect(127, 46, 1, 9);

    /* Escala nominal: -130 a -47 dBm. */

    if (estado)
    {
        int nivel = dbm2 + 260;

        if (nivel < 0)
            nivel = 0;

        if (nivel > 166)
            nivel = 166;

        int ancho = nivel * 124 / 166;

        rssi_rect(2, 48, ancho, 5);
    }

    /* Etiquetas de escala y estado. */

    rssi_texto(1, 57, "-130", 1);
    rssi_texto(110, 57, "-47", 1);

    if (estado == 2)
        rssi_centrado(57, "SAT", 1);
    else if (estado == 3)
        rssi_centrado(57, "LIM", 1);
    else if (estado == 0)
        rssi_centrado(57, "ERR", 1);
    else
        rssi_centrado(57, "DBM", 1);

}

static int oled_rssi_mostrar(uint16_t raw, uint32_t hz)
{
    int dbm2 = 0;
    int estado = rssi_convertir(raw, &dbm2);

    static int ultimo_dbm2 = 9999;
    static int ultimo_estado = -1;
    static uint32_t ultima_frecuencia = 0;

    /* Evitar transferencias si no hay cambios. */

    if (dbm2 == ultimo_dbm2 &&
        estado == ultimo_estado &&
        hz == ultima_frecuencia)
        return 1;

    rssi_dibujar(raw, hz);

    if (!rssi_enviar_pantalla())
        return 0;

    ultimo_dbm2 = dbm2;
    ultimo_estado = estado;
    ultima_frecuencia = hz;

    return 1;
}


#define OLED_FRAGMENTO 16U
#define OLED_FRAGMENTOS 64U

static uint8_t oled_sombra[1024];
static uint8_t oled_validos[OLED_FRAGMENTOS];

static unsigned oled_cursor = OLED_FRAGMENTOS;

static void oled_sombra_iniciar(void)
{
    for (unsigned i = 0; i < 1024; i++)
        oled_sombra[i] = rssi_fb[i];

    for (unsigned i = 0; i < OLED_FRAGMENTOS; i++)
        oled_validos[i] = 1;

    oled_cursor = OLED_FRAGMENTOS;
}

/*
 * Resultado:
 *  1 = fragmento enviado
 *  0 = sin cambios pendientes
 * -1 = error de transferencia
 */


static int oled_fragmento(void)
{
    if (oled_cursor >= OLED_FRAGMENTOS)
        return 0;

    while (oled_cursor < OLED_FRAGMENTOS)
    {
        unsigned indice = oled_cursor++;
        unsigned offset = indice * OLED_FRAGMENTO;

        int cambiado = !oled_validos[indice];

        for (unsigned i = 0; i < OLED_FRAGMENTO; i++)
        {
            if (rssi_fb[offset+i] != oled_sombra[offset+i])
                cambiado = 1;
        }

        if (!cambiado)
            continue;

        unsigned pagina = offset / 128U;
        unsigned columna = offset % 128U;

        uint8_t cmd[3] = {
            (uint8_t)(0xB0U | pagina),
            (uint8_t)(columna & 0x0FU),
            (uint8_t)(0x10U | (columna >> 4))
        };

        if (!oled_comandos(cmd, 3) ||
            !oled_datos(
                &rssi_fb[offset], OLED_FRAGMENTO))
        {
            oled_validos[indice] = 0;
            return -1;
        }

        /*
         * Actualizar la sombra solamente
         * cuando el envio ha sido confirmado.
         */

        for (unsigned i = 0; i < OLED_FRAGMENTO; i++)
            oled_sombra[offset+i] = rssi_fb[offset+i];

        oled_validos[indice] = 1;

        return 1;
    }

    return 0;
}


static void adf_rx_diagnostico(uint16_t rssi, uint32_t hz)
{
    uint16_t id = adf_rx_readback(0x01C7);


    uint16_t adc = rssi & 0x007F;

    uint16_t ganancia =
        (rssi >> 7) & 0x000F;

    uart_text("\r\n=== ARIELO RX UHF ===\r\n");

    char frecuencia_texto[10];

    arielo_hz_texto(hz, frecuencia_texto);

    uart_text("FRECUENCIA_HZ=");
    uart_text(frecuencia_texto);
    uart_text("\r\n");

    uart_text("SILICON_ID=0x");
    adf_hex16(id);
    uart_text("\r\n");

    if ((id >> 4) == 0x210)
        uart_text("ADF7021_IDENTIFICACION=PASS\r\n");
    else
        uart_text("ADF7021_IDENTIFICACION=FAIL\r\n");

    uart_text("RSSI_RAW=0x");
    adf_hex16(rssi);
    uart_text("\r\n");

    uart_text("RSSI_ADC_HEX=0x");
    adf_hex16(adc);
    uart_text("\r\n");

    uart_text("RSSI_GAIN_HEX=0x");
    adf_hex16(ganancia);
    uart_text("\r\n");


    int dbm2 = 0;
    int estado = rssi_convertir(rssi, &dbm2);

    if (estado)
    {
        char texto[8];

        rssi_formato(dbm2, texto);

        uart_text("RSSI_DBM_EST=");
        uart_text(texto);
        uart_text("\r\n");
    }
    else
        uart_text("RSSI_DBM_EST=INVALIDO\r\n");

    if (estado == 2)
        uart_text("RSSI_ESTADO=SAT\r\n");
    else if (estado == 3)
        uart_text("RSSI_ESTADO=LIM\r\n");
    else if (estado == 0)
        uart_text("RSSI_ESTADO=ERROR\r\n");
    else
        uart_text("RSSI_ESTADO=NORMAL\r\n");

    uart_text("MODO_CONFIGURADO=RX\r\n");
}



#include "cos_control.h"

#define COS_LED (1UL << 15)
#define COS_FREQ_HZ 433500000UL

static void cos_init(void)
{
    /* Habilitar reloj GPIOB. */

    CRM_APB2EN |= (1UL << 3);
    (void)CRM_APB2EN;

    /* Precargar nivel bajo: LED apagado. */

    GPIOB_CLR = COS_LED;

    /* PB15 exclusivamente.
       Salida push-pull, 2 MHz. */

    GPIOB_CFGHR =
        (GPIOB_CFGHR & ~(0xFUL << 28))
        | (0x2UL << 28);
}

static void cos_escribir(int activo)
{
    if (activo)
        GPIOB_SCR = COS_LED;
    else
        GPIOB_CLR = COS_LED;
}



#include "spectrum_graph.h"

#define ESPECTRO_PAUSA_MS 5U

static uint16_t espectro_raw[ESPECTRO_PUNTOS];

/*
 * Cabecera espectral dinamica.
 * Span expresado en MHz sin perder
 * precision respecto al valor en Hz.
 *
 * Maximo: 20 caracteres.
 */

static void espectro_cabecera(void)
{
    char digitos[10];

    char titulo[21] = "RF SCAN ";

    uint32_t span =
        espectro_plan_activo.final_hz -
        espectro_plan_activo.inicio_hz;

    arielo_hz_texto(span, digitos);

    unsigned n = 8U;

    titulo[n++] = digitos[2];

    unsigned ultimo = 8U;

    while (ultimo > 2U &&
           digitos[ultimo] == '0')
        ultimo--;

    if (ultimo > 2U)
    {
        titulo[n++] = '.';

        for (unsigned i = 3U;
             i <= ultimo; i++)
            titulo[n++] = digitos[i];
    }

    titulo[n++] = ' ';
    titulo[n++] = 'M';
    titulo[n++] = 'H';
    titulo[n++] = 'Z';
    titulo[n] = '\0';

    rssi_centrado(0, titulo, 1);
}

/*
 * Escala horizontal del barrido.
 * Resolucion visual: 1 kHz.
 * Los metadatos conservan los Hz exactos.
 */

static void espectro_escala_horizontal(void)
{
    char inicio[12];
    char final[12];

    arielo_mhz_texto(
        espectro_plan_activo.inicio_hz,
        inicio
    );

    arielo_mhz_texto(
        espectro_plan_activo.final_hz,
        final
    );

    inicio[7] = '\0';
    final[7] = '\0';

    rssi_texto(26, 49, inicio, 1);
    rssi_texto(86, 49, final, 1);
}

static void espectro_dibujar(
    const struct espectro_resultado *pico
)
{
    for (unsigned i = 0; i < sizeof(rssi_fb); i++)
        rssi_fb[i] = 0;

    /* Cabecera. */

    espectro_cabecera();

    /* Escala vertical y ejes. */

    rssi_texto(0, espectro_y(-100)-3, "-50", 1);
    rssi_texto(0, espectro_y(-150)-3, "-75", 1);
    rssi_texto(0, espectro_y(-200)-3, "-100", 1);

    rssi_rect(25, 10, 1, 38);
    rssi_rect(25, 47, 103, 1);

    /* Una columna por frecuencia. */

    for (unsigned i = 0; i < ESPECTRO_PUNTOS; i++)
    {
        int dbm2 = 0;

        int estado = rssi_convertir(
            espectro_raw[i], &dbm2
        );

        if (!estado)
            continue;

        int y = espectro_y(dbm2);

        rssi_rect(
            26 + (int)i,
            y,
            1,
            47-y
        );
    }

    /* Escala horizontal. */

    espectro_escala_horizontal();

    /* Informacion del pico maximo. */

    if (pico->indice >= 0)
    {
        char frecuencia[12];
        char nivel[8];

        arielo_mhz_texto(
            espectro_hz((unsigned)pico->indice),
            frecuencia
        );

        frecuencia[7] = '\0';

        rssi_formato(pico->dbm2, nivel);

        const char *estado = "MAX";

        if (pico->estado == 2)
            estado = "SAT";

        if (pico->estado == 3)
            estado = "LIM";

        rssi_texto(0, 57, estado, 1);
        rssi_texto(24, 57, frecuencia, 1);
        rssi_texto(72, 57, nivel, 1);
    }
    else
    {
        rssi_centrado(57, "SIN DATOS", 1);
    }

    /*
     * La imagen permanece congelada
     * mientras se envian sus fragmentos.
     */

    oled_cursor = 0;
}

static void espectro_contador(unsigned n)
{
    char texto[10];

    arielo_hz_texto(n, texto);

    uart_text(texto + 6);
}

static void espectro_publicar(
    const struct espectro_resultado *pico,
    unsigned oled_ok,
    unsigned oled_fail
)
{
    char plan_hz[10];

    uart_text("ESPECTRO=101");

    uart_text(" INICIO_HZ=");

    arielo_hz_texto(
        espectro_plan_activo.inicio_hz,
        plan_hz
    );

    uart_text(plan_hz);

    uart_text(" FINAL_HZ=");

    arielo_hz_texto(
        espectro_plan_activo.final_hz,
        plan_hz
    );

    uart_text(plan_hz);

    uart_text(" PASO_HZ=");

    arielo_hz_texto(
        espectro_plan_activo.paso_hz,
        plan_hz
    );

    uart_text(plan_hz);

    uart_text(" PICO_HZ=");

    if (pico->indice >= 0)
    {
        char hz[10];
        char nivel[8];

        arielo_hz_texto(
            espectro_hz((unsigned)pico->indice),
            hz
        );

        uart_text(hz);

        rssi_formato(pico->dbm2, nivel);

        uart_text(" RSSI=");
        uart_text(nivel);

        if (pico->estado == 2)
            uart_text(" SAT");

        if (pico->estado == 3)
            uart_text(" LIM");
    }
    else
    {
        uart_text("SIN_DATOS");
    }

    uart_text(" INVALIDAS=");
    espectro_contador(pico->invalidas);

    uart_text(" OLED_TX=");
    espectro_contador(oled_ok);

    uart_text(" OLED_ERR=");
    espectro_contador(oled_fail);

    uart_text("\r\n");
}


/*
 * ARIELO RF SPECTRUM WEB
 * 01H06D - PRUEBA I2C AT32 -> ESP32
 *
 * AT32: unico maestro
 * OLED: 0x3C
 * ESP32: 0x42
 *
 * Trama: ARIELO + secuencia uint16 LE
 * Una transaccion por barrido.
 * Sin reintentos.
 */

#define WEB_I2C_ADDR 0x42U

#include "spectrum_tx_dinamico.h"

static int web_i2c_enviar(
    const uint8_t *datos,
    size_t longitud
)
{
    if (!i2c_start())
    {
        i2c_release();
        return 0;
    }

    int correcto =
        i2c_write(WEB_I2C_ADDR << 1) == 1;

    for (size_t i = 0;
         correcto && i < longitud;
         i++)
    {
        if (i2c_write(datos[i]) != 1)
            correcto = 0;
    }

    int stop = i2c_stop();

    i2c_release();

    if (!correcto || !stop)
        return 0;

    /*
     * Margen para procesamiento del
     * fragmento en el ESP32.
     */

    delay_ms(2);

    return 1;
}

static void web_i2c_espectro(
    const uint8_t *raw
)
{
    static uint16_t secuencia = 0;

    secuencia++;

    if (!spectrum_tx_send(
        secuencia,
        raw,
        &espectro_plan_activo,
        web_i2c_enviar
    ))
    {
        uart_text(
            "WEB_I2C=ESPECTRO_NO_CONFIRMADO\r\n"
        );
    }
}

/*
 * Aplicar exclusivamente entre barridos.
 */

static int rf_aplicar_configuracion(
    const config_rf_t *orden)
{
    if (!orden ||
        !espectro_plan_activo.valido ||
        !rf_banda_hw ||
        rf_banda_hw != espectro_plan_activo.banda)
    {
        return 0;
    }

    rf_plan_t candidato = {0};

    if (!rf_plan_crear(
            &candidato,
            orden->banda,
            orden->inicio_hz,
            orden->final_hz))
    {
        return 0;
    }

    /*
     * Misma banda: conservar perfil RF.
     */

    if (candidato.banda ==
        espectro_plan_activo.banda)
    {
        espectro_plan_activo = candidato;
        return 1;
    }

    /*
     * Cambio de banda:
     * suspender COS y reinicializar RX.
     */

    rf_cos_rearmar = 1;

    cos_escribir(0);

    uart_text("RF_CAMBIO_BANDA=INICIO\r\n");

    if (adf_rx_init_plan(&candidato))
    {
        espectro_plan_activo = candidato;

        uart_text(
            "RF_CAMBIO_BANDA=PROGRAMADO\r\n"
        );

        return 1;
    }

    /*
     * Fallo digital de inicializacion:
     * intentar recuperar el perfil anterior.
     */

    uart_text("RF_CAMBIO_BANDA=FAIL\r\n");

    if (adf_rx_init_plan(
            &espectro_plan_activo))
    {
        uart_text("RF_RECUPERACION=PASS\r\n");
        return 0;
    }

    ADF_GPIOC_CLR = ADF_CE;

    rf_banda_hw = 0;
    rf_plan_programacion = 0;

    uart_text("RF_RECUPERACION=FAIL\r\n");

    return 0;
}

#include "config_i2c_maestro.h"

int main(void)
{
    cos_init();
    uart_init();
    adf_gpio_init();

    uart_text(
        "\r\nARIELO RF SCANNER V1.0 - EA7JTP\r\n"
        "AT32F415 - SISTEMA OPERATIVO\r\n"
        "FIRMWARE 01H12D8 BIBANDA\r\n"
    );

    i2c_init();

    delay_ms(200);

    uart_text("\r\n=== INICIALIZACION OLED ===\r\n");
    uart_text("DIRECCION=0x3C\r\n");
    uart_text("PERFIL=SSD1306 128x64\r\n");

    if (!oled_init())
    {
        uart_text("OLED_INIT=FAIL\r\n");
    }
    else
    {
        uart_text("OLED_INIT=PASS\r\n");

        if (!oled_presentacion())
        {
            uart_text("OLED_BITMAP=FAIL\r\n");
        }
        else
        {
            uart_text("OLED_BITMAP=PASS\r\n");

            const uint8_t encender = 0xAF;

            if (oled_comandos(&encender, 1))
            {
                uart_text("OLED_DISPLAY_ON=PASS\r\n");
                uart_text("OLED_PRESENTACION_TX=PASS\r\n");
            }
            else
            {
                uart_text("OLED_DISPLAY_ON=FAIL\r\n");
            }
        }
    }

    /* Conservamos el escaner original. */

    int rx_activo = 0;

    /*
     * Crear y validar el plan antes de
     * habilitar la recepcion RF.
     */

    if (!rf_plan_inicial(
            &espectro_plan_activo))
    {
        ADF_GPIOC_CLR = ADF_CE;

        uart_text(
            "RF_PLAN_INICIAL=FAIL\r\n"
        );
    }
    else
    {
        uart_text(
            "RF_PLAN_INICIAL=PASS\r\n"
        );

        if (adf_diagnostico())
            rx_activo = adf_rx_init();
    }

    if (!rx_activo)
        uart_text("RX_BLOQUEADO\r\n");


    /* Conservar brevemente la presentacion. */

    delay_ms(1200);




    if (rx_activo)
    {
        if (!arielo_sintonizar(COS_FREQ_HZ))
        {
            ADF_GPIOC_CLR = ADF_CE;
            rx_activo = 0;
        }
    }

    if (rx_activo)
    {
        delay_ms(200);

        uint16_t inicial = adf_rx_readback(0x0147);

        if (oled_rssi_mostrar(inicial, COS_FREQ_HZ))
        {
            oled_sombra_iniciar();
            uart_text("OLED_RSSI=PASS\r\n");
        }
        else
        {
            uart_text("OLED_RSSI=FAIL\r\n");
        }

        adf_rx_diagnostico(inicial, COS_FREQ_HZ);
        i2c_scan();

        uart_text("\r\n=== RX COS TIEMPO REAL ===\r\n");
        uart_text("FRECUENCIA_HZ=433500000\r\n");
        uart_text("GPIO_COS=PB15\r\n");
        uart_text("POLARIDAD=ACTIVA_ALTA\r\n");
        uart_text("COS_ON_DBM=-70\r\n");
        uart_text("COS_OFF_DBM=-76\r\n");
        uart_text("PAUSA_SINTONIA_NOMINAL_MS=5\r\n");
        uart_text("OLED=DINAMICA_DIFERENCIAL\r\n");
        uart_text("RESINTONIZACION=SI\r\n");
        uart_text("COS_LISTO=SI\r\n");
    }


    int cos_activo = 0;

    cos_escribir(0);

    uart_text("\r\n=== ARIELO RF SPECTRUM ===\r\n");
    uart_text("INICIO_HZ=433000000\r\n");
    uart_text("FINAL_HZ=438000000\r\n");
    uart_text("PASO_HZ=50000\r\n");
    uart_text("PUNTOS=101\r\n");
    uart_text("PAUSA_MS=5\r\n");
    uart_text("RETORNO_INICIO_MS=20\r\n");
    uart_text("CONFIGURACION_TX=NO\r\n");

    while (1)
    {
        if (!rx_activo)
        {
            cos_escribir(0);
            uart_text("RX_BLOQUEADO\r\n");
            delay_ms(1000);
            continue;
        }

        unsigned oled_ok = 0;
        unsigned oled_fail = 0;

        for (unsigned i = 0;
             i < ESPECTRO_PUNTOS; i++)
        {
            if (!espectro_sintonizar(i))
            {
                ADF_GPIOC_CLR = ADF_CE;
                cos_escribir(0);
                rx_activo = 0;
                break;
            }

            /*
             * Mayor margen al retornar
             * de 438 MHz a 433 MHz.
             */

            delay_ms(
                i == 0 ? 20 : ESPECTRO_PAUSA_MS
            );

            uint16_t raw =
                adf_rx_readback(0x0147);

            espectro_raw[i] = raw;

            int siguiente =
                cos_siguiente(raw, cos_activo);

            if (siguiente != cos_activo)
            {
                cos_activo = siguiente;
                cos_escribir(cos_activo);
            }

            /*
             * Enviar un fragmento del
             * barrido anterior.
             */

            if (oled_cursor < OLED_FRAGMENTOS)
            {
                int resultado = oled_fragmento();

                if (resultado > 0)
                    oled_ok++;

                if (resultado < 0)
                    oled_fail++;
            }
        }

        if (!rx_activo)
            continue;

        struct espectro_resultado pico =
            espectro_resumir(espectro_raw);

        /*
         * Componer el nuevo espectro
         * solamente al terminar el anterior.
         */

        if (oled_cursor >= OLED_FRAGMENTOS)
            espectro_dibujar(&pico);

        espectro_publicar(
            &pico, oled_ok, oled_fail
        );

        {
            uint8_t trama_rf[TX_RAW_BYTES];

            for (unsigned i = 0;
                 i < TX_POINTS;
                 i++)
            {
                uint16_t valor =
                    (uint16_t)espectro_raw[i];

                tx_put16(
                    trama_rf + 2U*i,
                    valor
                );
            }

            web_i2c_espectro(trama_rf);
            cfg_consultar();

            if (rf_cos_rearmar)
            {
                cos_activo = 0;
                cos_escribir(0);
                rf_cos_rearmar = 0;
            }

            if (!rf_banda_hw ||
                rf_banda_hw != espectro_plan_activo.banda)
            {
                ADF_GPIOC_CLR = ADF_CE;
                cos_escribir(0);
                rx_activo = 0;
            }
        }
    }
}
