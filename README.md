# STM32 custom bootloader

A modular firmware bootloader developed for the STM32L476 family using only C, CMSIS and low level register access. 
The objective was to explore and implement the fundamental mechanisms of embedded bootloaders, including firmware update process, from the flash management to running the application code.
The software is designed with a layered architeture to promote modularity, reusability, protability and maintainability.

## Features
1. UART-based firmware update protocol.
2. Firmware transfer using packet-based communication
3. CRC32 integrity verification
4. Recovery mode after interrupted firmware updates

## Software Architecture
The project is divided into four main layers.
1. **Hardware Drivers** - low-level access to microcontroller peripherals.
2. **Common /Middleware** - reusable software components
3. **Services** - higher-level features built on top of lower layers.
4. **Bootloader / Application** - product-specific logic.


## Project Structure

```text
stm32-bootloader/
│
├── external/       # CMSIS submodules
├── platform/       # Startup, linker scripts and system configuration
├── drivers/        # Hardware drivers (GPIO, UART, FLASH, RCC, etc.)
├── common/         # Reusable components (Ring Buffer, CRC32, etc.)
├── services/       # Higher-level services (Firmware Update, Communication)
├── bootloader/     # Bootloader logic
├── application/    # Application firmware
├── tests/          # Unit tests
├── tools/          # Firmware updater
└── CMakeLists.txt
```

## Memory Layout
The STM32L476RG provides 1 MiB of internal Flash, organized into 512 pages each of 2 KiB. 
The memory layout reserves  dedicated regions for the bootloader, application and update metadata.
| Region       | Start Adress | End Address       |  Size |
|------------|-----|------------|------------------|
| Bootloader      | 0x08000000 | 0x08008000   | 32 KiB |
| Application       | 0x08008000  | 0x080FF800| 900 KiB |
| Update Metadata    | 0x080FF800  | 0x08100000    | 2 KiB |

The application is linked to execute from address 0x08008000. The final 2 KiB is reserved for storing firmware update information and because of this is not part of the application image.

## Firmware Update Process
The firmware update is performed over UART using a custom packet-based protocol. The update sequence is the following:
1. **SYNC** - responsible for synchronizing with the bootloader.
2. **GET_INFO** - retrieve device information and application memory information.
3. **ERASE** - validate firmware size, mark the update as in progress and erase the required application flash pages.
4. **WRITE** - transfer and program firmware data in sequential blocks.
5. **VERIFY** - calculate CRC32 over the programmed firmware and compare it with the host provided checksum.
6. **RESET** - request application execution after successful verification.

### Communication Protocol
Each packet contains the following fields

| Field       | Size |
|------------|-----|
| SOF (Start of Frame)      | 2 bytes |
| SEQ (Sequence Number)       | 1 byte  |
| CMD (Command)    | 1 byte  |
| Payload Length | 2 bytes |
| Paylaod | 0-256 bytes |
| CRC32   | 4 bytes |

The CRC32 protects the packet header fields and payload, execluding the SOF. The protocol supports ACK, NACK and duplicate packet handling.

### Boot State Management and Recovery
The bootloader uses a dedicated Flash metadata page to store persistent update information so that is maintained across resets and power cycles.
Supported states:
* BOOT_STATE_UNKNOWN
* BOOT_STATE_UPDATE_IN_PROGRESS
* BOOT_STATE_UPDATE_COMPLETED

The strategic is very simple, when the update starts, the bootloader records UPDATE_IN_PROGRESS before erasing the application flash pages.
After all firmware blocks have been programmed and CRC32 verification succeedsm, the state is set to UPDATE_COMPLETED.

If power is lost during an update, the bootloader detects the incomplete update on the next startup and remains in bootloader mode, preventing execution of a potentially corrupted application.

### Host Firmware Updater
A Python-based host tool communicates with the microcontroller through a serial interface using Pyserial.
The tool is responsible for
* Establishing communication witht the bootloader
* Retrieving microntroller information
* Sending firmware size and erase requests
* Transfering firmware in chunks
* Calculating and sending the firmware CRC
* Requesting application execution after successful verification.












## Future Improvements

* Firmware A/B slots
* Automatic rollback to a previous firmware image
* Firmware authenticity verification using digital signatures.
* Add other communication interfaces


