# UART Bootloader Protocol

This document describes the UART communication protocol between the host applicationa and the STM32L476RG bootloader.
The communication is based on packets. Each packet contains a start of frame, sequence number, a command identifier, a payload length, payload itself, and CRC32 checksum.
It supports synchronization, able to retrive device information, Flash erase and programming, firmware verification before running the application user code.

## 1. Packet Format
| Field   | Size          | Description                            |
|---------|---------------|----------------------------------------|
| SOF     | 2 bytes       | Start-of-frame delimiter: `AA 55`      |
| SEQ     | 1 byte        | Transaction sequence identifier        |
| CMD     | 1 byte        | Command identifier                     |
| Length  | 2 bytes       | Payload length, little-endian          |
| Payload | 0–256 bytes   | Command-specific data                  |
| CRC32   | 4 bytes       | CRC-32 checksum, little-endian         |

The maximum payload size is: `10 + Length` bytes. The maximum payload size is 256 bytes resulting in a total of 266 bytes of maximum packet size.

## 2. Command definitions
The following command identifiers are defined by the protocol

| Command   | Code          | Request Paylaod         | Description |
|---------|---------------|--------------------|----------------------------------------|
| SYNC     | 0x01       | Empty      | Synchronizes the host with the bootloader |
| GET_INFO     | 0x02       | Empty      | Retrieves device and bootloader information |
| ERASE     | 0x03       | 4 bytes      | Erases the Flash region required by the firmware image |
| WRITE     | 0x04       | 4 bytes offset + data | Programs a firmware data block |
| VERIFY     | 0x05       | 4 bytes     | Verifies the firmware image CRC32 |
| RESET     | 0x06       | Empty      | Requests execution of application |
| ACK     | 0x07       | Empty      | Positive response from bootloader |
| NACK     | 0x08       | Empty      | Negative response from bootloader |
| RETRY     | 0x09       | Empty      | retramission requested |


### 3. Normal Update Sequence

``` text
Host                         STM32 Bootloader
 |                                  |
 |----------- SYNC ---------------->|
 |<------------ ACK ----------------|
 |                                  |
 |---------- GET_INFO ------------->|
 |<------ ACK + 13-byte info -------|
 |                                  |
 |------ ERASE(image_length) ------>|
 |<------------ ACK ----------------|
 |                                  |
 |---- WRITE(offset=0, data) ------>|
 |<------------ ACK ----------------|
 |                ...               |
 |---- WRITE(next_offset, data) --->|
 |<------------ ACK ----------------|
 |                                  |
 |-------- VERIFY(image_crc) ------>|
 |<------------ ACK ----------------|
 |                                  |
 |----------- RESET --------------->|
 |<------------ ACK ----------------|
 |       Bootloader jumps to app    |
```


The update procedure consists of the following stages:
* Synchronization: The host establishes communication with the bootloader.
* Device identification: The host retrieves device information and application memory limits.
* Flash erase: The bootloader marks the update as in progress and erases the required application Flash pages.
* Firmware transfer: The host sends sequential WRITE requests until the complete image has been transferred.
* Firmware verification: The bootloader calculates and compares the firmware CRC32.
* State transition: The bootloader records BOOT_STATE_UPDATE_COMPLETED after successful verification.
* Application execution: The host requests RESET, and the bootloader transfers execution to the application after transmitting the ACK.