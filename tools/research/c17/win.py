"""Read-only ordinary Windows process identity and Steam installation discovery."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import os
import re

NAMES = {'left4dead2.exe', 'l4d2bridge64.exe', 'l4d2bridge.exe', 'l4d2bridge32.exe'}
EPOCH = 116444736000000000

class ENTRY(c.Structure):
    _fields_ = [('size', w.DWORD), ('use', w.DWORD), ('pid', w.DWORD),
                ('heap', c.c_size_t), ('module', w.DWORD), ('threads', w.DWORD),
                ('parent', w.DWORD), ('priority', w.LONG), ('flags', w.DWORD),
                ('exe', w.WCHAR * 260)]

def api(name, ret, *args):
    fn = getattr(K, name)
    fn.argtypes, fn.restype = args, ret
    return fn

if os.name == 'nt':
    K = c.WinDLL('kernel32', use_last_error=True)
    snap = api('CreateToolhelp32Snapshot', w.HANDLE, w.DWORD, w.DWORD)
    first = api('Process32FirstW', w.BOOL, w.HANDLE, c.POINTER(ENTRY))
    next_ = api('Process32NextW', w.BOOL, w.HANDLE, c.POINTER(ENTRY))
    open_ = api('OpenProcess', w.HANDLE, w.DWORD, w.BOOL, w.DWORD)
    close = api('CloseHandle', w.BOOL, w.HANDLE)
    image = api('QueryFullProcessImageNameW', w.BOOL, w.HANDLE, w.DWORD, w.LPWSTR, c.POINTER(w.DWORD))
    times = api('GetProcessTimes', w.BOOL, w.HANDLE, *([c.POINTER(w.FILETIME)]*4))
    wait = api('WaitForSingleObject', w.DWORD, w.HANDLE, w.DWORD)
    mutex = api('CreateMutexW', w.HANDLE, c.c_void_p, w.BOOL, w.LPCWSTR)
    release = api('ReleaseMutex', w.BOOL, w.HANDLE)

def names():
    h = snap(2, 0)
    if h in (None,c.c_void_p(-1).value):
        raise c.WinError(c.get_last_error())
    try:
        e = ENTRY()
        e.size = c.sizeof(e)
        if not first(h,c.byref(e)):
            raise c.WinError(c.get_last_error())
        while True:
            n = e.exe.casefold()
            if n in NAMES:
                yield n, int(e.pid), int(e.parent)
            if not next_(h,c.byref(e)):
                if c.get_last_error() != 18:
                    raise c.WinError(c.get_last_error())
                break
    finally:
        close(h)

class Process:
    def __init__(self, pid):
        self.pid = pid
        self.h = open_(0x101000, False, pid)  # SYNCHRONIZE | QUERY_LIMITED_INFORMATION
        if not self.h:
            raise c.WinError(c.get_last_error())
        try:
            buf, n = c.create_unicode_buffer(32768), w.DWORD(32768)
            ft = [w.FILETIME() for _ in range(4)]
            if not image(self.h,0,buf,c.byref(n)) or not times(self.h,*(c.byref(t) for t in ft)):
                raise c.WinError(c.get_last_error())
            self.path = Path(buf.value)
            self.created_ns = (((ft[0].dwHighDateTime << 32) | ft[0].dwLowDateTime)-EPOCH)*100
        except BaseException:
            self.close()
            raise

    def live(self):
        state = wait(self.h, 0)
        if state not in (0,258):
            raise c.WinError(c.get_last_error())
        return state == 258

    def close(self):
        if self.h:
            close(self.h)
            self.h = None

def key(p):
    return os.path.normcase(os.path.abspath(p))

def steam_roots():
    import winreg
    roots = []
    for hive, sub, item in [(winreg.HKEY_CURRENT_USER, r'Software\Valve\Steam','SteamPath'),
                            (winreg.HKEY_LOCAL_MACHINE, r'Software\WOW6432Node\Valve\Steam','InstallPath'),
                            (winreg.HKEY_LOCAL_MACHINE, r'Software\Valve\Steam','InstallPath')]:
        try:
            with winreg.OpenKey(hive,sub) as h:
                raw = winreg.QueryValueEx(h,item)[0]
                if isinstance(raw,str):
                    roots.append(Path(raw))
        except OSError:
            pass
    roots.append(Path(os.environ.get('ProgramFiles(x86)',r'C:\Program Files (x86)'))/'Steam')
    found = {}
    for root in roots:
        pool = [root]
        f = root/'steamapps/libraryfolders.vdf'
        try:
            with f.open('r',encoding='utf-8-sig',errors='replace') as v:
                data = v.read(1024*1024)
            pool += [Path(s.replace('\\\\','\\')) for s in re.findall(r'"path"\s*"([^"\r\n]+)"',data)]
        except OSError:
            pass
        for library in pool:
            common = library/'steamapps/common'
            candidates = [common/'Left 4 Dead 2']
            try:
                vdf = (library/'steamapps/appmanifest_550.acf').read_text(encoding='utf-8-sig',errors='replace')[:65536]
                m = re.search(r'"installdir"\s*"([^"\\/:]+)"',vdf,re.I)
                if m and m[1] not in ('.','..'):
                    candidates.append(common/m[1])
            except OSError:
                pass
            for p in candidates:
                if (p/'left4dead2.exe').is_file():
                    found[key(p)] = p
    return list(found.values())
