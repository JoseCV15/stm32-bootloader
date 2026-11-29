#include <stdint.h>
#include <stdbool.h>

#include "stm32l476xx.h"

#include "flash_config.h"
#include "app_jump.h"

typedef void (*application_entry_t)(void);

/**
 * @brief Validate the initial stack pointer from vector table
 */
static bool app_is_valid_stack_pointer(uint32_t stack_pointer)
{
    // validate sram1 and sram2
    const bool sram1 = (stack_pointer > SRAM1_START_ADDRESS) && 
                        (stack_pointer <= SRAM1_END_ADDRESS);
    const bool sram2 = (stack_pointer > SRAM2_START_ADDRESS) && 
                        (stack_pointer <= SRAM2_END_ADDRESS);
    const bool algined = ((stack_pointer & (APPLICATION_STACK_ALIGNMENT - 1U)) == 0U);

    return (sram1 || sram2) && algined;
}

/**
 * @brief Validate reset handler address
 */
static bool app_is_valid_reset_handler(uint32_t reset_handler)
{
    // Remove thumb bit
    const uint32_t handler_address = reset_handler & ~1UL;
    // Bit_0 of reset handler has to be 1
    const bool thumb_mode = (reset_handler & 1UL) != 0U;
    const bool address_valid = (handler_address >= APPLICATION_START_ADDRESS) && 
                                (handler_address < APPLICATION_END_ADDRESS);
    
    return (thumb_mode && address_valid);
}

static bool application_is_valid(void)
{
    uint32_t app_stack_pointer, app_reset_handler;

    const volatile uint32_t * const vector_table = (const volatile uint32_t*)APPLICATION_START_ADDRESS;
    
    app_stack_pointer = vector_table[0];
    app_reset_handler = vector_table[1];


    return (app_is_valid_stack_pointer(app_stack_pointer) && 
            (app_is_valid_reset_handler(app_reset_handler)));
 
}

static void app_disable_interrupts(void)
{
    uint32_t irq_count;

    __disable_irq();
    // Stop systick
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL = 0U;

    irq_count = sizeof(NVIC->ICER) / sizeof(NVIC->ICER[0]);
    for (uint32_t i = 0U; i < irq_count; i++) {
        NVIC->ICER[i] = 0xFFFFFFFFUL;
        NVIC->ICPR[i] = 0xFFFFFFFFUL;
    }

    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;

    __DSB();
    __ISB();

}

bool app_is_valid(void)
{
    return application_is_valid();
}

bool app_jump_to_application(void)
{
    uint32_t app_stack_pointer, app_reset_handler;
    application_entry_t application_entry;
    
    const volatile uint32_t * const vector_table = (volatile uint32_t*)APPLICATION_START_ADDRESS;
    app_stack_pointer = vector_table[0];
    app_reset_handler = vector_table[1];

    if (!application_is_valid()) {
        return false;
    }

    application_entry = (application_entry_t)app_reset_handler;
    
    // Disable interrupts during handover
    app_disable_interrupts();

    // Privileged thread mode and msp
    __set_CONTROL(0U);
    __set_BASEPRI(0U);
    __set_FAULTMASK(0U);

    SCB->VTOR = APPLICATION_START_ADDRESS;

    __DSB();
    __ISB();

    __set_MSP(app_stack_pointer);

    application_entry();

    while (1) {

    }
}