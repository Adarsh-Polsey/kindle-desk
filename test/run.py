#!/usr/bin/env python3
"""Runs the host build with a plain file as its screen and a pipe as its buttons.

./build.sh host && python3 test/run.py
"""
import os, struct, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DESK = os.path.join(ROOT, 'build', 'desk-host')
W, H = 600, 800
HOME, UP, RIGHT, BACK, PRESS = 102, 103, 106, 158, 194
FAILS = []
RUNNING = []

def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else f'  {detail}'))
    if not ok:
        FAILS.append(name)


class Desk:
    def __init__(self):
        self.dir = tempfile.mkdtemp(prefix='desk-')
        self.fb, keys = os.path.join(self.dir, 'fb'), os.path.join(self.dir, 'keys')
        with open(self.fb, 'wb') as f:
            f.write(b'\0' * (W * H))
        os.mkfifo(keys)
        RUNNING.append(self)
        self.log = open(os.path.join(self.dir, 'log'), 'w+')
        self.p = subprocess.Popen([DESK], stdout=self.log, stderr=subprocess.STDOUT, env={
            **os.environ, 'DESK_FB': self.fb, 'DESK_KEYS': keys, 'DESK_NAME': 'Sam', 'DESK_TODO': '',
            'DESK_SCORES': ''})
        self.wait('ready')
        self.keys = open(keys, 'wb', buffering=0)

    def press(self, code):
        """A button down and up again, as the Kindle's kernel reports it."""
        self.keys.write(b''.join(struct.pack('<IIHHi', 0, 0, *e) for e in ((1, code, 1), (0, 0, 0), (1, code, 0), (0, 0, 0))))

    def screen(self):
        with open(self.fb, 'rb') as f:
            return f.read()

    def text(self):
        with open(self.log.name) as f:
            return f.read()

    def wait(self, needle, n=1, s=8):
        end = time.time() + s
        while time.time() < end:
            if self.text().count(needle) >= n:
                return True
            time.sleep(0.05)
        return False

    def becomes(self, test, s=8):
        """Waits until test(screen) holds for a whole, settled frame."""
        end, last = time.time() + s, None
        while time.time() < end:
            now = self.screen()
            if now == last and test(now):
                return True
            last = now
            time.sleep(0.05)
        return False

    def stop(self):
        self.p.terminate()
        code = self.p.wait(10)
        check('it stops cleanly, no undefined behaviour',
              code == 0 and 'stopped' in self.text() and 'runtime error' not in self.text(), self.text()[-400:])


def buttons():
    b = Desk()
    home = b.screen()
    b.press(RIGHT)
    b.press(PRESS)
    check('the pad opens the todo', b.wait('screen Todo') and b.becomes(lambda f: f != home))
    b.press(BACK)
    check('Back goes home', b.wait('screen Home', n=2))
    b.press(UP)
    b.press(PRESS)
    check('the clock opens the Dock', b.wait('screen Dock') and b.becomes(lambda f: f != home))
    b.press(HOME)
    check('Home button goes home', b.wait('screen Home', n=3))
    b.stop()


def clock(dock):
    b = Desk()
    if dock:
        b.press(UP)
        b.press(PRESS)
        b.wait('screen Dock')
        time.sleep(0.3)
    before, at = b.screen(), time.localtime()
    ok = b.becomes(lambda f: f != before, s=64)
    after = b.screen()
    now = time.localtime()
    name = 'the Dock' if dock else 'Home'
    check(f'the clock on {name} moves on the minute', ok and now.tm_min != at.tm_min and now.tm_sec <= 2, (at, now))
    if now.tm_hour == at.tm_hour and not dock:
        rows = [y for y in range(H) if before[y * W:(y + 1) * W] != after[y * W:(y + 1) * W]]
        check('only the time changed', rows and rows[0] > 180 and rows[-1] < 370, rows[:1] + rows[-1:])
    b.stop()


def run(test, *args):
    try:
        test(*args)
    except Exception as e:
        check(test.__name__, False, repr(e))


threads = [threading.Thread(target=run, args=a) for a in ((buttons,), (clock, False), (clock, True))]
[t.start() for t in threads]
[t.join() for t in threads]
for b in RUNNING:
    if b.p.poll() is None:
        b.p.kill()
print(f'{len(FAILS)} failed')
sys.exit(1 if FAILS else 0)
