"""Collect device health over a requested duration; use 86400 seconds for the 24h acceptance."""
import argparse
import csv
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import time
import serial

parser=argparse.ArgumentParser()
parser.add_argument('--port',required=True)
parser.add_argument('--seconds',type=int,default=86400)
parser.add_argument('--interval',type=int,default=60)
parser.add_argument('--output',default='docs/soak.csv')
args=parser.parse_args()
output=Path(args.output);output.parent.mkdir(parents=True,exist_ok=True)
port=serial.Serial();port.port=args.port;port.baudrate=115200;port.timeout=0.25;port.dtr=False;port.rts=False
start=time.monotonic();previous_uptime=-1;samples=0;errors=[];buffer=''
columns=['utc','uptime','internal','min','psram','wifi','imu','camera','news','weather']
with port,output.open('w',newline='') as file:
    writer=csv.DictWriter(file,fieldnames=columns);writer.writeheader();next_poll=0
    while time.monotonic()-start<args.seconds:
        now=time.monotonic()
        if now>=next_poll:port.write(b'status\n');next_poll=now+args.interval
        buffer+=port.read(port.in_waiting or 1).decode(errors='replace')
        while '\n' in buffer:
            line,buffer=buffer.split('\n',1)
            if any(marker in line for marker in ('Guru Meditation','assert failed','Stack protection fault','CORRUPT HEAP','task_wdt','watchdog got triggered')):errors.append(line.strip())
            if not line.startswith('STATUS '):continue
            values=dict(re.findall(r'(\w+)=([^\s]+)',line));uptime=int(values['uptime'])
            if uptime<previous_uptime:errors.append('Unexpected reboot: uptime decreased')
            previous_uptime=uptime
            row={key:values.get(key,'') for key in columns};row['utc']=datetime.now(timezone.utc).isoformat();writer.writerow(row);file.flush();samples+=1
            print(f'Sample {samples}: uptime={uptime} internal={values["internal"]} psram={values["psram"]}',flush=True)
if samples<2:errors.append('Insufficient health samples')
report={'requested_seconds':args.seconds,'elapsed_seconds':time.monotonic()-start,'samples':samples,'errors':errors,'reset_or_panic_check_passed':not errors,'memory_trend_requires_review':True}
output.with_suffix('.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
raise SystemExit(bool(errors))
