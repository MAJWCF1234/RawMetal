"""Windows benchmark launcher. Constrain just the test process from before its first instruction."""
import _winapi
import ctypes as c
from ctypes import wintypes as w
import subprocess
import sys
from pathlib import Path

class Limits(c.Structure):
    _fields_ = [('process_time', c.c_int64), ('job_time', c.c_int64), ('flags', w.DWORD),
                ('minimum', c.c_size_t), ('maximum', c.c_size_t), ('count', w.DWORD),
                ('affinity', c.c_size_t), ('priority', w.DWORD), ('schedule', w.DWORD),
                ('counters', c.c_uint64 * 6), ('memory', c.c_size_t), ('job_memory', c.c_size_t),
                ('peak', c.c_size_t), ('job_peak', c.c_size_t)]

def run(exe, args):
    api = c.WinDLL('kernel32', use_last_error=True)
    api.CreateJobObjectW.restype = w.HANDLE
    job = api.CreateJobObjectW(None, None)
    if not job:
        raise c.WinError(c.get_last_error())
    job = w.HANDLE(job)
    info = Limits()
    info.flags = 0x10 | 0x100 | 0x2000  # affinity, process commit limit, kill on close
    info.affinity = 5  # processors 0 and 2
    info.memory = 4 * 1024**3
    try:
        if not api.SetInformationJobObject(job, 9, c.byref(info), c.sizeof(info)):
            raise c.WinError(c.get_last_error())
        path = str(Path(exe).resolve())
        startup = subprocess.STARTUPINFO()
        startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = subprocess.SW_HIDE
        proc, thread, pid, _ = _winapi.CreateProcess(path, subprocess.list2cmdline([path]+args),
            None, None, False, 4, None, None, startup)
        try:
            if not api.AssignProcessToJobObject(job, w.HANDLE(proc)):
                _winapi.TerminateProcess(proc, 1)
                raise c.WinError(c.get_last_error())
            if api.ResumeThread(w.HANDLE(thread)) == -1:
                raise c.WinError(c.get_last_error())
            _winapi.WaitForSingleObject(proc, _winapi.INFINITE)
            if not api.QueryInformationJobObject(job, 9, c.byref(info), c.sizeof(info), None):
                raise c.WinError(c.get_last_error())
            print('PID', pid, 'affinity', info.affinity, 'memory limit MiB', info.memory >> 20,
                  'peak commit MiB', info.peak >> 20)
            return _winapi.GetExitCodeProcess(proc)
        finally:
            _winapi.CloseHandle(thread)
            _winapi.CloseHandle(proc)
    finally:
        api.CloseHandle(job)

if __name__ == '__main__':
    raise SystemExit(run(sys.argv[1], sys.argv[2:]))
