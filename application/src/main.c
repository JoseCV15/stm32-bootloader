#include <stdint.h>
#include <stdbool.h>

#include "rcc.h"
#include "systick.h"
#include "uart.h"
#include "status.h"
#include "led.h"
#include "timer.h"

#define LED_BLINK_PERIOD_MS    500U
#define UART_MSG_PERIOD_MS     2000U

// Onboard LED: PA5
static led_t led_onboard = {
    .port = GPIO_PORT_A,
    .pin = GPIO_PIN_5,
    .polarity = true
};

// Application state
typedef struct {
    timer_t led_timer;
    timer_t uart_timer;
    uint8_t received_byte;
} application_t;

static application_t app;

// Initialize application peripherals
static status_t application_init(void)
{
    status_t status;

    systick_init(1000U);

    led_init(&led_onboard);
    led_off(&led_onboard);

    status = uart_init();
    if (status != STATUS_OK) {
        return status;
    }

    status = timer_init(&app.led_timer, LED_BLINK_PERIOD_MS, TIMER_PERIODIC_MODE);
    if (status != STATUS_OK) {
        return status;
    }

    status = timer_init(&app.uart_timer, UART_MSG_PERIOD_MS, TIMER_PERIODIC_MODE);
    if (status != STATUS_OK) {
        return status;
    }

    status = timer_start(&app.led_timer);
    if (status != STATUS_OK) {
        return status;
    }

    status = timer_start(&app.uart_timer);
    if (status != STATUS_OK) {
        return status;
    }

    return STATUS_OK;

}

// Application error handler
static void application_error_handler(void)
{
    led_on(&led_onboard);
    while (1) {}
}

// LED task
static void application_led_task(void)
{
    if (timer_is_expired(&app.led_timer)) {
        led_toggle(&led_onboard);
    }
}

// UART periodic message tasks
static void application_uart_message_task(void)
{
    if (timer_is_expired(&app.uart_timer)) {
        uart_send_string(UART_ID_2, "STM32L4 Application Running\r\n");
    }
}

// UART echo task
static void application_uart_echo_task(void)
{
    if(uart_receive_byte(UART_ID_2, &app.received_byte) == STATUS_OK) {
        uart_send_byte(UART_ID_2, app.received_byte + 1U);
    }
}


int main()
{
    status_t status;

    status = application_init();
    if (status != STATUS_OK) {
        application_error_handler();
    }

    uart_send_string(UART_ID_2, "\r\nApplication started successfully!\r\n");

    while (1) {

        application_led_task();

        application_uart_message_task();

        application_uart_echo_task();

    }
   

}