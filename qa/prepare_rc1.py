"""Reconstruct the exact audited RC1 source from the staged, hash-checked delta.
QA branch only. Public release and original graphical assets are not replaced.
"""
import base64,gzip,hashlib,subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[1]
def sha(b): return hashlib.sha256(b).hexdigest()
def blob(b): return hashlib.sha1(f'blob {len(b)}\0'.encode()+b).hexdigest()
base={'PluginProcessor.cpp':'b0fa1e36250d79eaaedee46e77814713c08e4700','PluginProcessor.h':'a0ee688d180762b05914b91a33760df62358fd4e'}
expected={'PluginProcessor.cpp':'d67808a739e21382f2836316cf8b527f08ac23090df7d259bb71fb47184c02ca','PluginProcessor.h':'dd44a072eaf126a48987acf1c66615618a43c328a6bef6081f0084a94d55a1a6','DspSafety.h':'b43ae1dc17f154e50fd00c4ac091ee16bfdd523c15ee0f88f8ffb9522a3660d2'}
for platform in ('windows','macos'):
    d=root/platform/'Source'
    for name,want in base.items():
        p=d/name; raw=p.read_bytes(); lf=raw.replace(b'\r\n',b'\n')
        assert want in (blob(raw),blob(lf),blob(lf.replace(b'\n',b'\r\n'))), f'Original source mismatch: {p}'
        p.write_bytes(lf)
    assert not (d/'DspSafety.h').exists()
data=base64.b64decode((root/'qa/rc1.patch.gz.b64').read_text().strip(),validate=True)
assert sha(data)=='b8d881acf4257055f4f453c34a56cfde810845f3014917b4d37a7ab1e31a33d8','Patch archive integrity mismatch'
patch=root/'qa/rc1.patch'
patch.write_bytes(gzip.decompress(data))
subprocess.run(['git','-c','core.autocrlf=false','apply','--check',str(patch)],cwd=root,check=True)
subprocess.run(['git','-c','core.autocrlf=false','apply',str(patch)],cwd=root,check=True)
for name,want in expected.items():
    data=(root/'windows'/'Source'/name).read_bytes()
    assert sha(data)==want,f'Patched source mismatch: {name}'
    (root/'macos'/'Source'/name).write_bytes(data)
    print(f'RC1 source verified SHA256 {name}: {want}')
for platform in ('windows','macos'):
    p=root/platform/'CMakeLists.txt'
    s=p.read_text()
    assert s.count('VERSION 1.1.0 LANGUAGES')==1
    p.write_text(s.replace('VERSION 1.1.0 LANGUAGES','VERSION 1.1.1 LANGUAGES'))
p=root/'macos/scripts/package_macos.sh'
s=p.read_text()
assert s.count('version=1.1.0')==1
p.write_text(s.replace('version=1.1.0','version=1.1.1'))
print('Exact RC1 sources restored; build metadata bumped to 1.1.1. QA assets only.')
