"""Run the Windows renderer or a smoke test on a private desktop."""
import ctypes as c
from ctypes import wintypes as w
import os
from pathlib import Path
import subprocess
from uuid import uuid4


class Startup(c.Structure):
    _fields_ = [
        ("cb", w.DWORD), ("reserved", w.LPWSTR), ("desktop", w.LPWSTR), ("title", w.LPWSTR),
        ("geometry", w.DWORD * 7), ("flags", w.DWORD), ("show", w.WORD), ("extra", w.WORD),
        ("reserved2", c.c_void_p), ("streams", w.HANDLE * 3),
    ]


class Child(c.Structure):
    _fields_ = [("process", w.HANDLE), ("thread", w.HANDLE), ("pid", w.DWORD), ("tid", w.DWORD)]


def run(cmd: list[str], cwd: Path, timeout: int, pipe: int | None = None) -> None:
    """The caller owns the optional pipe. No input or windows on the user's desktop."""
    gui = c.WinDLL("user32", use_last_error=True)
    kernel = c.WinDLL("kernel32", use_last_error=True)
    gui.CreateDesktopW.argtypes = [w.LPCWSTR, w.LPCWSTR, c.c_void_p, w.DWORD, w.DWORD, c.c_void_p]
    gui.CreateDesktopW.restype = w.HANDLE
    gui.CloseDesktop.argtypes = [w.HANDLE]
    kernel.CreateProcessW.argtypes = [
        w.LPCWSTR, w.LPWSTR, c.c_void_p, c.c_void_p, w.BOOL, w.DWORD, c.c_void_p, w.LPCWSTR,
        c.POINTER(Startup), c.POINTER(Child)]
    kernel.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]
    kernel.WaitForSingleObject.restype = w.DWORD
    kernel.TerminateProcess.argtypes = [w.HANDLE, w.UINT]
    kernel.GetExitCodeProcess.argtypes = [w.HANDLE, c.POINTER(w.DWORD)]
    kernel.CloseHandle.argtypes = [w.HANDLE]

    name = f"Rider-{uuid4().hex}"
    desktop = gui.CreateDesktopW(name, None, None, 0, 0x02, None)
    if not desktop:
        raise c.WinError(c.get_last_error())
    try:
        info = Startup(cb=c.sizeof(Startup), desktop=name, flags=0x80)
        child = Child()
        params = c.create_unicode_buffer(subprocess.list2cmdline(cmd))
        env = dict(os.environ, SDL_AUDIODRIVER="dummy")
        block = c.create_unicode_buffer("".join(f"{key}={env[key]}\0" for key in sorted(env, key=str.upper)))
        if pipe is not None:
            os.set_handle_inheritable(pipe, True)
        try:
            if not kernel.CreateProcessW(cmd[0], params, None, None, pipe is not None,
                                         0x08000400, block, str(cwd), c.byref(info), c.byref(child)):
                raise c.WinError(c.get_last_error())
        finally:
            if pipe is not None:
                os.set_handle_inheritable(pipe, False)
        kernel.CloseHandle(child.thread)
        try:
            status = kernel.WaitForSingleObject(child.process, 1000 * timeout)
            if status == 258:
                raise subprocess.TimeoutExpired(cmd, timeout)
            code = w.DWORD()
            if status or not kernel.GetExitCodeProcess(child.process, c.byref(code)):
                raise c.WinError(c.get_last_error())
            if code.value:
                raise subprocess.CalledProcessError(code.value, cmd)
        finally:
            if kernel.WaitForSingleObject(child.process, 0) == 258:
                kernel.TerminateProcess(child.process, 1)
                kernel.WaitForSingleObject(child.process, 5000)
            kernel.CloseHandle(child.process)
    finally:
        gui.CloseDesktop(desktop)
