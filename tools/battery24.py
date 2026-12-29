"""Read the battery test CSV over native USB without resetting the device."""
import argparse
import datetime
import os
import pathlib
import select
import sys
import termios
import time
import tty

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('port', help='USB serial port, as shown by pio device list')
parser.add_argument('--watch', action='store_true', help='wait for USB removal and reconnection')
args = parser.parse_args()
port = args.port
out=pathlib.Path(__file__).resolve().parents[1]/'logs'
out.mkdir(exist_ok=True)
if args.watch:
    while os.path.exists(port): time.sleep(.25)
    start=datetime.datetime.now().astimezone()
    msg=f'USB disconnected {start.isoformat()}\n24h {start+datetime.timedelta(days=1)}'
    (out/'battery24-start.txt').write_text(msg+'\n')
    print(msg,flush=True)
    while not os.path.exists(port): time.sleep(2)
    time.sleep(4)
fd=os.open(port,os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
try:
    tty.setraw(fd,termios.TCSANOW)
    time.sleep(.3)
    os.write(fd,b'L')
    buf=bytearray()
    while b'END STATUS' not in buf and select.select([fd],[],[],8)[0]:
        chunk=os.read(fd,8192)
        if not chunk: break
        buf.extend(chunk)
finally:
    os.close(fd)
data=buf.decode(errors='replace').replace('\r','')
if 'END STATUS' not in data or 'event,elapsed_ms' not in data: sys.exit('Incomplete response')
csv=data[data.index('event,elapsed_ms'):data.index('STATUS filter=')]
path=out/time.strftime('battery24-%Y%m%d-%H%M%S.csv')
path.write_text(csv)
path.with_suffix('.txt').write_text(data)
print(path, *csv.splitlines()[-3:],sep='\n')
