#include <stdint.h>
#include <stdbool.h>

#include "status.h"
#include "button.h"
#include "app_jump.h"
#include "uart.h"
#include "uart_transport.h"
#include "firmware_update.h"

static void bootloader_error_handler(void)
{
    while (1) {
    }
}

static status_t bootloader_init(void)
{
    status_t status;

    status = uart_init();
    if (status != STATUS_OK) {
        return status;
    }

    protocol_transport_t transport = {
        .send = uart_transport_send,
        .receive = uart_transport_receive
    };

    return firmware_update_init(&transport);
}

static void bootloader_process(void)
{
    (void)firmware_update_process();

    if (firmware_update_reset_requested()) {
        uart_deinit(UART_ID_2);
        app_jump_to_application();

        while (1) {
        }
    }
}

int main(void)
{
    status_t status;

    status = button_init(BUTTON_USER);
    if (status != STATUS_OK) {
        bootloader_error_handler();
    }

    if (button_is_pressed(BUTTON_USER) == 0U) {
        if (app_is_valid()) {
            app_jump_to_application();
        }
    }

    status = bootloader_init();
    if (status != STATUS_OK) {
        bootloader_error_handler();
    }

    while (1) {
        bootloader_process();
    }
}