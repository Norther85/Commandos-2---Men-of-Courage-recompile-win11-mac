#!/usr/bin/env python3
"""Hidden test runs on a Mac: no window, the sound into a file. The Mac build, or a PC's Windows build under Wine.

  mac_drive.py NAME [-t LIMIT] [-p PLAYER] [-w EXE] STEP... [-- OPTIONS]        one game
  mac_drive.py --pair NAME -p PLAYER [-host EXE] [-join EXE] [-- OPTIONS]       two, Training Camp 2, orders from both,
                                                                                every turn compared (--check)
STEP      w2.5 (wait), shot, cpu, or a line for --control: "click 319 194", "dclick 300 380", "key esc"
-p        a folder with the OUTPUT of a player to start with; it is copied, never written to. --pair needs one who has
          finished Training Camp 1, in the first row of the list
-w, -host, -join   a commandos2.exe from a PC (build\\commandos2.exe), run under Wine: `brew install --cask wine-stable`.
          Wine gets a folder of its own, work/wine, with neither a window nor a sound driver
OPTIONS   go to the game: --size 1920x1080, --pace, --net, --native (Windows build: the original machine code)

Pictures, log and saves go to work/runs/NAME. A run ends itself, after LIMIT seconds (60) at the latest."""
import os, re, shutil, subprocess, sys, threading, time

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNS, WINE = os.path.join(HERE, 'work', 'runs'), os.path.join(HERE, 'work', 'wine')
WINE_BIN = '/Applications/Wine Stable.app/Contents/Resources/wine/bin/'
KEYS = {'esc': 0x1B, 'return': 0x0D, 'space': 0x20, 'tab': 9, 'left': 0x25, 'up': 0x26, 'right': 0x27, 'down': 0x28,
        **{f'f{i}': 0x6F + i for i in range(1, 13)}}


def wine_env():
    # COMM2_STARTED: --headless need not start itself again on a desktop of its own, there is no window anyway
    return dict(os.environ, WINEPREFIX=WINE, WINEDEBUG='-all', WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d',
                COMM2_STARTED='1', PCRECOMP_MUTE='1')


def wine(*args):
    subprocess.run([WINE_BIN + args[0], *args[1:]], env=wine_env(), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def wine_ready():
    if not os.path.exists(WINE_BIN + 'wine'): sys.exit('no Wine: brew install --cask wine-stable')
    if not os.path.exists(WINE):
        os.makedirs(WINE)
        wine('wineboot', '-i')
        for driver, name in ('Graphics', 'null'), ('Audio', ''):
            wine('wine', 'reg', 'add', r'HKCU\Software\Wine\Drivers', '/v', driver, '/d', name, '/f')


def windows_path(p): return 'Z:' + os.path.abspath(p).replace('/', '\\')


class Game:
    def __init__(self, name, steps, options=(), limit=60, player=None, exe=None):
        self.name, self.steps, self.limit, self.exe, self.shots = name, steps, limit, exe, []
        self.out = os.path.join(RUNS, name)
        shutil.rmtree(self.out, ignore_errors=True)
        os.makedirs(self.out)
        self.control, self.log = os.path.join(self.out, 'control'), os.path.join(self.out, 'log')
        open(self.control, 'w').close()
        game, data = os.path.join(HERE, 'game'), os.path.join(self.out, 'data')
        if exe:                                          # it writes into the game's folder: a clone, no space taken
            data = os.path.join(self.out, 'game')
            subprocess.run(['cp', '-Rc', game, data], check=True)
            shutil.rmtree(data + '/OUTPUT', ignore_errors=True)
            env = wine_env()
            args = [WINE_BIN + 'wine', os.path.abspath(exe), '--run', '--headless', '--game', windows_path(data), '--rebased',
                    windows_path(os.path.join(HERE, 'work', 'rebased')), '--control', windows_path(self.control), '--dplay', 'ours']
        else:
            env = dict(os.environ, SDL_AUDIODRIVER='disk', SDL_DISKAUDIOFILE=os.path.join(self.out, 'sound.raw'))
            args = [os.path.join(HERE, 'build-mac', 'commandos2'), '--game', game, '--headless', '--data', data, '--control',
                    self.control, '--watchdog', str(limit)]
        if player: shutil.copytree(os.path.join(player, 'OUTPUT'), data + '/OUTPUT')
        else: os.makedirs(data + '/OUTPUT')
        self.start = time.time()
        options = [o for o in options if exe or o != '--native']
        self.p = subprocess.Popen(args + options, cwd=HERE, env=env, stdout=open(self.log, 'w'), stderr=subprocess.STDOUT)

    def left(self): return self.p.poll() is None and time.time() - self.start < self.limit

    def say(self, line):
        if self.exe:                                     # the Windows host's names for the same
            m = re.fullmatch(r'key (\w+)', line)
            if m: line = 'key %d' % KEYS.get(m[1], ord(m[1][0].upper()))
            if line.startswith('shot '): line = 'shot ' + windows_path(line[5:-4] + '.bmp')
        elif line.startswith('dclick '): line = line[1:] + '\n' + line[1:]
        with open(self.control, 'a') as f: f.write(line + '\n')
        time.sleep(0.35)

    def play(self):
        for s in self.steps:
            m = re.fullmatch(r'w([\d.]+)', s)
            until = time.time() + float(m[1]) if m else 0
            while m and time.time() < until and self.left(): time.sleep(0.05)
            if not self.left(): break
            if s == 'shot':
                self.shots.append(os.path.join(self.out, '%02d.png' % (len(self.shots) + 1)))
                self.say('shot ' + self.shots[-1])
            elif s == 'cpu': print(self.name, '%cpu, KB:', subprocess.run(['ps', '-o', '%cpu=,rss=', '-p', str(self.p.pid)], capture_output=True, text=True).stdout.strip())
            elif not m: self.say(s)
        if self.p.poll() is None: self.say('quit')
        try: self.p.wait(15)
        except subprocess.TimeoutExpired: self.p.kill()
        for s in self.shots:                             # a PC's pictures are .bmp
            if os.path.exists(s[:-4] + '.bmp'):
                subprocess.run(['sips', '-s', 'format', 'png', s[:-4] + '.bmp', '--out', s], stdout=subprocess.DEVNULL)
                os.remove(s[:-4] + '.bmp')
        text = open(self.log, errors='replace').read()
        turns = [l for l in text.splitlines() if '[check]' in l]
        print(f'{self.name}: exit {self.p.returncode} after {time.time() - self.start:.0f} s, {len(self.shots)} pictures'
              + (f'; {turns[-1]}' if turns else '') + ('; CRASHED, see its log' if 'crash' in text.lower() else ''))


def pair(name, options, player, host, join):
    slow = 6 if host else 0                              # Wine takes that much longer to the menu
    menu = [f'w{1 + slow}', 'key esc', 'w1.5', 'key esc', 'w1.5', 'key esc', 'w3', 'click 319 250', 'w2', 'click 220 117', 'w0.5',
            'click 308 465', 'w5', 'click 220 121', 'w0.5', 'click 308 465', 'w4']       # Multiplayer, the player, LAN
    first = menu + ['click 375 372', 'w2', 'click 100 143', 'w0.5', 'click 311 463', 'w12', 'click 50 140', 'w0.5', 'click 205 140',
                    'w1.5', 'shot', 'click 308 465', 'w11', 'key esc', 'w4',             # the lobby, Start, no briefing
                    'rclick 335 211', 'w0.5', 'dclick 300 330', 'w3', 'shot', 'rclick 433 252', 'w0.5', 'dclick 480 360', 'w3', 'shot',
                    'dclick 380 400', 'w7', 'shot', 'w6']
    second = [f'w{5 + slow}'] + menu + ['click 534 372', 'w2.5', 'click 150 117', 'w0.5', 'click 308 465', 'w4', 'click 125 140', 'w22',
              'rclick 417 200', 'w0.5', 'dclick 400 300', 'w3', 'shot', 'dclick 330 260', 'w3', 'shot', 'dclick 520 330', 'w3', 'shot', 'w5']
    games = [Game(name + '-host', first, ['--net', '--check', *options], 115, player, host),
             Game(name + '-join', second, ['--net', '--check', *options], 115, player, join)]
    threads = [threading.Thread(target=g.play) for g in games]
    for t in threads: t.start()
    for t in threads: t.join()


a = sys.argv[1:]
options = a[a.index('--') + 1:] if '--' in a else []
a = a[:a.index('--')] if '--' in a else a
given = {}
rest = []
while a:
    if a[0] in ('-t', '-p', '-w', '-host', '-join', '--pair') and len(a) > 1: given[a[0]], a = a[1], a[2:]
    else: rest, a = rest + a[:1], a[1:]
if not given.get('--pair') and not rest: sys.exit(__doc__)
exes = [given.get(k) for k in ('-w', '-host', '-join')]
if any(exes): wine_ready()
try:
    if '--pair' in given: pair(given['--pair'], options, given.get('-p') or sys.exit('--pair needs -p'), exes[1], exes[2])
    else: Game(rest[0], rest[1:], options, int(given.get('-t', 60)), given.get('-p'), exes[0]).play()
finally:
    if any(exes): wine('wineserver', '-k')               # nothing of ours stays behind
