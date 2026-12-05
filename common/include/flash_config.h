#ifndef FLASH_CONFIG_H
#define FLASH_CONFIG_H

#include <stdint.h>
#include "stm32l476xx.h"

/* Flash configuration */
#define FLASH_BASE_ADDRESS             0x08000000UL
//#define FLASH_SIZE                     (1024UL * 1024UL)
#define FLASH_PAGE_SIZE                2048UL
#define FLASH_PAGE_COUNT               512UL
#define FLASH_END_ADDRESS              (FLASH_BASE_ADDRESS + FLASH_SIZE)

/* Bootloader configuration */
#define BOOTLOADER_START_ADDRESS       FLASH_BASE_ADDRESS
#define BOOTLOADER_SIZE                (32UL * 1024UL)
#define BOOTLOADER_END_ADDRESS         (BOOTLOADER_START_ADDRESS + BOOTLOADER_SIZE)

#define BOOTLOADER_FIRST_PAGE           0UL
#define BOOTLOADER_LAST_PAGE            15UL

/* Application configuration */
#define APPLICATION_START_ADDRESS      BOOTLOADER_END_ADDRESS
#define APPLICATION_FIRST_PAGE          16UL
#define APPLICATION_LAST_PAGE           510UL

/* Metadata configuration */
#define UPDATE_METADATA_ADDRESS        0x080FF800UL
#define UPDATE_METADATA_SIZE            FLASH_PAGE_SIZE
#define UPDATE_METADATA_PAGE            511UL

/* Application boundaries: end address is exclusive */
#define APPLICATION_END_ADDRESS        UPDATE_METADATA_ADDRESS
#define APPLICATION_SIZE               (APPLICATION_END_ADDRESS - APPLICATION_START_ADDRESS)
#define APPLICATION_MAX_SIZE           APPLICATION_SIZE

#define APPLICATION_PAGE_COUNT         (APPLICATION_LAST_PAGE - APPLICATION_FIRST_PAGE + 1UL)

/* Bootloader version */
#define BOOTLOADER_VERSION              0x0100U

/* Vector table */
#define APPLICATION_VT_OFFSET           BOOTLOADER_SIZE

/* SRAM configuration */
#define SRAM1_START_ADDRESS             0x20000000UL
#define SRAM1_SIZE                      0x00018000UL
#define SRAM1_END_ADDRESS               (SRAM1_START_ADDRESS + SRAM1_SIZE)

#define SRAM2_START_ADDRESS             0x10000000UL
//#define SRAM2_SIZE                      0x00008000UL
#define SRAM2_END_ADDRESS               (SRAM2_START_ADDRESS + SRAM2_SIZE)

/* Firmware validation */
#define APPLICATION_VECTOR_SIZE         8U
#define APPLICATION_STACK_ALIGNMENT     8U

#endif /* FLASH_CONFIG_H */