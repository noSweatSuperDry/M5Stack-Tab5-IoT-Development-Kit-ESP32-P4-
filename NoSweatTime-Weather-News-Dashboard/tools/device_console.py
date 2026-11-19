"""Send bounded diagnostic commands; optional Wi-Fi JSON arrives only through stdin."""
import argparse
import json
from pathlib import Path
import time
import sys
import serial

parser=argparse.ArgumentParser()
parser.add_argument('--port',required=True)
parser.add_argument('--command',action='append',default=[])
parser.add_argument('--seconds',type=float,default=5)
parser.add_argument('--output')
parser.add_argument('--wifi',action='store_true')
args=parser.parse_args()
redactions=[]
commands=list(args.command)
if args.wifi:
    config=json.load(sys.stdin)
    redactions.append(config['password'])
    commands.insert(0,'wifi '+json.dumps({'ssid':config['ssid'],'password':config['password']},separators=(',',':')))
if not commands:commands=['status']
port=serial.Serial()
port.port=args.port;port.baudrate=115200;port.timeout=0.1;port.dtr=False;port.rts=False
captured=bytearray()
with port:
    for command in commands:
        port.write((command+'\n').encode())
        until=time.monotonic()+0.5
        while time.monotonic()<until:
            captured.extend(port.read(port.in_waiting or 1))
    until=time.monotonic()+args.seconds
    while time.monotonic()<until:
        captured.extend(port.read(port.in_waiting or 1))
text=captured.decode('utf-8',errors='replace')
for secret in redactions:
    if secret:text=text.replace(secret,'[REDACTED]')
text='\n'.join(line for line in text.splitlines() if not ('"password"' in line or line.startswith('wifi ')))+'\n'
if args.output:
    output=Path(args.output);output.parent.mkdir(parents=True,exist_ok=True);output.write_text(text,encoding='utf-8')
print(text,end='')
