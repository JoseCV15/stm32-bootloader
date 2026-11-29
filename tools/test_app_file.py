from pathlib import Path

firmware_path = (Path(__file__).parent.parent / "build" / "application" / "application.bin").resolve()
firmware_file = firmware_path.read_bytes()

print(f"Size: {len(firmware_file)} bytes")

