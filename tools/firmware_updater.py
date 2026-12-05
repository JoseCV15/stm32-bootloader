
import serial
import struct
import zlib
from pathlib import Path


# ---------------------------------------------------------------------------
# Configuration
# ---------------------------------------------------------------------------

PORT = "COM3"
BR = 115200
TIMEOUT = 2
MAX_RETRIES = 3

# STM32L476 application Flash layout
APPLICATION_START_ADDRESS = 0x08008000
APPLICATION_END_ADDRESS = 0x080FF800  # Exclusive
APPLICATION_MAX_SIZE = APPLICATION_END_ADDRESS - APPLICATION_START_ADDRESS

# Protocol
PACKET_SOF1 = 0xAA
PACKET_SOF2 = 0x55
PACKET_MAX_PAYLOAD = 256

CMD_SYNC = 0x01
CMD_GET_INFO = 0x02
CMD_ERASE = 0x03
CMD_WRITE = 0x04
CMD_RESET = 0x05
CMD_VERIFY = 0x06

CMD_ACK = 0x07
CMD_NACK = 0x08
CMD_RETRY = 0x09

WRITE_OFFSET_SIZE = 4
WRITE_MAX_DATA = PACKET_MAX_PAYLOAD - WRITE_OFFSET_SIZE

# Multiple of 8 bytes for STM32L4 double-word programming.
WRITE_CHUNK_SIZE = 248

DO_RESET = True


# ---------------------------------------------------------------------------
# Packet handling
# ---------------------------------------------------------------------------

def build_packet(seq, cmd, payload):

    if len(payload) > PACKET_MAX_PAYLOAD:
        raise ValueError("Payload too large")

    header = struct.pack("<BBH", seq, cmd, len(payload))

    crc = zlib.crc32(header + payload) & 0xFFFFFFFF

    return (
        bytes([PACKET_SOF1, PACKET_SOF2])
        + header
        + payload
        + struct.pack("<I", crc)
    )


def read_exact(ser, size):

    data = bytearray()

    while len(data) < size:

        chunk = ser.read(size - len(data))

        if not chunk:
            raise TimeoutError("UART timeout")

        data.extend(chunk)

    return bytes(data)


def receive_response(ser, expected_seq):

    header = read_exact(ser, 6)

    if header[0] != PACKET_SOF1 or header[1] != PACKET_SOF2:
        raise ValueError("Invalid SOF")

    rx_seq, rx_cmd, rx_len = struct.unpack("<BBH", header[2:6])

    if rx_len > PACKET_MAX_PAYLOAD:
        raise ValueError("Invalid response payload length")

    remaining = read_exact(ser, rx_len + 4)

    payload = remaining[:rx_len]

    rx_crc = struct.unpack(
        "<I",
        remaining[rx_len:rx_len + 4]
    )[0]

    calc_crc = zlib.crc32(header[2:] + payload) & 0xFFFFFFFF

    if rx_crc != calc_crc:
        raise ValueError("Invalid response CRC")

    if rx_seq != expected_seq:
        raise ValueError(
            f"Invalid response sequence: expected {expected_seq}, got {rx_seq}"
        )

    if rx_cmd == CMD_NACK:

        error_code = payload[0] if payload else None

        raise RuntimeError(
            f"STM32 returned NACK. Error code: {error_code}"
        )

    if rx_cmd == CMD_RETRY:
        raise RuntimeError("STM32 requested packet retransmission")

    if rx_cmd != CMD_ACK:
        raise ValueError(f"Unexpected response CMD: 0x{rx_cmd:02X}")

    return payload


def send_packet(ser, seq, cmd, payload):

    packet = build_packet(seq, cmd, payload)

    print(f"TX SEQ={seq}, CMD=0x{cmd:02X}")

    for attempt in range(MAX_RETRIES):

        try:

            ser.write(packet)
            ser.flush()

            response_payload = receive_response(ser, seq)

            print("ACK received\n")

            return response_payload

        except TimeoutError:

            print(
                f"Timeout: attempt {attempt + 1}/{MAX_RETRIES}"
            )

            if attempt == MAX_RETRIES - 1:
                raise

            # Retransmit the same packet with the same sequence number.
            # The STM32 protocol manager should handle duplicates.

    raise TimeoutError("No response from STM32")


# ---------------------------------------------------------------------------
# Bootloader commands
# ---------------------------------------------------------------------------

def send_sync(ser, seq):

    send_packet(ser, seq, CMD_SYNC, b"")


def send_get_info(ser, seq):

    payload = send_packet(ser, seq, CMD_GET_INFO, b"")

    if len(payload) != 13:
        raise ValueError(
            f"Invalid GET_INFO payload size: {len(payload)}"
        )

    (
        device_id,
        bootloader_version,
        application_size,
        application_start_address,
        protocol_version
    ) = struct.unpack("<HHIIB", payload)

    info = {
        "device_id": device_id,
        "bootloader_version": bootloader_version,
        "application_max_size": application_size,
        "application_start": application_start_address,
        "protocol_version": protocol_version
    }

    print("STM32 information:")
    print(f"Device ID:          0x{device_id:03X}")
    print(f"Bootloader version: 0x{bootloader_version:04X}")
    print(f"Application size:   {application_size / 1024:.1f} KB")
    print(f"Application start:  0x{application_start_address:08X}")
    print(f"Protocol version:   {protocol_version}")

    return info


def send_erase(ser, seq, firmware_length):

    payload = struct.pack("<I", firmware_length)

    send_packet(ser, seq, CMD_ERASE, payload)


def send_firmware(ser, firmware, seq):

    offset = 0

    while offset < len(firmware):

        chunk = firmware[offset:offset + WRITE_CHUNK_SIZE]

        payload = struct.pack("<I", offset) + chunk

        send_packet(ser, seq, CMD_WRITE, payload)

        offset += len(chunk)

        seq = (seq + 1) & 0xFF

        print(
            f"Progress: {offset}/{len(firmware)} bytes "
            f"({100 * offset / len(firmware):.1f}%)"
        )

    print("Firmware transfer completed")

    return seq


def send_verify(ser, firmware, seq):

    expected_crc = zlib.crc32(firmware) & 0xFFFFFFFF

    payload = struct.pack("<I", expected_crc)

    print(f"Expected firmware CRC: 0x{expected_crc:08X}")

    send_packet(ser, seq, CMD_VERIFY, payload)

    print("Firmware verification successful\n")


def send_reset(ser, seq):

    send_packet(ser, seq, CMD_RESET, b"")

    print("RESET ACK received")


# ---------------------------------------------------------------------------
# Firmware validation
# ---------------------------------------------------------------------------

def load_firmware():

    firmware_path = (
        Path(__file__).parent.parent
        / "build"
        / "application"
        / "application.bin"
    )

    if not firmware_path.is_file():
        raise FileNotFoundError(
            f"Firmware file not found: {firmware_path}"
        )

    firmware = firmware_path.read_bytes()

    if not firmware:
        raise RuntimeError("Firmware file is empty")

    return firmware


def get_firmware_info(firmware):

    if len(firmware) < 8:
        raise RuntimeError("Firmware is too small")

    print(f"Firmware size: {len(firmware)} bytes")

    if len(firmware) > APPLICATION_MAX_SIZE:
        raise RuntimeError(
            "Firmware exceeds application Flash capacity"
        )

    initial_sp, reset_handler = struct.unpack_from(
        "<II",
        firmware,
        0
    )

    print(f"Initial SP:    0x{initial_sp:08X}")
    print(f"Reset Handler: 0x{reset_handler:08X}")

    # STM32L476 SRAM regions
    valid_sram = (
        0x20000000 <= initial_sp <= 0x20018000
        or
        0x10000000 <= initial_sp <= 0x10008000
    )

    if not valid_sram or initial_sp % 8 != 0:
        raise RuntimeError("Invalid initial stack pointer")

    if (reset_handler & 1) == 0:
        raise RuntimeError("Reset Handler Thumb bit is not set")

    reset_address = reset_handler & ~1

    if not (
        APPLICATION_START_ADDRESS
        <= reset_address
        < APPLICATION_END_ADDRESS
    ):
        raise RuntimeError(
            "Reset Handler is outside application Flash"
        )


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main():

    firmware = load_firmware()

    get_firmware_info(firmware)

    with serial.Serial(PORT, BR, timeout=TIMEOUT) as ser:

        seq = 1

        # 1. Synchronization
        print("Synchronizing with bootloader...")

        send_sync(ser, seq)
        seq = (seq + 1) & 0xFF

        # 2. Get bootloader information
        print("Reading bootloader information...")

        info = send_get_info(ser, seq)
        seq = (seq + 1) & 0xFF

        # 3. Check application memory layout
        if info["application_start"] != APPLICATION_START_ADDRESS:
            raise RuntimeError(
                "Unexpected application start address"
            )

        if info["application_max_size"] != APPLICATION_MAX_SIZE:
            raise RuntimeError(
                "Unexpected application Flash capacity. "
                f"Expected {APPLICATION_MAX_SIZE}, "
                f"received {info['application_max_size']}"
            )

        if len(firmware) > info["application_max_size"]:
            raise RuntimeError(
                "Firmware exceeds STM32 application capacity"
            )

        # 4. Erase application Flash
        # STM32 writes UPDATE_IN_PROGRESS to metadata first.
        print("Starting firmware update...")
        print("Erasing application Flash...")

        send_erase(ser, seq, len(firmware))
        seq = (seq + 1) & 0xFF

        # 5. Write firmware
        print("Writing firmware...")

        seq = send_firmware(ser, firmware, seq)

        # 6. Verify firmware
        # STM32 writes UPDATE_COMPLETED to metadata after CRC success.
        print("Verifying firmware...")

        send_verify(ser, firmware, seq)
        seq = (seq + 1) & 0xFF

        print("\nFirmware update completed successfully")

        # 7. Reset and jump to application
        if DO_RESET:

            print("Resetting into application...")

            send_reset(ser, seq)

        print("Update test completed")


if __name__ == "__main__":

    try:
        main()

    except Exception as error:

        print(f"\nFirmware update failed: {error}")
        raise
