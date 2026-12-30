"""Process tests for a development host with no visible audio or MIDI hardware."""
import tempfile, fcntl, os, pty, select, signal, struct, subprocess, termios, time
from pathlib import Path

profile = tempfile.TemporaryDirectory(prefix='macos-eq-smoke-')
os.environ['CFFIXED_USER_HOME'] = profile.name
root = Path(profile.name) / 'Library/Application Support/macOS EQ'
def run(*args):
    return subprocess.check_output(['./eq', *args])

def running():
    with (root/'engine.lock').open('a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            return False
        except BlockingIOError:
            return True

def expect(fd, text):
    data = b''
    end = time.monotonic() + 6
    while time.monotonic() < end:
        if select.select([fd], [], [], 0.2)[0]:
            data += os.read(fd, 32768)
            if text in data:
                return
    raise RuntimeError(text)

def resize(fd, x, y):
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', y, x, 0, 0))

def attach():
    fd, slave = pty.openpty()
    resize(fd, 90, 30)
    before = termios.tcgetattr(slave)
    proc = subprocess.Popen(['./eq'], stdin=slave, stdout=slave, stderr=slave)
    expect(fd, b'macOS EQ')
    return proc, fd, slave, before

def close_tui(ui, key):
    proc, fd, slave, before = ui
    os.write(fd, key)
    expect(fd,b"\x1b[?1049l")
    assert proc.wait(timeout=9) == 0
    after = termios.tcgetattr(slave)
    # macOS sets the transient PENDIN bit when returning to canonical input.
    after[3] &= ~termios.PENDIN
    before[3] &= ~termios.PENDIN
    assert after == before, [(i, a,b) for i,(a,b) in enumerate(zip(before,after)) if a!=b]
    os.close(fd)
    os.close(slave)

probe = run('--probe')
if not (root/'command').is_fifo() or b'BlackHole unknown | Output unknown' not in probe or b'Korg yes' in probe or running() or (root/'state').exists():
    raise SystemExit('Needs an unused, offline profile')
marker = root / 'stopped'
saved = marker.read_bytes() if marker.exists() else None
try:
    ui = attach()
    fd = ui[1]
    os.write(fd, b'h')
    expect(fd, b'Keyboard')
    resize(fd, 50, 15)
    expect(fd, b'Resize')
    resize(fd, 130, 40)
    expect(fd, b'macOS EQ')
    close_tui(ui, b'q')
    assert running()
    close_tui(attach(), b'\x03')
    assert not running()
    time.sleep(.5)
    marker.unlink(missing_ok=True)
    (root/'engine.lock').write_text('')
    guard = subprocess.Popen(['./eq','--guard'], start_new_session=True)
    time.sleep(2)
    assert running() and guard.poll() is None
    lock = root/'engine.lock'
    pid = int(lock.read_text())
    assert pid > 1 and os.getsid(pid) == guard.pid
    os.kill(pid, signal.SIGKILL)
    time.sleep(2.5)
    assert running() and int(lock.read_text()) != pid
    print('Guard restart after SIGKILL PASS')
    pid = int(lock.read_text())
    assert os.getsid(pid) == guard.pid
    os.kill(pid, signal.SIGKILL)
    for _ in range(60):
        if not running():
            break
        time.sleep(.01)
    assert not running()
    run('--stop')
    assert guard.wait(timeout=4)==0 and not running()
    assert int(lock.read_text())==pid
    print('Stop during crash recovery PASS')
    run('--stop')
    assert guard.wait(timeout=5) == 0 and not running()
    marker.unlink(missing_ok=True)
    for mode in ('--watch', '--engine'):
        p = subprocess.Popen(['./eq',mode])
        start = time.monotonic()
        time.sleep(5)
        p.terminate()
        _, status, ru = os.wait4(p.pid,0)
        p.returncode = os.waitstatus_to_exitcode(status) if hasattr(os,'waitstatus_to_exitcode') else status
        assert status == 0
        print(mode, 'CPU %.3f%% RSS %.1f MiB' % (100*(ru.ru_utime+ru.ru_stime)/(time.monotonic()-start),ru.ru_maxrss/1048576))
    print('PTY, terminal restore, detach, reconnect, Ctrl+C, --stop PASS')
finally:
    run('--stop')
    if saved is None:
        marker.unlink(missing_ok=True)
    else:
        marker.write_bytes(saved)
