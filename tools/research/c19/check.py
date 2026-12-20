import hashlib, pathlib, subprocess, re, zipfile
P=pathlib.Path
root=P('build/check/Release').resolve()
marker='LDGF-C18-STEAM-PIXEL.enable'
(root/marker).write_bytes(b'C18_STEAM_PIXEL_TEST\n')
def run(*args):
    return subprocess.check_output([root/args[0],*args[1:]],cwd=root,timeout=20,text=True)
assert 'game_verified=0' in run('check.exe','host')
log=run('left4dead2.exe')
ids=re.findall(r'START role=\w+ launch=(\w+).*?game_verified=1',log)
assert len(ids)==2 and ids[0]==ids[1], log
tiles=re.findall(r'rect=4,6,8,8 .*?hex=(\w+)',log)
assert tiles==['ab'+'00'*511,'ab'+'00'*255],log
base=P('raw-base/downloads/LDGF-C16-bin.zip')
assert hashlib.sha256(base.read_bytes()).hexdigest()=='a25b144c80e2a1df89c102266d30c48fe7e9a05316ee97b1f49afa3cf59577b3'
with zipfile.ZipFile(base) as z:
    files={n:z.read(n) for n in z.namelist() if not n.endswith('/')}
del files['bin/Start-C16.cmd']
files['bin/neko/plugins/'+marker]=(root/marker).read_bytes()
for key,src in [('bin/neko/plugins/LDGFF7Stage.dll','build/f7'),('bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll','build/c03-integrated-x64')]:
    assert key in files
    data=(P(src)/'Release'/P(key).name).read_bytes()
    assert b'LDGF_C19_START' in data
    files[key]=data
    print(key,hashlib.sha256(data).hexdigest())
with zipfile.ZipFile('LDGF-C19-bin.zip','x',zipfile.ZIP_DEFLATED) as out:
    for n,v in files.items():
        assert n.startswith('bin/') and not n.endswith(('.cmd','.json')) and 'Summary' not in n
        out.writestr(n,v)
print('C19 synthetic pairing, missing parent, duplicate and incomplete tile controls passed')
