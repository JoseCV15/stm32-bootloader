#include <stdint.h>
#include <stdbool.h>

#include "status.h"
#include "button.h"
#include "app_jump.h"
#include "uart.h"
#include "uart_transport.h"
#include "firmware_update.h"
#include "boot_state.h"

static void bootloader_error_handler(void)
{
    while (1) {
    }
}

static bool bootloader_should_start_application(void)
{
    boot_state_t state;

    state = boot_state_get();
    if (state == BOOT_STATE_UPDATE_IN_PROGRESS) {
        return false; // don't jump
    }

    if (button_is_pressed(BUTTON_USER) != 0U) {
        return false;
    }

    return app_is_valid();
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

    status = firmware_update_init(&transport);
    if (status != STATUS_OK) {
        uart_deinit(UART_ID_2);
        return status;
    }

    return STATUS_OK;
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

    if (bootloader_should_start_application()) {
        app_jump_to_application();

        while (1) {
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