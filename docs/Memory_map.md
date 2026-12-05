# STM32L476RG Flash and SRAM Memory Map

## 1. Flash Overview

The project uses 1 MiB of internal Flash, from `0x08000000` to `0x080FFFFF`.

| Parameter | Value |
|---|---:|
| Total Flash | 1,048,576 bytes (1 MiB) |
| Page size | 2,048 bytes (2 KiB) |
| Total pages | 512 |
| Exclusive end address | `0x08100000` |

> **Note:** Flash bank organization depends on the `DBANK` option bit. The current erase driver assumes dual-bank mode, with 256 pages per bank. Verify the actual Option Bytes configuration before relying on the `page % 256` mapping and `BKER` bit.

## 2. Flash Regions

| Region | Pages | Start Address | End Address (Exclusive) | Size |
|---|---:|---|---|---:|
| Bootloader | 0–15 | `0x08000000` | `0x08008000` | 32 KiB |
| Application | 16–510 | `0x08008000` | `0x080FF800` | 990 KiB |
| Metadata | 511 | `0x080FF800` | `0x08100000` | 2 KiB |

Application capacity:

```text
0x080FF800 - 0x08008000 = 1,013,760 bytes (990 KiB)
```

## 3. Application Linker Configuration

The application linker script must reserve only the application region:

```ld
FLASH (rx) : ORIGIN = 0x08008000, LENGTH = 990K
```

The application vector table must be located at `0x08008000`. Before jumping to the application, the bootloader must:

- Validate the initial stack pointer and reset handler.
- Set `SCB->VTOR` to `APPLICATION_START_ADDRESS`.
- Load the application's initial MSP.
- Branch to the reset handler.

## 4. Update Metadata

Flash page 511 is reserved exclusively for persistent bootloader state.

| Parameter | Value |
|---|---|
| Base address | `0x080FF800` |
| Reserved size | 2 KiB |
| Record 0 | `0x080FF800` (16 bytes) |
| Record 1 | `0x080FF810` (16 bytes) |

Metadata structure:

\`\`\`c
typedef struct {
    uint32_t magic_number;
    uint32_t seq_number;
    uint32_t state;
    uint32_t crc;
} boot_metadata_t;
\`\`\`

The CRC covers the first 12 bytes. Each registry is validated using its magic number, state, and CRC. The  registry with the highest sequence number is selected.

Supported states:

- `BOOT_STATE_UNKNOWN`
- `BOOT_STATE_UPDATE_IN_PROGRESS`
- `BOOT_STATE_UPDATE_COMPLETED`

Metadata must only be modified through the dedicated boot-state API. Application erase operations must reject page 511.

## 5. Flash Programming

The STM32L4 Flash controller programs 64-bit double-words.

The driver enforces the following rules:

- Write addresses must be 8-byte aligned.
- Intermediate WRITE blocks must have lengths divisible by 8.
- The final partial double-word is padded with `0xFF`.
- The logical firmware length excludes padding.
- Firmware CRC verification covers only the original image bytes.
- Programming is allowed only in previously erased locations.

## 6. SRAM Regions

| Region | Start Address | Size | End Address (Exclusive) |
|---|---|---:|---|
| SRAM1 | `0x20000000` | 96 KiB | `0x20018000` |
| SRAM2 | `0x10000000` | 32 KiB | `0x10008000` |

The application's initial stack pointer must reference a valid SRAM location and satisfy 8-byte alignment.

## 7. Reference Definitions

```c
#define FLASH_BASE_ADDRESS             0x08000000UL
#define FLASH_SIZE                     (1024UL * 1024UL)
#define FLASH_PAGE_SIZE                2048UL
#define FLASH_PAGE_COUNT               512UL
#define FLASH_END_ADDRESS              (FLASH_BASE_ADDRESS + FLASH_SIZE)

#define BOOTLOADER_START_ADDRESS       FLASH_BASE_ADDRESS
#define BOOTLOADER_SIZE                (32UL * 1024UL)
#define BOOTLOADER_END_ADDRESS         (BOOTLOADER_START_ADDRESS + BOOTLOADER_SIZE)

#define APPLICATION_START_ADDRESS      BOOTLOADER_END_ADDRESS
#define UPDATE_METADATA_ADDRESS       0x080FF800UL
#define APPLICATION_END_ADDRESS       UPDATE_METADATA_ADDRESS
#define APPLICATION_SIZE              (APPLICATION_END_ADDRESS - APPLICATION_START_ADDRESS)

#define UPDATE_METADATA_SIZE           FLASH_PAGE_SIZE
#define APPLICATION_FIRST_PAGE         16UL
#define APPLICATION_LAST_PAGE          510UL
#define UPDATE_METADATA_PAGE           511UL
```

## 8. Memory Protection Rules

1. Pages 0–15 are reserved for the bootloader and must never be erased during firmware updates.
2. WRITE operations are restricted to the application region.
3. ERASE operations must only affect the required application pages.
4. Metadata can only be modified through the dedicated boot-state functions.
5. Address and length checks must prevent integer overflow; use 64-bit arithmetic where appropriate.
6. The Flash erase algorithm must match the configured `DBANK` mode.