"""Compare native packet/profile output with captured reference interoperability vectors."""
import argparse,hashlib,json,re,subprocess
from pathlib import Path

def main():
    q=argparse.ArgumentParser();q.add_argument('--reader',required=True);q.add_argument('--output',required=True);args=q.parse_args()
    root=Path(__file__).resolve().parents[1];gold=json.loads((root/'test/native_ble/reference_vectors.json').read_text())
    call=subprocess.run([args.reader],check=True,capture_output=True,text=True)
    rows=[json.loads(line) for line in call.stdout.splitlines()]
    assert len(rows)==len(gold['cases'])==33
    text=(root/'src/bluetooth/light_bar_link.cpp').read_text()
    block=re.search(r'PROTOCOL_KEY\[0x10\]\s*=\s*\{([^}]+)\}',text).group(1)
    key=bytes(int(v,16) for v in re.findall(r'0x([0-9A-Fa-f]{2})',block))
    assert hashlib.sha256(key).hexdigest()==gold['key_sha256']
    try:
        from Crypto.Cipher import AES
    except ImportError:AES=None
    for actual,expected in zip(rows,gold['cases']):
        assert actual['command']==expected['command'] and actual['before']==expected['before']
        assert actual['desired']==expected['desired'],(actual['command'],'profile')
        assert len(actual['packets'])==len(expected['packets']),(actual['command'],'count')
        for packet,ref in zip(actual['packets'],expected['packets']):
            assert packet=={k:v for k,v in ref.items() if k!='wire_hex'},(actual['command'],packet,ref)
            if AES:
                plain=bytes.fromhex(packet['hex']);wire=AES.new(key,AES.MODE_ECB).encrypt(plain) if packet['encrypted'] else plain
                assert wire.hex()==ref['wire_hex'],actual['command']
    result=dict(profile_cases=33,packet_count=sum(len(x['packets']) for x in rows),reference_plaintext_pass=True,
                standard_aes_wire_parity=bool(AES),target_sdk_crypto_not_executed_on_host=True)
    Path(args.output).write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
if __name__=='__main__':main()
