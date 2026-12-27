#!/usr/bin/env python3
"""
Pure-Python STM32 USART Bootloader (AN3155) CLI Flasher
Tailored for ATK STM32F103 Elite V2 (CH340G DTR/RTS auto-download circuit).
"""
import argparse
import struct
import sys
import time
import serial

ACK = 0x79
NACK = 0x1F


def xor_checksum(data: bytes) -> int:
    c = 0
    for b in data:
        c ^= b
    return c


def wait_ack(ser: serial.Serial, step: str, timeout: float = 2.0) -> None:
    ser.timeout = timeout
    resp = ser.read(1)
    if not resp:
        raise RuntimeError(f"[{step}] Timeout waiting for ACK")
    if resp[0] == NACK:
        raise RuntimeError(f"[{step}] Received NACK (0x1F)")
    if resp[0] != ACK:
        raise RuntimeError(f"[{step}] Unexpected byte: 0x{resp[0]:02X}")


def enter_bootloader(ser: serial.Serial) -> None:
    # Verified on ATK Elite V2 COM4: RTS=True (BOOT0=1), DTR False->True (reset release)
    ser.rts = True
    ser.dtr = False
    time.sleep(0.12)
    ser.dtr = True
    time.sleep(0.15)
    ser.reset_input_buffer()

    ser.write(bytes([0x7F]))
    ser.flush()
    wait_ack(ser, "SYNC 0x7F", timeout=1.0)


def go_to_app(ser: serial.Serial, base_addr: int) -> None:
    ser.write(bytes([0x21, 0xDE]))
    ser.flush()
    wait_ack(ser, "GO cmd")
    addr_bytes = struct.pack(">I", base_addr)
    ser.write(addr_bytes + bytes([xor_checksum(addr_bytes)]))
    ser.flush()
    wait_ack(ser, f"GO addr 0x{base_addr:08X}")


def reset_to_app(ser: serial.Serial, base_addr: int = 0x08000000) -> None:
    go_to_app(ser, base_addr)
    ser.rts = False
    ser.dtr = True
    time.sleep(0.05)


def get_chip_id(ser: serial.Serial) -> int:
    ser.write(bytes([0x02, 0xFD]))
    ser.flush()
    wait_ack(ser, "GET_ID cmd")
    n = ser.read(1)[0]
    pid_bytes = ser.read(n + 1)
    wait_ack(ser, "GET_ID end")
    return int.from_bytes(pid_bytes, "big")


def erase_pages(ser: serial.Serial, num_pages: int) -> None:
    # Standard Erase (0x43) for STM32F103
    ser.write(bytes([0x43, 0xBC]))
    ser.flush()
    wait_ack(ser, "ERASE cmd")

    pages = bytes([num_pages - 1] + list(range(num_pages)))
    ser.write(pages + bytes([xor_checksum(pages)]))
    ser.flush()
    wait_ack(ser, f"ERASE {num_pages} pages", timeout=5.0)


def write_memory(ser: serial.Serial, base_addr: int, data: bytes) -> None:
    total = len(data)
    offset = 0
    while offset < total:
        chunk = data[offset : offset + 256]
        # Pad to 4-byte alignment
        if len(chunk) % 4 != 0:
            chunk += b"\xFF" * (4 - (len(chunk) % 4))

        addr = base_addr + offset
        ser.write(bytes([0x31, 0xCE]))
        ser.flush()
        wait_ack(ser, f"WRITE cmd @0x{addr:08X}")

        addr_bytes = struct.pack(">I", addr)
        ser.write(addr_bytes + bytes([xor_checksum(addr_bytes)]))
        ser.flush()
        wait_ack(ser, f"WRITE addr @0x{addr:08X}")

        payload = bytes([len(chunk) - 1]) + chunk
        ser.write(payload + bytes([xor_checksum(payload)]))
        ser.flush()
        wait_ack(ser, f"WRITE data @0x{addr:08X}", timeout=3.0)

        offset += len(chunk)
        pct = min(100, int(offset * 100 / total))
        print(f"\rFlashing: {offset}/{total} bytes ({pct}%)", end="", flush=True)
    print()


def main() -> int:
    parser = argparse.ArgumentParser(description="STM32F103 CLI Serial Flasher")
    parser.add_argument("--port", default="COM4", help="Serial port (default: COM4)")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200)")
    parser.add_argument("--bin", required=True, help="Path to firmware .bin file")
    parser.add_argument("--addr", default="0x08000000", help="Flash base address")
    args = parser.parse_args()

    with open(args.bin, "rb") as f:
        fw = f.read()

    base_addr = int(args.addr, 16)
    # STM32F103ZE page size is 2KB
    num_pages = max(1, (len(fw) + 2047) // 2048)

    print(f"Opening {args.port} @ {args.baud} 8E1...")
    with serial.Serial(
        args.port,
        baudrate=args.baud,
        bytesize=serial.EIGHTBITS,
        parity=serial.PARITY_EVEN,
        stopbits=serial.STOPBITS_ONE,
        timeout=1.0,
    ) as ser:
        enter_bootloader(ser)
        pid = get_chip_id(ser)
        print(f"Connected to STM32 Bootloader! Chip PID: 0x{pid:04X}")
        print(f"Erasing {num_pages} page(s) ({num_pages * 2} KB)...")
        erase_pages(ser, num_pages)
        print(f"Writing {len(fw)} bytes to 0x{base_addr:08X}...")
        write_memory(ser, base_addr, fw)
        print("Resetting MCU to run application...")
        reset_to_app(ser)

    print("Flash completed successfully!")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as e:
        print(f"ERROR: {e}", file=sys.stderr)
        sys.exit(1)
