import os, pathlib, shutil, struct, subprocess, sys, tempfile, time
from hashlib import sha256

fixture=pathlib.Path(sys.argv[1]).resolve()
exact=pathlib.Path(__file__).with_name('Start-C16.cmd')
assert sha256(exact.read_bytes()).hexdigest()==sys.argv[2]
for case, n in (('success',2),('partial',1)):
    with tempfile.TemporaryDirectory(prefix='c16-bin-verification-') as d:
        root=pathlib.Path(d).resolve()
        bin_=root/'bin'
        host=bin_/'.l4d2bridge'
        host.mkdir(parents=True)
        shutil.copyfile(fixture,root/'left4dead2.exe')
        shutil.copyfile(fixture,host/'L4D2Bridge64.exe')
        shutil.copyfile(exact,bin_/'Start-C16.cmd')
        done=subprocess.run(['cmd.exe','/d','/c',str(bin_/'Start-C16.cmd')],
                            cwd=root,env={**os.environ,'C17_FIXTURE_MODE':case},
                            input='\n',text=True,capture_output=True,timeout=28)
        m=list(bin_.glob('C16-*.bin'))
        assert len(m)==1,(case,done.returncode,done.stdout,done.stderr)
        blob=m[0].read_bytes()
        assert len(blob)==1136 and struct.unpack_from('<i5IQ',blob)==(1,1,2,7,30,31,4)
        assert sum(struct.unpack_from('<i',blob,i)[0]==1 for i in (32,584))==n,(case,done.stdout,done.stderr)
        print(f'{case}: exact shipped cmd wrote {n} published rows')
        # The script intentionally leaves the game running until the user quits.
        # Controlled emulator exits naturally; allow the fixture to release Windows file handles.
        time.sleep(4)
