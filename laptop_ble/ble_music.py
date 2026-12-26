"""Standalone laptop -> VoiceCmd-ESP32 BLE music levels. Never imports light_control."""
import argparse,asyncio,json,math,sys,threading,time,unicodedata,wave
from array import array
SERVICE_UUID='67181a3d-4c0e-4fb0-83c0-2aef1b404000'
INPUT_UUID='67181a3d-4c0e-4fb0-83c0-2aef1b404001'
STATUS_UUID='67181a3d-4c0e-4fb0-83c0-2aef1b404002'
INFO_UUID='67181a3d-4c0e-4fb0-83c0-2aef1b404003'
VERSION=1
INFO_VERSION=2
INFO_CHUNK_BYTES=15
TITLE_BYTES=255
ARTIST_BYTES=255
PROGRESS_KIND=4
PROGRESS_UNKNOWN=255
INTERVAL=.02

def encode(mode,level):
    if type(mode) is not int or not 0<=mode<=5 or type(level) is not int or not 0<=level<=100:
        raise ValueError('mode must be 0..5 and level 0..100')
    return bytes((VERSION,mode,level))

def _utf8_field(value, maximum):
    if not isinstance(value, str):
        raise ValueError('Song title and artist must be text')
    # Keep Chinese Unicode characters; the OLED font adapter draws UTF-8.
    clean = unicodedata.normalize('NFKC', value)
    clean = ' '.join(''.join(c if c.isprintable() and c != '|' and ord(c) <= 0xFFFF
                             else '?' if ord(c) > 0xFFFF else ' ' for c in clean).split())
    if value and not clean:
        clean = '?'
    data = clean.encode('utf-8')
    if len(data) <= maximum:
        return data
    # Truncate at a Unicode character boundary, reserving the ASCII ellipsis.
    selected = bytearray()
    for char in clean:
        encoded = char.encode('utf-8')
        if len(selected) + len(encoded) > maximum - 3:
            break
        selected.extend(encoded)
    return bytes(selected) + b'...'


def song_frames(title,artist='',sequence=0):
    """V2: [version,field,sequence,total,offset,payload<=15], title then artist."""
    if type(sequence) is not int or not 0<=sequence<=255:raise ValueError('sequence must be 0..255')
    if not isinstance(title,str) or not isinstance(artist,str):raise ValueError('Song title and artist must be text')
    if not title:return [bytes((INFO_VERSION,3,sequence,0,0))]
    frames=[]
    for field,data in ((1,_utf8_field(title,TITLE_BYTES)),(2,_utf8_field(artist,ARTIST_BYTES))):
        if not data:frames.append(bytes((INFO_VERSION,field,sequence,0,0)))
        for offset in range(0,len(data),INFO_CHUNK_BYTES):
            frames.append(bytes((INFO_VERSION,field,sequence,len(data),offset))+data[offset:offset+INFO_CHUNK_BYTES])
    return frames


def progress_frame(percent, sequence):
    """V2 progress packet; 255 means the media timeline is unavailable."""
    if type(sequence) is not int or not 0<=sequence<=255:
        raise ValueError('sequence must be 0..255')
    if percent is None:
        percent=PROGRESS_UNKNOWN
    if type(percent) is not int or (not 0<=percent<=100 and percent!=PROGRESS_UNKNOWN):
        raise ValueError('progress must be 0..100 or None')
    return bytes((INFO_VERSION,PROGRESS_KIND,sequence,1,0,percent))


def parse_line(line,default_mode=0):
    if len(line)>128:raise ValueError('Input line too long')
    value=json.loads(line)
    if isinstance(value,dict):
        if set(value)-{'mode','level'} or 'level' not in value:raise ValueError('Use level or {"mode":0,"level":50}')
        mode,level=value.get('mode',default_mode),value['level']
    else:mode,level=default_mode,value
    encode(mode,level);return mode,level

def pcm_level(raw,gain=2.5):
    if not raw:return 0
    samples=array('h');samples.frombytes(raw)
    if sys.byteorder!='little':samples.byteswap()
    rms=math.sqrt(sum(x*x for x in samples)/len(samples))/32768
    return max(0,min(100,round(rms*gain*100)))

class LatestInput:
    def __init__(self,mode):self.mode=mode;self.lock=threading.Lock();self.value=None;self.sequence=0;self.done=False;self.error=None
    def read(self):
        try:
            for line in sys.stdin:
                if not line.strip():continue
                value=parse_line(line,self.mode)
                with self.lock:self.value=value;self.sequence+=1
        except (ValueError,TypeError) as error:self.error=error
        finally:self.done=True
    def snapshot(self):
        with self.lock:return self.value,self.sequence,self.done,self.error

async def send(args):
    try:from bleak import BleakClient,BleakScanner
    except ImportError:raise ValueError('Install BLE support: python -m pip install -r laptop_ble/requirements_ble.txt') from None
    device=args.address
    if not device:
        device=await BleakScanner.find_device_by_filter(lambda _,adv:SERVICE_UUID.lower() in [x.lower() for x in adv.service_uuids],timeout=10)
        if device is None:raise ValueError('VoiceCmd-ESP32 was not found')
    async with BleakClient(device) as client:
        char=client.services.get_characteristic(INPUT_UUID)
        if char is None:raise ValueError('Device does not expose the music-input characteristic')
        response='write-without-response' not in char.properties
        if response and 'write' not in char.properties:raise ValueError('Music input is not writable')
        if args.status:
            data=await client.read_gatt_char(STATUS_UUID);print('ESP status:',bytes(data).hex());return
        source=None;latest=None
        if args.wav:
            source=wave.open(args.wav,'rb')
            if source.getsampwidth()!=2 or source.getnchannels() not in (1,2):source.close();raise ValueError('WAV must be mono/stereo PCM16')
        elif args.stdin:
            latest=LatestInput(args.mode);threading.Thread(target=latest.read,daemon=True).start()
        started=time.monotonic();sequence=-1;last_mode=args.mode
        try:
            while client.is_connected:
                tick=time.monotonic()
                if source:
                    # Skip old samples after a stalled write; never catch up in bursts.
                    offset=int((tick-started)*source.getframerate())
                    if offset>=source.getnframes():break
                    source.setpos(offset);raw=source.readframes(max(1,round(source.getframerate()*INTERVAL)))
                    mode,level=args.mode,pcm_level(raw,args.gain)
                elif latest:
                    value,number,done,error=latest.snapshot()
                    if error:raise error
                    if value is None or number==sequence:
                        if done:break
                        await asyncio.sleep(INTERVAL);continue
                    mode,level=value;sequence=number
                else:
                    if tick-started>=args.duration:break
                    mode,level=args.mode,args.level
                await client.write_gatt_char(char,encode(mode,level),response=response);last_mode=mode
                await asyncio.sleep(max(0,INTERVAL-(time.monotonic()-tick)))
        finally:
            if source:source.close()
            if client.is_connected:
                try:await client.write_gatt_char(char,encode(last_mode,0),response=response)
                except Exception:pass

def parser():
    q=argparse.ArgumentParser(description=__doc__)
    q.add_argument('--address',help='ESP32 peripheral address, not the light-bar address')
    g=q.add_mutually_exclusive_group();g.add_argument('--wav',help='Follow a PCM16 WAV envelope; does not play audio');g.add_argument('--stdin',action='store_true',help='Stream integer levels or mode/level JSON lines');g.add_argument('--status',action='store_true')
    q.add_argument('--mode',type=int,default=0);q.add_argument('--level',type=int,default=0);q.add_argument('--duration',type=float,default=10);q.add_argument('--gain',type=float,default=2.5)
    return q

def main():
    args=parser().parse_args();encode(args.mode,args.level)
    if not math.isfinite(args.duration) or args.duration<=0 or not math.isfinite(args.gain) or args.gain<=0:raise ValueError('duration and gain must be finite and positive')
    asyncio.run(send(args))
if __name__=='__main__':
    try:main()
    except KeyboardInterrupt:pass
    except (ValueError,OSError) as error:print('ERROR:',error,file=sys.stderr);raise SystemExit(2)
