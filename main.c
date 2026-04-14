#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_adc/adc_oneshot.h"

// SEGMENTOS DISPLAY
#define A 13
#define B 12
#define C 14
#define D 27
#define E 26
#define F 25
#define G 33

// Control de displays
#define DISP_CENTENAS 21
#define DISP_DECENAS  22
#define DISP_UNIDADES 32

// BOTONES Y LEDS
#define S1 4   // Sentido 1
#define S2 5   // Sentido 2

#define LED_VERDE 18
#define LED_ROJO  19

// POTENCIÓMETRO
#define POT_ADC_CHANNEL ADC_CHANNEL_6   // GPIO34

// PUENTE H
#define Q1_CTRL 23   // PMOS arriba izquierda
#define Q2_PWM  16   // NMOS abajo izquierda
#define Q3_CTRL 17   // PMOS arriba derecha
#define Q4_PWM  2    // NMOS abajo derecha

// PWM
#define PWM_FREQ     5000
#define PWM_MAX_DUTY 4095  

// TIEMPOS
#define ANTIRREBOTE_MS   120
#define TIEMPO_CAMBIO_MS 300

// VARIABLES GLOBALES
adc_oneshot_unit_handle_t adc1_handle;

typedef enum {
    SENTIDO_1 = 0,
    SENTIDO_2
} sentido_t;

sentido_t sentido_actual = SENTIDO_1;

int raw = 0;
int porcentaje = 0;
int duty_pwm = 0;

// TABLA DISPLAY CÁTODO COMÚN
const int numeros[10][7] = {
    {1,1,1,1,1,1,0}, // 0
    {0,1,1,0,0,0,0}, // 1
    {1,1,0,1,1,0,1}, // 2
    {1,1,1,1,0,0,1}, // 3
    {0,1,1,0,0,1,1}, // 4
    {1,0,1,1,0,1,1}, // 5
    {1,0,1,1,1,1,1}, // 6
    {1,1,1,0,0,0,0}, // 7
    {1,1,1,1,1,1,1}, // 8
    {1,1,1,1,0,1,1}  // 9
};

// DISPLAY
void mostrar_digito(int num)
{
    gpio_set_level(A, numeros[num][0]);
    gpio_set_level(B, numeros[num][1]);
    gpio_set_level(C, numeros[num][2]);
    gpio_set_level(D, numeros[num][3]);
    gpio_set_level(E, numeros[num][4]);
    gpio_set_level(F, numeros[num][5]);
    gpio_set_level(G, numeros[num][6]);
}

void apagar_displays(void)
{
    gpio_set_level(DISP_CENTENAS, 0);
    gpio_set_level(DISP_DECENAS, 0);
    gpio_set_level(DISP_UNIDADES, 0);
}

void refrescar_display(int valor)
{
    int centenas = valor / 100;
    int decenas = (valor / 10) % 10;
    int unidades = valor % 10;

    apagar_displays();
    mostrar_digito(centenas);
    gpio_set_level(DISP_CENTENAS, 1);
    vTaskDelay(pdMS_TO_TICKS(1));

    apagar_displays();
    mostrar_digito(decenas);
    gpio_set_level(DISP_DECENAS, 1);
    vTaskDelay(pdMS_TO_TICKS(1));

    apagar_displays();
    mostrar_digito(unidades);
    gpio_set_level(DISP_UNIDADES, 1);
    vTaskDelay(pdMS_TO_TICKS(1));

    apagar_displays();
}

void mantener_display(int valor, int ciclos)
{
    for (int i = 0; i < ciclos; i++)
    {
        refrescar_display(valor);
    }
}

// LEDS
void actualizar_leds(sentido_t sentido)
{
    if (sentido == SENTIDO_1)
    {
        gpio_set_level(LED_VERDE, 1);
        gpio_set_level(LED_ROJO, 0);
    }
    else
    {
        gpio_set_level(LED_VERDE, 0);
        gpio_set_level(LED_ROJO, 1);
    }
}

// ADC
void configurar_adc(void)
{
    adc_oneshot_unit_init_cfg_t init_config = {
        .unit_id = ADC_UNIT_1
    };
    adc_oneshot_new_unit(&init_config, &adc1_handle);

    adc_oneshot_chan_cfg_t chan_config = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN_DB_12
    };
    adc_oneshot_config_channel(adc1_handle, POT_ADC_CHANNEL, &chan_config);
}

void actualizar_potenciometro(void)
{
    adc_oneshot_read(adc1_handle, POT_ADC_CHANNEL, &raw);

    if (raw < 0) raw = 0;
    if (raw > 4095) raw = 4095;

    porcentaje = (raw * 100) / 4095;
    if (porcentaje < 0) porcentaje = 0;
    if (porcentaje > 100) porcentaje = 100;

    duty_pwm = raw;
    if (duty_pwm < 0) duty_pwm = 0;
    if (duty_pwm > PWM_MAX_DUTY) duty_pwm = PWM_MAX_DUTY;
}

// PWM
void configurar_pwm(void)
{
    ledc_timer_config_t ledc_timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_12_BIT,
        .freq_hz = PWM_FREQ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&ledc_timer);

    ledc_channel_config_t ch_q2 = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = Q2_PWM,
        .duty = PWM_MAX_DUTY,
        .hpoint = 0,
    };
    ledc_channel_config(&ch_q2);

    ledc_channel_config_t ch_q4 = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_1,
        .timer_sel = LEDC_TIMER_0,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = Q4_PWM,
        .duty = PWM_MAX_DUTY,
        .hpoint = 0,
    };
    ledc_channel_config(&ch_q4);
}

void set_pwm_q2(int duty_logico)
{
    if (duty_logico < 0) duty_logico = 0;
    if (duty_logico > PWM_MAX_DUTY) duty_logico = PWM_MAX_DUTY;

    int duty_invertido = PWM_MAX_DUTY - duty_logico;

    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty_invertido);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void set_pwm_q4(int duty_logico)
{
    if (duty_logico < 0) duty_logico = 0;
    if (duty_logico > PWM_MAX_DUTY) duty_logico = PWM_MAX_DUTY;

    int duty_invertido = PWM_MAX_DUTY - duty_logico;

    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, duty_invertido);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
}

void apagar_q2(void)
{
    set_pwm_q2(0);
}

void apagar_q4(void)
{
    set_pwm_q4(0);
}

// MOTOR: PMOS: 1 = ON, 0 = OFF y NMOS: 0 = ON, 1 = OFF
void apagar_motor_total(void)
{
    gpio_set_level(Q1_CTRL, 0);
    gpio_set_level(Q3_CTRL, 0);

    apagar_q2();
    apagar_q4();
}

void aplicar_motor(void)
{
    if (sentido_actual == SENTIDO_1)
    {
        // Q1 ON, Q4 ON
        // Q2 OFF, Q3 OFF
        gpio_set_level(Q3_CTRL, 0);
        apagar_q2();

        gpio_set_level(Q1_CTRL, 1);
        set_pwm_q4(duty_pwm);
    }
    else
    {
        // Q3 ON, Q2 ON
        // Q1 OFF, Q4 OFF
        gpio_set_level(Q1_CTRL, 0);
        apagar_q4();

        gpio_set_level(Q3_CTRL, 1);
        set_pwm_q2(duty_pwm);
    }
}

void cambiar_sentido_seguro(sentido_t nuevo_sentido)
{
    if (nuevo_sentido == sentido_actual)
        return;

    apagar_motor_total();

    for (int i = 0; i < TIEMPO_CAMBIO_MS / 3; i++)
    {
        refrescar_display(porcentaje);
    }

    sentido_actual = nuevo_sentido;
    actualizar_leds(sentido_actual);
    aplicar_motor();
}

// MAIN
void app_main(void)
{
    gpio_config_t seg_cfg = {
        .pin_bit_mask = (1ULL << A) | (1ULL << B) | (1ULL << C) |
                        (1ULL << D) | (1ULL << E) | (1ULL << F) | (1ULL << G),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&seg_cfg);

    gpio_config_t disp_cfg = {
        .pin_bit_mask = (1ULL << DISP_CENTENAS) |
                        (1ULL << DISP_DECENAS)  |
                        (1ULL << DISP_UNIDADES),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&disp_cfg);

    gpio_config_t btn_cfg = {
        .pin_bit_mask = (1ULL << S1) | (1ULL << S2),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&btn_cfg);

    gpio_config_t out_cfg = {
        .pin_bit_mask = (1ULL << LED_VERDE) | (1ULL << LED_ROJO) |
                        (1ULL << Q1_CTRL) | (1ULL << Q3_CTRL),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&out_cfg);

    configurar_adc();
    configurar_pwm();

    sentido_actual = SENTIDO_1;
    actualizar_leds(sentido_actual);
    apagar_motor_total();

    while (1)
    {
        actualizar_potenciometro();

        mantener_display(porcentaje, 20);

        if (gpio_get_level(S1) == 0)
        {
            cambiar_sentido_seguro(SENTIDO_1);

            for (int i = 0; i < ANTIRREBOTE_MS / 3; i++)
            {
                refrescar_display(porcentaje);
            }

            while (gpio_get_level(S1) == 0)
            {
                refrescar_display(porcentaje);
            }
        }

        if (gpio_get_level(S2) == 0)
        {
            cambiar_sentido_seguro(SENTIDO_2);

            for (int i = 0; i < ANTIRREBOTE_MS / 3; i++)
            {
                refrescar_display(porcentaje);
            }

            while (gpio_get_level(S2) == 0)
            {
                refrescar_display(porcentaje);
            }
        }

        aplicar_motor();
    }
}
 
