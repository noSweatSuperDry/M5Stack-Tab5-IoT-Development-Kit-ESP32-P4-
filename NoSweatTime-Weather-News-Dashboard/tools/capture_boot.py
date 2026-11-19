"""Capture a bounded USB serial boot log without leaving a monitor running."""
import argparse
from pathlib import Path
import time
import serial
from esptool.reset import HardReset

parser = argparse.ArgumentParser()
parser.add_argument('--port', required=True)
parser.add_argument('--seconds', type=int, default=30)
parser.add_argument('--output', default='docs/hardware-boot.log')
parser.add_argument('--reset', action='store_true')
args = parser.parse_args()
end = time.monotonic() + args.seconds
output = Path(args.output)
output.parent.mkdir(parents=True, exist_ok=True)
port = None
reset_pending = args.reset
with output.open('wb') as log:
    try:
        while time.monotonic() < end:
            try:
                if port is None:
                    port = serial.Serial()
                    port.port = args.port
                    port.baudrate = 115200
                    port.timeout = 0.25
                    port.dtr = False
                    port.rts = False
                    port.open()
                    if reset_pending:
                        reset_pending = False
                        HardReset(port, uses_usb=True)()
                data = port.read(port.in_waiting or 1)
            except serial.SerialException:
                if port is not None:
                    port.close()
                port = None
                time.sleep(0.25)
                continue
            if data:
                log.write(data)
                log.flush()
                print(data.decode('utf-8', errors='replace'), end='', flush=True)
    finally:
        if port is not None:
            port.close()
