"""C17: isolated, temporary C16 field capture. Source game is never written."""
import ctypes
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import tempfile
import time
import uuid
import zipfile

from win import Process, fixed_volumes, key, names, private_directory

BUILD = '3cbeb78a0134db3360302bb4a7c747aaecb65ccf'
GAME = 'left4dead2.exe'
HOST = 'bin/.l4d2bridge/L4D2Bridge64.exe'
F7 = 'bin/neko/plugins/LDGFF7Stage.log'
HLOG = 'bin/.l4d2bridge/HostPlugins/LDGFHost.log'
CONF = 'bin/.l4d2bridge/bridge.conf'
PROFILE = 'bin/.l4d2bridge/HostPlugins/hostplugin.ini'
FRESH = tuple(x.casefold() for x in (F7,HLOG))
# A stock local map does not need user/Workshop addons. Do not resolve their
# junctions, and leave all loader and base-game assets subject to validation.
OMIT_DIRS = {'left4dead2/addons', 'left4dead2_dlc1/addons', 'left4dead2_dlc2/addons'}
OMIT_FILES = {'left4dead2/addonlist.txt', *FRESH}
WORK_NAME=re.compile(r'LDGF-C17-Test(?:-[0-9a-f]{12})?')
REPARSE = getattr(stat,'FILE_ATTRIBUTE_REPARSE_POINT',0x400)
FLAGS = getattr(subprocess,'CREATE_NO_WINDOW',0)
MIB = 1024*1024
TAG_FIELDS = {
    'LDGF_F7_PREHUD_CONFIG': 'schema enabled',
    'LDGF_F7_INTERNAL_READY': 'hook',
    'LDGF_F7_PREHUD_HOOK': 'schema installed',
    'LDGF_F7_CONTINUOUS_CONFIG': 'schema enabled',
    'LDGF_F7_ASYNC_GPU_CONFIG': 'schema enabled',
    'LDGF_C03_PREHUD_CONFIG': 'schema enabled',
    'LDGF_C03_DISPLAY_RESIDUAL_CONFIG': 'schema enabled',
    'LDGF_C16_WINDOW_ARM': 'device generation epoch after_serial present_uid allowance',
    'LDGF_C03_PREHUD_PRESENT': 'schema device generation epoch serial present_uid ledger_matched original_present_ok d3d9_final_copy',
    'LDGF_F7_ASYNC_GPU_READY': 'schema device generation epoch serial stage_uid present_uid copy_fenced dxvk_return_fenced original_present_ok',
}

class Block(ValueError):
    def __init__(self, message, *, code=None, relative=None):
        super().__init__(message)
        self.code, self.relative = code, relative

    def local_message(self):
        return f'{self}（游戏目录内：{self.relative}）' if self.relative else str(self)

def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()

def safe(path, kind=None, *, read_source=False, relative=None):
    s = path.lstat()
    test = stat.S_ISDIR if kind == 'dir' else stat.S_ISREG if kind == 'file' else None
    if stat.S_ISLNK(s.st_mode) or getattr(s,'st_file_attributes',0)&REPARSE:
        raise Block('遇到重解析点或目录链接；未跟随链接，也未修改原游戏。',
                    code='reparse-point',relative=relative)
    if stat.S_ISREG(s.st_mode) and s.st_nlink != 1 and not read_source:
        raise Block('测试目标存在硬链接；未写入。',code='destination-hard-link',relative=relative)
    if (test and not test(s.st_mode)) or not (stat.S_ISDIR(s.st_mode) or stat.S_ISREG(s.st_mode)):
        raise Block('遇到不支持的文件类型；已安全停止。',code='unsupported-entry',relative=relative)
    return s

def roots(path):
    path = Path(os.path.abspath(path))
    for p in (*reversed(path.parents),path):
        safe(p,'dir')
    return path

def separate(a,b):
    a,b=Path(key(a.resolve())),Path(key(b.resolve()))
    if a.is_relative_to(b) or b.is_relative_to(a):
        raise Block('测试区不能和游戏目录重叠。请另选测试位置。')

def atomic(path,data):
    path.parent.mkdir(parents=True,exist_ok=True)
    if path.exists():
        safe(path,'file')
    fd, tmp = tempfile.mkstemp(prefix='.c17-',dir=path.parent)
    try:
        with os.fdopen(fd,'wb') as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp,path)
    finally:
        Path(tmp).unlink(missing_ok=True)

def state_write(path,value):
    atomic(path,(json.dumps(value,sort_keys=True)+'\n').encode())

def verified_kit(archive, dest):
    from pin import KIT_SHA
    from preflight import check_kit
    safe(archive,'file')
    if sha(archive)!=KIT_SHA:
        raise Block('采证组件 SHA-256 不符。请重新下载完整测试包。')
    with zipfile.ZipFile(archive) as z:
        # Full archive is pinned; still reject Windows aliases/traversal before extracting.
        seen=set()
        for n in z.namelist():
            if (any(p in ('','.','..') or p.endswith((' ','.')) for p in n.split('/'))
                    or '\\' in n or ':' in n or n.casefold() in seen):
                raise Block('测试包文件路径无效。')
            seen.add(n.casefold())
        z.extractall(dest)
    return check_kit(dest)

def candidates(src):
    for parent in (src,src/'bin',src/'bin/neko'):
        if not parent.is_dir():
            continue
        safe(parent,'dir')
        for p in parent.iterdir():
            n=p.name.casefold()
            if p.suffix.casefold() in ('.dll','.asi','.exe') and (
                'neko' in n or 'l4n' in n or parent==src/'bin/neko'):
                safe(p,'file',read_source=True,relative=p.relative_to(src).as_posix())
                if 0<p.stat().st_size<64*MIB:
                    with p.open('rb') as f:
                        if f.read(2)==b'MZ':
                            yield p

def scan(src):
    for here, dirs, files in os.walk(src,topdown=True,followlinks=False,
                                    onerror=lambda e: (_ for _ in ()).throw(e)):
        base=Path(here)
        safe(base,'dir',relative=base.relative_to(src).as_posix())
        dirs[:]=[x for x in dirs if (base/x).relative_to(src).as_posix().casefold() not in OMIT_DIRS]
        for c in dirs:
            p=base/c
            safe(p,'dir',relative=p.relative_to(src).as_posix())
        for c in files:
            p=base/c
            r=p.relative_to(src)
            if r.as_posix().casefold() in OMIT_FILES:
                continue
            stat_=safe(p,'file',read_source=True,relative=r.as_posix())
            yield p,r,stat_

def compatible(path):
    # The pinned Bridge creates an unquoted ANSI Host command.
    return bool(re.fullmatch(r'[A-Za-z]:[\\A-Za-z0-9_.-]+',str(path)))

def choose_storage(src, preferred, default, *, volumes=None):
    src=roots(src.resolve(strict=True))
    options=[preferred,default]
    if volumes is None:
        volumes=fixed_volumes()
    def free(parent):
        try:
            return shutil.disk_usage(parent).free
        except OSError:
            return 0
    # Measure actual copied data, not the omitted addon/workshop trees.
    required=sum(st.st_size for _,_,st in scan(src))+512*MIB
    for p in dict.fromkeys(options):
        try:
            p=Path(os.path.abspath(p))
            separate(src,p)
            if not compatible(p) or free(p.parent)<required:
                continue
            roots(p.parent)
            if p.exists():
                p=roots(p)
            else:
                private_directory(p)
            return p
        except (OSError,Block):
            pass
    # No Public directory and no ACL inheritance from a drive root.
    # Unique paths plus a user/System/Administrators-only DACL.
    for parent in sorted(volumes,key=free,reverse=True):
        try:
            roots(parent)
            p=parent/('LDGF-C17-Test-'+uuid.uuid4().hex[:12])
            separate(src,p)
            if compatible(p) and free(parent)>=required:
                return private_directory(p)
        except (OSError,Block):
            pass
    raise Block('没有找到有足够空间且可写的测试盘。请选一个有空间的本地磁盘。',
                code='no-compatible-storage')

def prepare(src, game, bundled, *, fixture=False, stop=None, notify=None):
    from preflight import CLIENT_SHA, check_game, check_destinations
    for name in (GAME,'left4dead2/bin/client.dll','bin/engine.dll'):
        try:
            p=src/name
            for q in (*reversed(p.parent.parents),p.parent):
                safe(q,'dir',relative=q.relative_to(src).as_posix() if q.is_relative_to(src) else None)
            safe(p,'file',read_source=True,relative=name)
        except FileNotFoundError:
            raise Block('所选目录不是完整的 L4D2 安装。') from None
    if not fixture:
        if sha(src/'left4dead2/bin/client.dll') != CLIENT_SHA:
            raise Block('client.dll 指纹不符；这个版本不能使用 C16 采证。')
        if not list(candidates(src)):
            raise Block('没找到 L4N/Neko 加载器。请选择已装兼容 L4N 的 L4D2。')
        if not compatible(game):
            raise Block('未找到兼容的测试副本路径；未启动游戏。',code='incompatible-storage')
    files=list(scan(src))
    total=sum(x[2].st_size for x in files)
    required=total+512*MIB
    if shutil.disk_usage(game.parent).free < required:
        raise Block(f'测试盘可用空间不足，需要约 {required/(1024**3):.1f} GiB。请另选测试位置。',
                    code='not-enough-free-space')
    game.mkdir()
    done=0
    last=0
    for p,r,scanned in files:
        if stop is not None and stop.is_set():
            raise Block('已取消，未启动游戏。',code='cancelled-copy')
        before=safe(p,'file',read_source=True,relative=r.as_posix())
        n=scanned.st_size
        if (before.st_dev,before.st_ino,before.st_size)!=(scanned.st_dev,scanned.st_ino,n):
            raise Block('游戏文件在扫描后发生变化；未启动游戏。',code='source-changed',relative=r.as_posix())
        dst=game/r
        dst.parent.mkdir(parents=True,exist_ok=True)
        # Read-only hard links are expanded into fresh normal files; no link
        # object and no shared file handle can cross into the writable copy.
        with p.open('rb') as f, dst.open('xb') as g:
            opened=os.fstat(f.fileno())
            if (opened.st_dev,opened.st_ino)!=(before.st_dev,before.st_ino):
                raise Block('游戏文件在复制前发生变化；未启动游戏。',code='source-changed',relative=r.as_posix())
            shutil.copyfileobj(f,g,length=1024*1024)
        result=safe(dst,'file',relative=r.as_posix())
        if (result.st_dev,result.st_ino)==(before.st_dev,before.st_ino) or result.st_size!=n:
            raise Block('测试副本与来源未正确隔离；未启动游戏。',code='source-changed',relative=r.as_posix())
        done+=n
        now=time.monotonic()
        if notify and total and now-last>1:
            notify(f'复制独立测试副本：{min(100,done*100//total)}%。原游戏不改动。')
            last=now
    check_destinations(game,bundled)
    if not fixture:
        return check_game(game,src)
    return False

def capture_conf(data):
    s=data.decode('utf-8-sig')
    out=[l for l in s.splitlines() if not re.match(r'^\s*server\.plugins\s*=',l,re.I)]
    return ('\n'.join(out)+'\nserver.plugins = True\n').encode()

def alterations(kit,bundled):
    data={}
    for a in sorted(bundled):
        if not a.startswith('payload/'):
            continue
        rel=a.removeprefix('payload/')
        data[rel]=(kit/a).read_bytes()
    data[CONF]=capture_conf(data[CONF])
    data[PROFILE]=(kit/'profiles/C16-capture-only.ini').read_bytes()
    return data

def overlay(run, data, *, fault=None):
    g=run/'game'
    back=run/'back'
    back.mkdir()
    entries={}
    for i,(rel,value) in enumerate(sorted(data.items())):
        p=g/rel
        for parent in reversed(p.parent.parents):
            if parent.is_relative_to(g) and parent.exists():
                safe(parent,'dir')
        if p.parent.exists():
            safe(p.parent,'dir')
        prior=None
        if p.exists() or p.is_symlink():
            safe(p,'file')
            shutil.copyfile(p,back/str(i))
            prior=sha(back/str(i))
        entries[rel]=[i,prior,hashlib.sha256(value).hexdigest()]
    state_write(run/'journal.json',{'phase':'staged','entries':entries})
    for i,(rel,value) in enumerate(sorted(data.items())):
        atomic(g/rel,value)
        if sha(g/rel)!=entries[rel][2]:
            raise Block('覆盖后文件校验失败。')
        if fault is not None and i==fault:
            raise RuntimeError('synthetic interruption')

def pinned_image(actual, expected):
    # QueryFullProcessImageName can report 8.3 aliases for exactly the same
    # isolated file. Compare canonical paths, but reject links/reparse first.
    roots(actual.parent)
    roots(expected.parent)
    safe(actual,'file')
    safe(expected,'file')
    return key(actual.resolve(strict=True))==key(expected.resolve(strict=True))


def matching_live(game):
    for _,pid,_ in names():
        try:
            p=Process(pid)
        except OSError as e:
            if getattr(e,'winerror',None)==87:
                continue
            raise
        try:
            if not p.live():
                continue
            a=p.path.resolve(strict=True)
            if Path(key(a)).is_relative_to(Path(key(game.resolve()))):
                return True
        finally:
            p.close()
    return False

def recover(run, data, *, live=matching_live, keep=False):
    roots(run)
    if not re.fullmatch('[0-9a-f]{32}',run.name):
        raise Block('测试目录标识不正确，未删除任何内容。')
    j,g=run/'journal.json',run/'game'
    safe(j,'file')
    info=json.loads(j.read_text(encoding='utf-8'))
    phase=info.get('phase')
    if phase=='clean':
        return
    if g.exists() or g.is_symlink():
        roots(g)
        if live(g):
            raise Block('测试游戏或 Host 仍在运行。正常退出后点「恢复环境」。')
    if phase=='staged':
        entries=info.get('entries',{})
        if set(entries)!=set(data):
            raise Block('恢复清单不完整，未自动清理。')
        for i,rel in enumerate(sorted(data)):
            ix,prior,installed=entries[rel]
            if ix!=i or installed!=hashlib.sha256(data[rel]).hexdigest():
                raise Block('恢复清单校验失败，未自动清理。')
            p=g/rel
            if p.parent.exists():
                roots(p.parent)
            have=None
            if p.exists() or p.is_symlink():
                safe(p,'file')
                have=sha(p)
            if have==prior:
                continue
            if have!=installed:
                raise Block('检测到测试文件被其他程序改动，保留测试副本。')
            if prior is None:
                p.unlink()
            else:
                bak=run/'back'/str(i)
                roots(bak.parent)
                safe(bak,'file')
                if sha(bak)!=prior:
                    raise Block('备份指纹不符，保留测试副本。')
                atomic(p,bak.read_bytes())
                if sha(p)!=prior:
                    raise Block('备份还原后校验不符。')
    elif phase not in ('copying','removing'):
        raise Block('恢复状态未知，未自动清理。')
    if keep:
        state_write(j,{'phase':'clean'})
        return
    state_write(j,{'phase':'removing'})
    if g.exists():
        shutil.rmtree(g)
    back=run/'back'
    if back.exists():
        roots(back)
        shutil.rmtree(back)
    state_write(j,{'phase':'clean'})

def scrub(path,start_ns):
    try:
        roots(path.parent)
        s=safe(path,'file')
    except FileNotFoundError:
        return ''
    if s.st_mtime_ns < start_ns:
        return ''
    lines=[]
    # No raw paths, user names, environment variables or unrecognized strings.
    with path.open('r',encoding='utf-8-sig',errors='replace') as f:
        text=f.read(4*MIB)
    for line in text.split('\n')[:-1]:
        tag,_,rest=line.strip().partition(' ')
        if tag not in TAG_FIELDS:
            continue
        terms=[]
        for token in rest.split():
            name,_,value=token.partition('=')
            if name in TAG_FIELDS[tag].split() and (re.fullmatch('[0-9]{1,20}',value) or
                                                    (name=='hook' and value=='postcall')):
                terms.append(name+'='+value)
        lines.append(' '.join((tag,*terms)))
    return '\n'.join(lines)+('\n' if lines else '')

def pack(out,cap,logs,result):
    out.parent.mkdir(parents=True,exist_ok=True)
    tmp=out.with_suffix('.tmp')
    with zipfile.ZipFile(tmp,'x',zipfile.ZIP_DEFLATED) as z:
        z.writestr('status.json',json.dumps(result,ensure_ascii=False,indent=2)+'\n')
        for name,content in logs.items():
            if content:
                z.writestr(name,content)
        for n in ('manifest.jsonl','f7_hdr.bin','final.bin'):
            p=cap/n
            if p.is_file():
                safe(p,'file')
                z.write(p,'C16-first/'+n)
    os.replace(tmp,out)

def wait_game(app, start_ns, game, cap, session, notify, stop, timeout=180, fixture=False):
    from export import read_live, export
    from result_gate import classify
    from trace_gate import assess
    deadline=time.monotonic()+timeout
    limit=deadline
    bound=None
    f=h=''
    rn={'state':'timeout','verified_blobs':0,'same_launch_observed':False}
    try:
        proc=Process(app.pid)
    except OSError:
        return rn | {'state':'redirect-or-game-exited'},f,h
    try:
        if proc.created_ns<start_ns or not pinned_image(proc.path,game/GAME):
            return rn | {'state':'game-path-or-launch-mismatch'},f,h
        trace='missing_startup'
        while time.monotonic()<limit:
            if stop.is_set():
                rn['state']='cancelled'
                break
            if not proc.live():
                rn['state']='redirect-or-game-exited'
                break
            if bound is not None and not bound.live():
                rn['state']='bound-host-exited'
                break
            inventory=list(names())
            if [(n,p) for n,p,_ in inventory if n==GAME and p!=app.pid]:
                rn['state']='additional-game-or-redirect'
                break
            hosts=[(p,parent) for n,p,parent in inventory if n!='left4dead2.exe']
            if len(hosts)>1 or (bound is not None and any(p!=bound.pid for p,_ in hosts)):
                rn['state']='ambiguous-host'
                break
            if bound is None and len(hosts)==1:
                pid,parent=hosts[0]
                try:
                    p=Process(pid)
                except OSError:
                    rn['state']='host-identity-unavailable'
                    break
                observed = dict(live=p.live(), expected_path=pinned_image(p.path,game/HOST),
                                new_enough=p.created_ns>=proc.created_ns, child=parent==app.pid)
                if fixture and not observed['expected_path']:
                    print('fixture-host actual:',str(p.path),'expected:',str(game/HOST))
                if not all(observed.values()):
                    p.close()
                    rn.update(state='host-path-parent-or-time-mismatch',host_identity_checks=observed)
                    break
                bound=p
            f,h=scrub(game/F7,start_ns),scrub(game/HLOG,start_ns)
            evidence=assess(f.splitlines(),h.splitlines())
            trace=evidence['state']
            if trace in ('ambiguous_window','ambiguous_startup','startup_disabled'):
                rn['state']=trace
                break
            if bound is not None and trace in ('source_receipt_logged','window_armed_only'):
                if limit==deadline:
                    limit=min(deadline,time.monotonic()+8)
                    notify('正在采样，请先别退出游戏。')
                try:
                    data=read_live(bound.pid,wait_ms=2000)
                except OSError as ex:
                    if getattr(ex,'winerror',None)!=2:
                        raise
                    rn['state']='mailbox-not-opened'
                except ValueError:
                    rn['state']='source-present-not-published'
                else:
                    if not bound.live() or not proc.live():
                        rn['state']='bound-host-or-game-ended-during-read'
                        break
                    temp=cap.with_name('current-export')
                    if temp.exists():
                        shutil.rmtree(temp)
                    export(data,temp,BUILD,session,'host-private-snapshot')
                    marker=cap.parent/'host-current.log'
                    h=scrub(game/HLOG,start_ns)
                    atomic(marker,h.encode())
                    checked=classify(temp/'manifest.jsonl',marker)
                    marker.unlink()
                    num=checked['verified_blobs']
                    state=checked['verdict']
                    if state=='pair-ready' and checked['host_log_status']!='source-receipt-matched':
                        state='pair-without-source-receipt'
                    if not cap.exists() or num>=rn['verified_blobs']:
                        if cap.exists():
                            shutil.rmtree(cap)
                        os.replace(temp,cap)
                        rn.update(state=state,verified_blobs=num,same_launch_observed=True,
                                  host_log_status=checked['host_log_status'])
                    if state in ('pair-ready','original-present-failed','host-log-conflict'):
                        break
            stop.wait(0.2)
        return rn | {'trace':trace},f,h
    finally:
        if bound is not None:
            bound.close()
        proc.close()

def collect(src, base, archive, results, notify, stop, *, fixture=False, timeout=180,
            automatic_default=None, on_storage=None, on_block=None):
    session=uuid.uuid4().hex
    out=results/f'LDGF-C17-{session}.zip'
    cap=None
    logs={}
    data=None
    run=None
    app=None
    t0=None
    result={'capture_build':BUILD,'session':session,'synthetic':fixture,
            'generated_frames_tested':False,'same_launch_observed':False}
    try:
        src=roots(src.resolve(strict=True))
        if automatic_default is not None:
            notify('正在检查临时磁盘和游戏目录，不会修改原安装。')
            base=choose_storage(src,base,automatic_default)
            if on_storage:
                on_storage(base)
        base=roots(base)
        separate(src,base)
        if list(names()):
            raise Block('请先关闭已运行的 L4D2 和 Bridge Host，再开始诊断。')
        run=base/session
        run.mkdir()
        state_write(run/'journal.json',{'phase':'copying'})
        cap=run/'capture'
        kit=run/'kit'
        bundled=verified_kit(archive,kit)
        data=alterations(kit,bundled)
        game=run/'game'
        notify('复制独立测试副本，原游戏不改动。')
        result['camera_fingerprint_matched']=prepare(src,game,bundled,fixture=fixture,stop=stop,notify=notify)
        if stop.is_set():
            raise Block('已取消，未启动游戏。')
        overlay(run,data)
        if list(names()):
            raise Block('检测到其他 L4D2 或 Bridge Host，未启动测试。')
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(('LDGF_','VK_','PYI_','_PYI_'))}
        env.update(LDGF_F7_CONTINUOUS='1',LDGF_F7_PREHUD='1',VK_LOADER_LAYERS_DISABLE='~implicit~')
        t0=time.time_ns()
        # A frozen Windows launcher must not leak its DLL search path to the game.
        import sys
        if getattr(sys,'frozen',False):
            fn=ctypes.windll.kernel32.SetDllDirectoryW
            if not fn(None):
                raise ctypes.WinError()
            try:
                app=subprocess.Popen([str(game/GAME)],cwd=game,env=env,creationflags=FLAGS)
            finally:
                fn(str(sys._MEIPASS))
        else:
            app=subprocess.Popen([str(game/GAME)],cwd=game,env=env,creationflags=FLAGS)
        notify('请进入一张本地地图；退出游戏前等本窗口提示。')
        values,f,h=wait_game(app,t0,game,cap,session,notify,stop,timeout=timeout,fixture=fixture)
        result.update(values)
        logs={'LDGFF7Stage.log':f,'LDGFHost.log':h}
    except Block as exc:
        result.update(state='blocked',reason=str(exc), blocker=exc.code)
        if on_block:
            on_block(exc.local_message())
        notify(exc.local_message())
    except Exception as exc:
        result.update(state='internal-failure',error_type=type(exc).__name__,
                      error_number=getattr(exc,'winerror',None))
        notify('诊断未完成，正在保存错误信息。')
    finally:
        if run is not None:
            if t0 is not None:
                for rel,label in ((F7,'LDGFF7Stage.log'),(HLOG,'LDGFHost.log')):
                    try:
                        logs[label]=scrub(run/'game'/rel,t0)
                    except (OSError,Block):
                        pass
            # An automatic kill is deliberately not used: wait for a normal quit.
            if app is not None and app.poll() is None:
                notify(('双侧采集通过。' if result.get('state')=='pair-ready' else '采集未完整。')+
                       '请正常退出测试游戏，让工具恢复并生成 ZIP。')
                end=time.monotonic()+90
                while app.poll() is None and time.monotonic()<end and not stop.is_set():
                    stop.wait(.3)
            try:
                for _ in range(12):
                    if not matching_live(run/'game'):
                        break
                    time.sleep(.25)
                recover(run,data or {})
                result['restoration']='restored'
            except (Block,OSError,ValueError,KeyError):
                result['restoration']='pending'
        pack(out,cap or out.parent/'not-a-capture',logs,result)
        if run is not None and result.get('restoration')=='restored':
            if cap.is_dir():
                shutil.rmtree(cap)
            if (run/'kit').is_dir():
                shutil.rmtree(run/'kit')
    return out,result

def pending(base,archive):
    roots(base)
    for run in sorted(base.iterdir()):
        if re.fullmatch('[0-9a-f]{32}',run.name) and run.is_dir():
            roots(run)
            j=run/'journal.json'
            if not j.is_file():
                continue
            safe(j,'file')
            phase=json.loads(j.read_text(encoding='utf-8')).get('phase')
            if phase=='clean':
                continue
            with tempfile.TemporaryDirectory(dir=base) as tmp:
                kit=Path(tmp)
                bundle=verified_kit(archive,kit)
                recover(run,alterations(kit,bundle))
