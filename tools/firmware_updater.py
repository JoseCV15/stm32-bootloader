import serial
import struct
import zlib
import time
from pathlib import Path

PORT = "COM3"
BR = 115200
TIMEOUT = 2
MAX_RETRIES = 3

# Protocol
packet_sof1 = 0xAA
packet_sof2 = 0x55
packet_max_paylaod = 256

cmd_sync = 0x01
cmd_get_info = 0x02
cmd_erase = 0x03
cmd_write = 0x04
cmd_verify = 0x06
cmd_reset = 0x05

cmd_ack = 0x07
cmd_nack = 0x08
cmd_retry = 0x09

write_offset_size = 4
write_max_data = packet_max_paylaod - write_offset_size
write_chunk_size = 248

APPLICATION_MAX_SIZE = 1015808

do_reset = True


def build_packet(seq, cmd, payload):
    if (len(payload) > packet_max_paylaod):
        raise ValueError("Payload too large")

    header = struct.pack("<BBH", seq, cmd, len(payload))
    crc = zlib.crc32(header + payload) & 0xFFFFFFFF;

    return (bytes([packet_sof1, packet_sof2]) + header + payload + struct.pack("<I", crc))

def read_exact(ser, size):
    data = bytearray()

    while len(data) < size:
        chunk = ser.read(size - len(data))
        if not chunk:
            raise TimeoutError("Uart timeout")
        data.extend(chunk)
    return bytes(data)

def receive_response(ser, expected_seq):
    header = read_exact(ser, 6)
    if header[0] !=  packet_sof1 or header[1] != packet_sof2:
            raise ValueError("Invalid sof")
    
    rx_seq, rx_cmd, rx_len = struct.unpack("<BBH", header[2:6])
    if rx_len > packet_max_paylaod:
        raise ValueError("Invalid response payload length")

    remaining = read_exact(ser, rx_len + 4)
    payload = remaining[:rx_len]
    rx_crc = struct.unpack("<I", remaining[rx_len:rx_len + 4])[0]
    calc_crc = zlib.crc32(header[2:] + payload) & 0xFFFFFFFF
    if rx_crc != calc_crc:
        raise ValueError("Invalid response CRC")
    if rx_seq != expected_seq:
        raise ValueError(f"Invalid response sequence: expected {expected_seq}, got {rx_seq}")

    if rx_cmd == cmd_nack:
        error_code = payload[0] if payload else None
        raise RuntimeError(f"STM32 returned NACK. Error code: {error_code}")
    if rx_cmd == cmd_retry:
        raise RuntimeError("STM32 requested packet retransmission")
    if rx_cmd != cmd_ack:
        raise ValueError(f"Unexpected response CMD: 0x{rx_cmd:02X}")

    return payload


def send_packet(ser, seq, cmd, payload):
    packet = build_packet(seq, cmd, payload)
    
    print(f"TX SEQ={seq}, CMD=0x{cmd:02X}")
    print("TX:", packet.hex(" ").upper())

    for attemp in range(MAX_RETRIES):
        try:
            ser.write(packet)
            ser.flush()

            response_payload = receive_response(ser, seq)
            print("ACK received\n")
            return response_payload
        except TimeoutError:
            print(f"Timeout: attempt {attemp + 1} / {MAX_RETRIES}")

            if attemp == MAX_RETRIES - 1:
                raise
            # Retransmit the same packet
            continue
    raise TimeoutError("No response from STM32")

def send_sync(ser, seq):
    send_packet(ser, seq, cmd_sync, b"")
    
def send_get_info(ser, seq):
    payload = send_packet(ser, seq, cmd_get_info, b"")
    if len(payload) != 13:
        raise ValueError(f"Invalid GET_INFO payload size: {len(payload)}")

    info = struct.unpack("<HHIIB", payload)
    (
        device_id,
        bootloader_version,
        application_size,
        application_start_address,
        protocol_version
    ) = info

    info_desc = {
        "device_id": device_id,
        "bootloader_version": bootloader_version,
        "application_max_size": application_size,
        "application_start": application_start_address,
        "protocol_version": protocol_version
    }
    
    print("STM32 information:")
    print(f"Device ID:              0x{device_id:03X}")
    print(f"Bootloader version:     0x{bootloader_version:04X}")
    print(f"Application size:       {application_size/1024} KB")
    print(f"Application start:      0x{application_start_address:08X}")
    print(f"Protocol version:       {protocol_version}")
    
    return info_desc

def send_erase(ser, seq, firmware_length):
    payload = struct.pack("<I", firmware_length)
    send_packet(ser, seq, cmd_erase, payload)

def send_firmware(ser, firmware, seq):
    offset = 0
    while offset < len(firmware):
        chunk = firmware[offset:offset + write_chunk_size]
        payload = struct.pack("<I", offset) + chunk
        send_packet(ser, seq, cmd_write, payload)
        offset +=len(chunk)
        seq = (seq + 1) & 0xFF
        print(f"Progress: {offset}/{len(firmware)}bytes")
    print("Firmware transfer completed")
    return seq

def send_verify(ser, firmware, seq):
    exp_crc = zlib.crc32(firmware) & 0xFFFFFFFF
    payload = struct.pack("<I", exp_crc)

    print(f"Expected CRC of firmware : 0x{exp_crc:08X}")
    send_packet(ser, seq, cmd_verify, payload)
    print("Firmware verification successful\n")

def send_reset(ser, seq):
    send_packet(ser, seq, cmd_reset, b"")
    print("RESET ACK received")

def load_firmware():
    firmware_path = (Path(__file__).parent.parent
                     / "build" / "application" / "application.bin"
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
        raise RuntimeError("Firmware exceeds application flash capacity")

    initial_sp, reset_handler = struct.unpack_from("<II", firmware, 0)

    print(f"Initial SP:    0x{initial_sp:08X}")
    print(f"Reset Handler: 0x{reset_handler:08X}")

    # STM32L476 SRAM regions
    valid_sram = (
        0x20000000 <= initial_sp <= 0x20018000 or
        0x10000000 <= initial_sp <= 0x10008000
    )

    if not valid_sram or initial_sp % 8 != 0:
        raise RuntimeError("Invalid initial stack pointer")

    if (reset_handler & 1) == 0:
        raise RuntimeError("Reset Handler Thumb bit is not set")

    reset_address = reset_handler & ~1

    if not (0x08008000 <= reset_address < 0x08100000):
        raise RuntimeError("Reset Handler is outside application Flash")
    

def main():
    firmware = load_firmware()
    get_firmware_info(firmware)

    with serial.Serial(PORT, BR, timeout=TIMEOUT) as ser:
        seq = 1

        # 1. Synchronization
        send_sync(ser, seq)
        seq = (seq + 1) & 0xFF

        # 2. Get bootloader information
        info = send_get_info(ser, seq)
        seq = (seq + 1) & 0xFF

        if info["application_start"] != 0x08008000:
            raise RuntimeError("Unexpected application start address")

        if len(firmware) > info["application_max_size"]:
            raise RuntimeError("Firmware exceeds STM32 application capacity")

        # 3. Erase application Flash
        print("Erasing application Flash...")
        send_erase(ser, seq, len(firmware))
        seq = (seq + 1) & 0xFF

        # 4. Write firmware
        print("Writing firmware...")
        seq = send_firmware(ser, firmware, seq)

        # 5. Verify firmware CRC
        send_verify(ser, firmware, seq)
        seq = (seq + 1) & 0xFF

        print("\nFirmware update completed successfully")

        # 6. Reset and jump to application
        if do_reset:
            send_reset(ser, seq)

        print("Update test completed")


if __name__ == "__main__":
    main()
