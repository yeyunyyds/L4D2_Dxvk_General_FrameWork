from pathlib import Path
import sys,tempfile,zipfile
from verify_install import check_disk, host_log, HOST, PROFILE, CONF, START
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp); kit=Path(sys.argv[1]); root=p/'game'; log=p/'host.log'
 with zipfile.ZipFile(kit) as z:
  for name in z.namelist():
   if name.startswith('payload/bin/'):
    dest=root/name.removeprefix('payload/'); dest.parent.mkdir(parents=True,exist_ok=True); dest.write_bytes(z.read(name))
  (root/PROFILE).write_bytes(z.read('profiles/C16-capture-only.ini'))
 (root/CONF).write_text('server.plugins = True\nother=retained\n')
 assert set(check_disk(root,kit).values())=={'ok'}
 (root/HOST).write_bytes(b'old DLL')
 (root/CONF).write_text('server.plugins = True\nserver.plugins = False\n')
 a=check_disk(root,kit)
 assert a[HOST]=='wrong-bytes' and a[CONF]=='plugins-not-uniquely-enabled'
 log.write_text('LDGF_F7_SDK_OFFSCREEN official_fsr3=1 private_output=1 generated_present=0\n')
 assert host_log(log)['state']=='host-log-does-not-show-c16-config' and host_log(log)['legacy_or_separate_offscreen_sdk_evidence']
 log.write_text(''.join(k+' enabled=1\n' for k in START))
 assert host_log(log)['state']=='c16-config-ready-not-armed'
 with log.open('a') as f: f.write('LDGF_C16_WINDOW_ARM device=2\n')
 assert host_log(log)['state']=='c16-window-observed' and not host_log(log)['pixels_verified']
 print('PASS: exact C16 footprint, old Host, duplicate override, separate SDK log, configured-not-armed and armed-without-pixels.')
