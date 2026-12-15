"""Chinese Windows UI for a single C17 capture."""
import ctypes
from pathlib import Path
import os
import queue
import sys
import tempfile
import threading
import tkinter as tk
from tkinter import filedialog, ttk

from core import Block, WORK_NAME, collect, pending, roots, state_write, verified_kit
from win import close, mutex, steam_roots, wait, release

EXE_DIR=Path(sys.executable).parent
KIT=(Path(getattr(sys,'_MEIPASS',Path(__file__).parent))/'C16.zip')
STATE=Path(os.environ.get('LOCALAPPDATA',tempfile.gettempdir()))/'LDGF-C17'

def ensure(path):
    roots(path.parent)
    path.mkdir(exist_ok=True)
    return roots(path)

def frozen_check(target):
    """Verifies the production frozen entry point and actual Tk without launching a game."""
    import hashlib
    import json
    import struct
    from export import PAGE, HEADER, export
    from result_gate import classify
    assert sys.frozen and sys.platform=='win32'
    bundled=Path(sys._MEIPASS)
    assert Path(sys.prefix).resolve()==bundled.resolve()
    assert (bundled/'python311.dll').is_file()
    with tempfile.TemporaryDirectory() as t:
        p=Path(t)
        verified_kit(KIT,p/'kit')
        b=bytearray(PAGE)
        HEADER.pack_into(b,0,1,1,2,7,30,31,4)
        for i in range(2):
            off=HEADER.size+i*552
            struct.pack_into('<10I',b,off,1,64,64,97 if i==0 else 44,32+i,0,0,64,64,1)
        export(b,p/'out','3cbeb78a0134db3360302bb4a7c747aaecb65ccf','offline','synthetic')
        assert classify(p/'out/manifest.jsonl')['verdict']=='synthetic-pair'
    ui=tk.Tk()
    ui.withdraw()
    ui.update()
    ui.destroy()
    target.write_text(json.dumps({'frozen':True,'python_dll':Path(sys._base_executable).name,
                                  'payload_sha256':hashlib.sha256(KIT.read_bytes()).hexdigest(),
                                  'synthetic_pair':True,'gui_started':True,'runtime_bundled':True}),encoding='utf-8')

def launch_gui():
    import json
    startdir=ensure(STATE)
    results=ensure(startdir/'results')
    default=ensure(startdir/'work')
    root=tk.Tk()
    root.title('LDGF 一键诊断 · C17')
    root.minsize(630,300)
    area=ttk.Frame(root,padding=20)
    area.pack(expand=True,fill='both')
    style=ttk.Style(root)
    style.configure('.',font=('Microsoft YaHei UI',10))
    ttk.Label(area,text='LDGF 一键诊断',font=('Microsoft YaHei UI',16,'bold')).grid(row=0,columnspan=3,sticky='w')
    choices=steam_roots()
    src=tk.StringVar(value=str(choices[0]) if len(choices)==1 else '')
    chosen=tk.StringVar(value=str(default))
    try:
        config=json.loads((startdir/'prefs.json').read_text(encoding='utf-8'))
        p=Path(config['test_base'])
        if p!=default and WORK_NAME.fullmatch(p.name):
            chosen.set(str(roots(p)))
    except (OSError,ValueError,KeyError):
        pass
    status=tk.StringVar(value='请选择已装兼容 L4N 的游戏目录。只采样，不开启插帧。')
    box=ttk.Combobox(area,textvariable=src,values=[str(p) for p in choices],width=42,state='readonly')
    target=ttk.Entry(area,textvariable=chosen,width=42,state='readonly')
    box.grid(row=1,column=1,sticky='ew',pady=8)
    target.grid(row=2,column=1,sticky='ew',pady=8)
    ttk.Label(area,text='游戏来源').grid(row=1,column=0,sticky='w',padx=(0,8))
    ttk.Label(area,text='测试副本位置').grid(row=2,column=0,sticky='w',padx=(0,8))
    messages=queue.Queue()
    stopper=threading.Event()
    active=False
    closing=False
    has_recovery=False

    def change_src():
        p=filedialog.askdirectory(parent=root,title='选择包含 left4dead2.exe 的目录')
        if p:
            src.set(p)

    def change_work():
        if has_recovery:
            status.set('当前目录有上次的测试，请先恢复。')
            return
        p=filedialog.askdirectory(parent=root,title='选择有足够空间的目录（自动创建独立测试区）')
        if p:
            chosen.set(str(Path(p)/'LDGF-C17-Test'))

    pick_src=ttk.Button(area,text='选择…',command=change_src)
    pick_src.grid(row=1,column=2,padx=(10,0))
    pick_work=ttk.Button(area,text='更换位置…',command=change_work)
    pick_work.grid(row=2,column=2,padx=(10,0))
    ttk.Label(area,textvariable=status,wraplength=595,justify='left').grid(row=3,columnspan=3,pady=(8,15),sticky='w')
    controls=ttk.Frame(area)
    controls.grid(row=4,columnspan=3,sticky='w')
    area.columnconfigure(1,weight=1)

    def work(restore=False):
        nonlocal active
        if active:
            return
        s,d=src.get(),Path(chosen.get())
        if not restore and not s:
            status.set('请选择游戏目录。')
            return
        stopper.clear()
        active=True
        status.set('正在检查测试区及上次运行状态…')
        for btn in (start,recover,pick_src,pick_work):
            btn.configure(state='disabled')
        box.configure(state='disabled')
        cancel.configure(state='normal')

        def run():
            try:
                if d.exists():
                    pending(roots(d),KIT)
                if restore:
                    messages.put(('done','已恢复。没有运行新的测试。'))
                else:
                    local_block=[]
                    def selected(location):
                        # Save the real storage root before the first write. Needed after an interrupted run.
                        state_write(startdir/'prefs.json',{'test_base':str(location)})
                        messages.put(('storage',str(location)))
                    out,state=collect(Path(s),d,KIT,results,lambda t:messages.put(('note',t)),stopper,
                                      automatic_default=default,on_storage=selected,on_block=local_block.append)
                    v=state['state']
                    label={'pair-ready':'双侧采集通过','one-sided':'仅采到一侧',
                           'two-blobs-not-spatially-comparable':'双侧已保存，但空间位置不可比较',
                           'pair-without-source-receipt':'双侧已保存，但缺匹配的 Host 回执',
                           'blocked':local_block[-1] if local_block else state.get('reason','前置检查未通过'),
                           'cancelled':'本轮已取消'}.get(v,'未取得完整采证')
                    if state.get('restoration')=='pending':
                        label+='。请正常退出游戏，再点「恢复环境」。'
                    messages.put(('pending' if state.get('restoration')=='pending' else 'done',
                                  label+'。结果已保存在本机，请从「打开结果目录」取 ZIP。'))
            except (Block,OSError,ValueError,KeyError) as e:
                label=e.local_message() if isinstance(e,Block) else '无法访问测试目录或校验失败。'
                messages.put(('pending',label))
        threading.Thread(target=run,daemon=True).start()

    def finish():
        nonlocal closing
        if not active:
            root.destroy()
        else:
            closing=True
            stopper.set()
            status.set('停止采证后将保存现有结果；如游戏尚未退出，下次可恢复。')

    def pump():
        nonlocal active,has_recovery
        while True:
            try:
                kind,t=messages.get_nowait()
            except queue.Empty:
                break
            if kind=='storage':
                chosen.set(t)
                continue
            status.set(t)
            if kind in ('done','pending'):
                active=False
                has_recovery=kind=='pending'
                if closing:
                    root.destroy()
                    return
                box.configure(state='readonly')
                for btn in (start,recover,pick_src,pick_work):
                    btn.configure(state='normal')
                cancel.configure(state='disabled')
        root.after(150,pump)

    start=ttk.Button(controls,text='开始诊断',command=work)
    recover=ttk.Button(controls,text='恢复环境',command=lambda:work(True))
    cancel=ttk.Button(controls,text='停止采集',command=stopper.set,state='disabled')
    for b in (start,ttk.Button(controls,text='打开结果目录',command=lambda:os.startfile(results)),recover,cancel):
        b.pack(side='left',padx=(0,8))
    root.protocol('WM_DELETE_WINDOW',finish)
    root.after(100,pump)
    if (startdir/'prefs.json').is_file():
        root.after(250,lambda: work(True) if not active else None)
    root.mainloop()

if __name__=='__main__':
    if len(sys.argv)==3 and sys.argv[1]=='--verify-frozen':
        frozen_check(Path(sys.argv[2]))
        raise SystemExit(0)
    if len(sys.argv)!=1:
        raise SystemExit(2)
    h=mutex(None,False,'Local\\LDGF-C17-OneClick-v1')
    if not h:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        status=wait(h,0)
        if status not in (0,128):
            ctypes.WinDLL('user32',use_last_error=True).MessageBoxW(None,'诊断工具已打开。','LDGF',0)
            raise SystemExit(0)
        try:
            launch_gui()
        finally:
            release(h)
    finally:
        close(h)
