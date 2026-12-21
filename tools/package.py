"""Generate both install manifests from a verified ESP32 build directory."""
from pathlib import Path
import argparse, hashlib, json, re, struct, zlib

parser = argparse.ArgumentParser()
parser.add_argument("build", type=Path)
parser.add_argument("--notes", required=True, help="Short Russian changelog")
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
src = root / 'DISTILLER_Pro'
out = root / 'docs/install'
code = (src / 'DISTILLER_Pro.ino').read_text(encoding="utf-8")
version, model = [re.search(r'#define DISTILLER_'+key+r' "([^"]+)"',code)[1]
                  for key in ['FIRMWARE_VERSION','DEVICE_MODEL']]
name = 'DISTILLER-' + version.split('-')[-1]
app = (args.build / "DISTILLER_Pro.ino.bin").read_bytes()
factory = (args.build / "DISTILLER_Pro.ino.merged.bin").read_bytes()

def check(ok, message):
    if not ok:
        raise ValueError(message)

check(model=="ESP32-2432S028R" and re.fullmatch(r'V\d+\.\d+\.\d+-CYD\d+',version), "Wrong model or version")
check(app[0]==0xe9 and app[12:14]==bytes(2) and 32768<=len(app)<=0x1e0000,'Invalid ESP32 application')
check(b'DISTILLER_FW_VERSION:'+version.encode()+b'\0' in app, 'Wrong build')
check(len(factory)==0x400000 and factory[0x1000]==0xe9, 'Invalid factory image')
check(factory[0x10000:0x10000+len(app)]==app, 'app0 mismatch')
for i,offset in enumerate([0x10000,0x1f0000]):
    record=struct.unpack_from('<HBBII16s',factory,0x8040+i*32)
    check(record[:5]==(0x50aa,0,16+i,offset,0x1e0000) and record[5].rstrip(b'\0')==f'app{i}'.encode(),'Wrong OTA partition')
prefix=bytes.fromhex('1f8b08000000000002')
html=zlib.decompress(app[app.index(prefix):],31)
check(html==(src/'web_source.html').read_text(encoding="utf-8").encode(), "Outdated web page")
check(factory[0x9000:0xe000]==b'\xff'*0x5000,'Factory NVS is not blank')
sums=[]
for suffix,data in [('app',app),('factory',factory)]:
    path=out/f'{name}.{suffix}.bin'
    path.write_bytes(data)
    sums.append(hashlib.sha256(data).hexdigest()+'  '+path.name)
(out/'SHA256SUMS.txt').write_text('\n'.join(sums)+'\n', encoding='ascii')
ota=dict(board=model,version=version,file=name+'.app.bin',size=len(app),
         sha256=hashlib.sha256(app).hexdigest(),changelog=args.notes)
web=dict(name="DISTILLER PRO CYD",version=version[1:],
         builds=[dict(chipFamily='ESP32',parts=[dict(path=name+'.factory.bin',offset=0)])])
(out/'ota.json').write_text(json.dumps(ota,ensure_ascii=False,indent=2)+'\n', encoding='utf-8')
(out/'manifest.json').write_text(json.dumps(web,separators=(',',':'))+'\n', encoding='utf-8')
print(version, len(app), 'bytes,', 0x1e0000-len(app), 'bytes free')
