"""Request three USB test exposures, 60 seconds apart, on the battery24 build."""
import serial,sys,time,zlib,datetime,pathlib
out=pathlib.Path(sys.argv[2])
def until(prefix):
    for _ in range(100):
        line=dev.readline()
        if not line: raise TimeoutError(prefix)
        print(line.decode(errors='replace').strip(),flush=True)
        if line.startswith(prefix): return line
with serial.Serial(sys.argv[1],115200,timeout=8) as dev:
    time.sleep(1)
    dev.reset_input_buffer()
    dev.write(b'?')
    until(b'BATTERY24 running=0 usb=1')
    assert b'mounted=1 interval=60 upload=0' in until(b'STATUS ')
    until(b'PHOTO_MODE=hd')
    until(b'END STATUS')
    start=time.monotonic()
    for i in range(3):
        time.sleep(max(0,start+i*60-time.monotonic()))
        print(datetime.datetime.now().isoformat(),flush=True)
        dev.write(b'T')
        _,size,crc,pid,q,awb,sharp=until(b'PHOTO ').split()
        data=dev.read(int(size))
        assert len(data)==int(size) and zlib.crc32(data)==int(crc,16)
        assert data.startswith(b'\xff\xd8') and data.endswith(b'\xff\xd9')
        (out/f'hd{i+1}.jpg').write_bytes(data)
        until(b'capture saved')
    dev.write(b'?')
    until(b'END STATUS')
