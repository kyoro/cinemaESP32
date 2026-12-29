#!/usr/bin/env python3
"""cinemaESP32 command line. Run it inside a project (a folder with scenes/ or bake/), or point at one with -C.

on the computer      new <dir>            start a project from the minimal example
                     bake [pack ...]      compute the assets (all packs, or only the named ones)
                     sheet [out.png]      one picture of every show; --at SECONDS --step SECONDS --cols N
                     shot <show> [out]    frames of one show; --at --step --frames N, --tap X,Y
                     check                sanitizers, budgets, movement on every pixel; run it before every flash
                     golden save|diff     keep the current pictures / compare with them; for changes that must not change the picture
on the board         build                compile the firmware
                     flash [--app]        write firmware and changed assets (--app: firmware only)
                     perf [--long]        frame rate and cycles of every show; --long measures every show for its whole length
                     verify               compare the panel's memory with the frame that was sent
                     grab [out.png]       the frame on the board; --show N
                     touch X0 Y0 X1 Y1 S  scripted finger
                     soak [minutes]       let it run through all shows and look for trouble
                     doctor               what is installed, what is connected
Results are lines that start with @ and hold one JSON object. The exit code is 0 only if everything is fine."""
import argparse, glob, hashlib, json, os, re, shutil, struct, subprocess, sys, time, zlib
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CXX = os.environ.get('CXX') or shutil.which('clang++') or 'g++'
BUDGET = {'pack_kb': 2800, 'mesh_tris': 6000, 'tree_types': 32}  # the engine's hard limits are in docs/performance.md
W, H = 320, 240
failed = []


def say(**k): print('@' + json.dumps(k, ensure_ascii=False), flush=True)
def fail(why, **k): failed.append(why); say(type='fail', why=why, **k)
def die(why, hint=''): say(type='error', why=why, hint=hint); sys.exit(1)


# ---------------------------------------------------------------- pictures, without any library
def read_ppm(path):
    d = open(path, 'rb').read(); return d[len(d) - W * H * 3:]


def write_png(path, w, h, rgb):
    raw = b''.join(b'\0' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


def tile(frames, cols, out, zoom=2):
    rows = (len(frames) + cols - 1) // cols; blank = bytes(W * H * 3); body = bytearray()
    for r in range(rows):
        line = (frames[r * cols:(r + 1) * cols] + [blank] * cols)[:cols]
        for y in range(H):
            s = b''.join(f[y * W * 3:(y + 1) * W * 3] for f in line)
            if zoom > 1: s = b''.join(s[i:i + 3] * zoom for i in range(0, len(s), 3))
            body += s * zoom
    write_png(out, cols * W * zoom, rows * H * zoom, bytes(body)); say(type='picture', file=out)


# ---------------------------------------------------------------- building host programs
def compile_host(out, sources, flags):
    """Compiles in parallel and only what changed."""
    deps = [os.path.getmtime(p) for d in ('components/cinema/include/cinema', 'bake') for p in glob.glob(f'{ROOT}/{d}/*.h')] + [os.path.getmtime(p) for p in glob.glob('main/*.h')]
    objdir = f'build/obj/{hashlib.md5((CXX + " ".join(flags)).encode()).hexdigest()[:8]}'; os.makedirs(objdir, exist_ok=True); newest = max(deps)
    inc = [f'-I{ROOT}/components/cinema/include', f'-I{ROOT}/bake', '-Imain']
    def one(src):
        o = f'{objdir}/{hashlib.md5(os.path.abspath(src).encode()).hexdigest()[:8]}_{os.path.basename(src)}.o'
        if os.path.exists(o) and os.path.getmtime(o) > max(newest, os.path.getmtime(src)): return o, None
        r = subprocess.run([CXX, '-std=c++20', '-w', *flags, *inc, '-c', src, '-o', o], capture_output=True, text=True); return o, r.stderr if r.returncode else None
    with ThreadPoolExecutor() as ex: res = list(ex.map(one, sources))
    errors = [e for _, e in res if e]
    if errors: sys.stderr.write(errors[0][:4000]); die('compile error')
    r = subprocess.run([CXX, *flags, *[o for o, _ in res], '-lpthread', '-o', out], capture_output=True, text=True)
    if r.returncode: sys.stderr.write(r.stderr[:4000]); die('link error')
    return out


def load_json(path):
    """JSON with // comments and trailing commas, as the baker reads it."""
    s = re.sub(r'"(?:\\.|[^"\\])*"|//[^\n]*', lambda m: m[0] if m[0][0] == '"' else '', open(path, encoding='utf8').read())
    try: return json.loads(re.sub(r'"(?:\\.|[^"\\])*"|,(?=\s*[}\]])', lambda m: '' if m[0] == ',' else m[0], s))
    except ValueError as e: return die(f'{path}: {e}')


def sim(debug=False):
    src = [s for s in glob.glob('main/*.cpp') if not s.endswith('main.cpp')] + glob.glob(f'{ROOT}/components/cinema/src/*.cpp') + [f'{ROOT}/host/sim.cpp']
    return compile_host('build/simdbg' if debug else 'build/sim', src, ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined'] if debug else ['-O2'])


def run_sim(exe, show, at, frames, step, prefix, tap=None, env={}):
    if not os.path.exists('build/assets.bin'): die('no assets yet', 'run: cinema.py bake')
    r = subprocess.run([exe, str(show), str(at), str(frames), str(step), prefix, *(tap or [])], capture_output=True, text=True, env={**os.environ, **env})
    return r, [json.loads(l[1:]) for l in r.stdout.splitlines() if l.startswith('@')]


def shows():
    r = subprocess.run([sim(), 'list'], capture_output=True, text=True)
    if r.returncode: die('the simulator does not start', r.stderr.strip()[:300])
    return r.stdout.split()


# ---------------------------------------------------------------- bake
FONTS = ['/System/Library/Fonts/ヒラギノ明朝 ProN.ttc', '/System/Library/Fonts/Supplemental/Times New Roman.ttf', '/usr/share/fonts/opentype/noto/NotoSerifCJK-Regular.ttc', '/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf', 'C:/Windows/Fonts/YuMincho.ttc', 'C:/Windows/Fonts/times.ttf']


def titles(want):
    """Letters are drawn on the computer: 8-bit coverage, column by column. CJK runs downwards, Latin is turned by 90 degrees."""
    try: from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        if shutil.which('uv') and not os.environ.get('CINEMA_UV'):
            os.environ['CINEMA_UV'] = '1'; subprocess.run(['uv', 'run', '-q', '--no-project', '--with', 'pillow', 'python', __file__, '_titles', json.dumps(want)]); return
        say(type='note', text='no titles: Pillow is missing (pip install pillow, or install uv)'); return
    path = os.environ.get('CINEMA_FONT') or next((f for f in FONTS if os.path.exists(f)), None)
    if not path: say(type='note', text='no titles: set CINEMA_FONT to a font file'); return
    k = 4
    for name, (big, small) in want.items():
        latin = all(ord(c) < 0x2000 for c in big + small); w, h = 64, 112; size = 40
        if latin:
            im = Image.new('L', (h * k, w * k), 0); d = ImageDraw.Draw(im); f = ImageFont.truetype(path, size * k)
            while size > 8 and d.textlength(big, font=f) > (h - 8) * k: size -= 1; f = ImageFont.truetype(path, size * k)
            d.text((4 * k, 24 * k), big, font=f, fill=255, anchor='lm'); d.text((5 * k, 52 * k), small, font=ImageFont.truetype(path, 10 * k), fill=230, anchor='lm'); im = im.rotate(-90, expand=True)
        else:
            im = Image.new('L', (w * k, h * k), 0); d = ImageDraw.Draw(im); n = max(len(big), 1); size = min(40, 92 // n); f = ImageFont.truetype(path, size * k); g = ImageFont.truetype(path, 9 * k); pitch = 46 if n == 2 else 100 / n
            for j, c in enumerate(big): d.text((42 * k, (28 if n == 2 else 8 + pitch / 2) * k + j * pitch * k), c, font=f, fill=255, anchor='mm')
            for j, c in enumerate(small): d.text((10 * k, (18 + j * 11) * k), c, font=g, fill=230, anchor='mm')
        im = im.resize((w, h), Image.LANCZOS); px = im.load()
        with open(f'build/{name}.title', 'wb') as o: o.write(struct.pack('<II', w, h) + bytes(px[x, y] for x in range(w) for y in range(h)))


def bake(a):
    os.makedirs('build', exist_ok=True)
    src = glob.glob(f'{ROOT}/bake/*.cpp') + (glob.glob('bake/*.cpp') or [f'{ROOT}/host/bake_main.cpp'])
    exe = compile_host('build/bake', src, ['-O3', '-ffast-math'])
    names = subprocess.run([exe, 'list'], capture_output=True, text=True).stdout.split()
    if a.packs and set(a.packs) - set(names): die('no such pack: ' + ' '.join(set(a.packs) - set(names)), 'packs: ' + ' '.join(names))
    want = json.load(open('titles.json', encoding='utf8')) if os.path.exists('titles.json') else {}
    for f in glob.glob('scenes/*.json'):
        j = load_json(f); want[os.path.splitext(os.path.basename(f))[0]] = [j.get('title', ''), j.get('subtitle', '')]
    want = {k: v for k, v in want.items() if any(v)}
    if want: titles(want)
    todo = a.packs or names; t0 = time.time(); env = {**os.environ, **({'CINEMA_NO_OPTIMIZE': '1'} if a.no_optimize else {})}
    todo += [n for n in names if n not in todo and not os.path.exists(f'build/{n}.pack')]
    with ThreadPoolExecutor(3) as ex:
        for name, r in zip(todo, ex.map(lambda n: subprocess.run([exe, n, 'build'], capture_output=True, text=True, env=env), todo)):
            for l in r.stdout.splitlines():
                if l.startswith('@'): print(l)
            if r.returncode: sys.stderr.write(r.stderr); fail('bake ' + name)
    if failed: return
    r = subprocess.run([exe, 'link', 'build'], capture_output=True, text=True); print(r.stdout, end='')
    if r.returncode: sys.stderr.write(r.stderr); return fail('link')
    room = partition()[1]; size = os.path.getsize('build/assets.bin')
    if size > room: fail('the assets do not fit the partition', bytes=size, room=room)
    say(type='baked', seconds=round(time.time() - t0, 1), used=round(size / room, 2))


def partition():
    for l in open('partitions.csv'):
        c = [x.strip() for x in l.split(',')]
        if c[0] == 'assets': return int(c[3], 0), int(c[4], 0)
    die('partitions.csv has no line called assets')


# ---------------------------------------------------------------- pictures and checks
def sheet(a):
    names = shows(); os.makedirs('build/f', exist_ok=True)
    with ThreadPoolExecutor() as ex: list(ex.map(lambda i: run_sim('build/sim', i, a.at, a.cols, a.step, f'build/f/s{i}_'), range(len(names))))
    tile([read_ppm(f'build/f/s{i}_{k:02d}.ppm') for i in range(len(names)) for k in range(a.cols)], a.cols, a.out or 'build/sheet.png')


def shot(a):
    names = shows(); i = names.index(a.show) if a.show in names else int(a.show); os.makedirs('build/f', exist_ok=True)
    _, res = run_sim('build/sim', i, a.at, a.frames, a.step, 'build/f/shot_', a.tap.split(',') if a.tap else None)
    for x in res: say(**x)
    tile([read_ppm(x['file']) for x in res], min(a.frames, a.cols), a.out or 'build/shot.png')


def predict(work):
    """Frame time on the board from the work counted on the computer. Fitted to measurements; expect errors of about 15 %."""
    c = json.load(open(f'{ROOT}/tools/cost_model.json')); return c['base_ms'] + sum(x * y for x, y in zip(work, c['ns'])) * 1e-6


def check(a):
    names = shows(); dbg = sim(True); os.makedirs('build/f', exist_ok=True); n = len(names)
    def job(k):
        kind, i = k
        if kind == 'san': return run_sim(dbg, i, 3, 2, 3, f'build/f/d{i}_')
        if kind == 'tap': return run_sim(dbg, i, 2.2, 1, 1, f'build/f/t{i}_', ['160', '190'])
        return run_sim('build/sim', i, 4, 9, 5, f'build/f/c{i}_')
    jobs = [(k, i) for k in ('san', 'tap', 'pic') for i in range(n)]
    with ThreadPoolExecutor() as ex: res = dict(zip(jobs, ex.map(job, jobs)))
    for i, name in enumerate(names):
        for k in ('san', 'tap'):
            r = res[k, i][0]
            if r.returncode: fail(f'{name}: the renderer reports an error', detail=(r.stderr or '')[:600])
        r, fr = res['pic', i]
        if r.returncode or not fr: fail(f'{name}: no picture', detail=r.stderr[:600]); continue
        pics = [read_ppm(x['file']) for x in fr]; still = sum(max(p[q] for p in pics) - min(p[q] for p in pics) < 10 for q in range(1, W * H * 3, 3 * 7)) / (W * H / 7)
        mean = sum(sum(p[1::97]) / len(p[1::97]) for p in pics) / len(pics)
        ms = [predict(x['work']) for x in fr] if any(fr[0]['work'][:4]) else [0]
        say(type='check', show=name, fps_predicted=round(1000 / (sum(ms) / len(ms)), 1) if ms[0] else None, fps_lowest=round(1000 / max(ms), 1) if ms[0] else None, tris=max(x['tris'] for x in fr), splats=max(x['splats'] for x in fr), still=round(still, 3), brightness=round(mean))
        if ms[0] and 1000 / max(ms) < a.min_fps: fail(f'{name}: predicted to drop below {a.min_fps} fps', fps=round(1000 / max(ms), 1))
        if still > .30: fail(f'{name}: {still:.0%} of the picture hardly changes in 40 s and could burn in')
        if not 8 < mean < 235: fail(f'{name}: the picture is almost {"black" if mean < 9 else "white"}')
    if not failed: say(type='ok', shows=n)


def golden(a):
    names = shows(); d = 'build/golden' if a.what == 'save' else 'build/golden_new'; os.makedirs(d, exist_ok=True)
    if a.what == 'diff' and not os.path.isdir('build/golden'): die('nothing saved yet', 'run: cinema.py golden save')
    with ThreadPoolExecutor() as ex: res = list(ex.map(lambda i: run_sim('build/sim', i, 3, 6, 7, f'{d}/{names[i]}_')[1], range(len(names))))
    if a.what == 'save': return say(type='golden', frames=6 * len(names))
    for name, fr in zip(names, res):
        diff = worst = big = 0
        for x in fr:
            for p, q in zip(read_ppm(x['file']), read_ppm(x['file'].replace('golden_new', 'golden'))):
                if p != q: e = abs(p - q); diff += e; big += e > 24; worst = max(worst, e)
        n = W * H * 3 * len(fr); say(type='diff', show=name, mean=round(diff / n, 4), visible=round(big / n, 5), max=worst)
        if big / n > a.allow: fail(f'{name}: the picture changed')


def new(a):
    src = f'{ROOT}/examples/hello'; dst = os.path.abspath(a.dir)
    if os.path.exists(dst): die('exists already: ' + dst)
    shutil.copytree(src, dst, ignore=shutil.ignore_patterns('build*', 'sdkconfig', 'managed_components')); p = f'{dst}/CMakeLists.txt'; s = open(p).read()
    rel = os.path.relpath(f'{ROOT}/components/cinema/cinema.cmake', dst); s = s.replace('../../components/cinema/cinema.cmake', rel).replace('project(hello)', f'project({os.path.basename(dst).replace("-", "_")})'); open(p, 'w').write(s); say(type='new', dir=dst, next='cinema.py -C ' + a.dir + ' bake')


# ---------------------------------------------------------------- the board
def idf_env():
    if os.environ.get('IDF_PYTHON_ENV_PATH') and shutil.which('idf.py'): return dict(os.environ)
    for p in [os.environ.get('IDF_PATH')] + sorted(glob.glob(os.path.expanduser('~/esp/esp-idf*')), reverse=True):
        if not p or not os.path.exists(p + '/export.sh'): continue
        env = dict(os.environ)
        if 'IDF_TOOLS_PATH' not in env and os.path.isdir(os.path.expanduser('~/esp/idf-tools')): env['IDF_TOOLS_PATH'] = os.path.expanduser('~/esp/idf-tools')
        r = subprocess.run(['bash', '-c', '. "$0/export.sh" >/dev/null 2>&1 && env -0', p], capture_output=True, env=env)
        if r.returncode == 0: return dict(x.split('=', 1) for x in r.stdout.decode(errors='replace').split('\0') if '=' in x)
    die('ESP-IDF not found', 'install ESP-IDF 5.3 or later and set IDF_PATH')


def port(required=True):
    p = os.environ.get('ESPPORT') or next(iter(sorted(glob.glob('/dev/cu.usbmodem*') + glob.glob('/dev/ttyACM*'))), None)
    if not p and required: die('no board found', 'connect it by USB, or set ESPPORT')
    return p


def with_idf_python(argv):
    """Board commands need pyserial and esptool; ESP-IDF's own Python has both."""
    try: import serial, esptool; return
    except ImportError: pass
    if os.environ.get('CINEMA_REEXEC'): die('pyserial or esptool is missing')
    env = idf_env(); env['CINEMA_REEXEC'] = '1'; py = env['IDF_PYTHON_ENV_PATH'] + '/bin/python'; os.execve(py, [py, *argv], env)


def build(a):
    env = idf_env(); r = subprocess.run(['idf.py', '-B', 'build/fw', 'build'], capture_output=True, text=True, env=env); open('build/fw.log', 'w').write(r.stdout + r.stderr) if os.path.isdir('build') else None
    if r.returncode:
        print('\n'.join(l[:300] for l in (r.stdout + r.stderr).splitlines() if 'error' in l.lower() or 'undefined reference' in l)[:4000], file=sys.stderr); die('the firmware does not compile', 'build/fw.log')
    say(type='built', kb=os.path.getsize(glob.glob('build/fw/*.bin')[0]) >> 10)


def flash(a):
    build(a); with_idf_python(sys.argv); import esptool
    args = json.load(open('build/fw/flasher_args.json')); base, _ = partition(); K = 65536
    esp = esptool.cmds.detect_chip(port(), baud=115200, connect_attempts=5).run_stub(); esp.change_baud(921600); parts = {int(k, 0): open('build/fw/' + v, 'rb').read() for k, v in args['flash_files'].items() if not a.app or k == args['app']['offset']}
    if not a.app:
        if not os.path.exists('build/assets.bin'): die('no assets yet', 'run: cinema.py bake')
        parts[base] = open('build/assets.bin', 'rb').read()
    todo = []; total = 0  # ask the board which 64 KB blocks differ: works whatever was flashed before, by whom
    for off, data in parts.items():
        total += len(data)
        if len(data) & 3: data += b'\xff' * (4 - (len(data) & 3))
        for o in range(0, len(data), K):
            b = data[o:o + K]
            if esp.flash_md5sum(off + o, len(b)) == hashlib.md5(b).hexdigest(): continue
            if todo and todo[-1][0] + len(todo[-1][1]) == off + o: todo[-1][1] += b
            else: todo.append([off + o, bytearray(b)])
    files = []
    for i, (o, b) in enumerate(todo): f = f'build/part{i}.bin'; open(f, 'wb').write(b); files += [hex(o), f]
    esp.hard_reset(); esp._port.close(); written = sum(len(b) for _, b in todo)
    if files:
        r = subprocess.run([sys.executable, '-m', 'esptool', '--chip', 'esp32s3', '--port', port(), '-b', '921600', 'write_flash', '--flash_size', 'keep', *files], capture_output=True, text=True)
        if r.returncode: sys.stderr.write((r.stdout + r.stderr)[-1500:]); die('flashing failed')
    for f in files[1::2]: os.remove(f)
    say(type='flashed', kb=written >> 10, unchanged_kb=(total - written) >> 10)


class Board:
    def __init__(self, reset=False):
        with_idf_python(sys.argv); import serial
        self.s = serial.Serial(port(), 115200, timeout=.1); self.buf = b''; self.trouble = []
        if reset: self.s.dtr = False; self.s.rts = True; time.sleep(.1); self.s.rts = False; time.sleep(.2)
    def cmd(self, c): self.s.write((c + '\n').encode())
    def lines(self, seconds, until=None):
        end = time.time() + seconds; got = []
        while time.time() < end:
            self.buf += self.s.read(4096)
            while b'\n' in self.buf:
                l, self.buf = self.buf.split(b'\n', 1); l = l.decode('utf8', 'replace').strip()
                if any(w in l for w in ('Guru Meditation', 'abort()', 'Backtrace', 'rst:0x', 'internal RAM short', 'E (')) and 'rst:0x15' not in l and 'rst:0x1 ' not in l: self.trouble.append(l[:200])
                if l.startswith('@{'):
                    try: got.append(json.loads(l[1:]))
                    except ValueError: continue
                    if until and got[-1]['type'] == until: return got
        return got
    def frame(self):
        self.cmd('S'); end = time.time() + 20
        while b'FRAME1\n' not in self.buf or len(self.buf.split(b'FRAME1\n', 1)[1]) < W * H * 2:
            if time.time() > end: die('the board does not answer', 'cinema.py doctor')
            self.buf += self.s.read(65536)
        d = self.buf.split(b'FRAME1\n', 1)[1]; f, self.buf = d[:W * H * 2], d[W * H * 2:]; o = bytearray(W * H * 3)
        for x in range(W):
            for y in range(H):
                i = (x * H + y) * 2; c = f[i] << 8 | f[i + 1]; j = (y * W + x) * 3; o[j] = (c >> 11) * 255 // 31; o[j + 1] = (c >> 5 & 63) * 255 // 63; o[j + 2] = (c & 31) * 255 // 31
        return bytes(o)


def perf(a):
    b = Board(True); boot = b.lines(12, 'boot')
    if not boot: die('the board does not start the demo', ' / '.join(b.trouble)[:300] or 'cinema.py flash')
    if boot[-1].get('moved'): fail('buffers do not fit internal RAM; everything is slower', bytes=boot[-1]['moved'])
    names = shows(); b.cmd('H1')  # stay with one show; short shots start again
    for i, name in enumerate(names):
        b.cmd(f'G{i}'); b.lines(4.3); r = [x for x in b.lines(44 if a.long else 9) if x['type'] == 'perf' and x['show'] == i]
        if not r: fail(f'{name}: no measurement'); continue
        avg = lambda k: round(sum(x[k] for x in r) / len(r), 1)
        say(type='perf', show=name, fps=avg('fps'), lowest=min(x['fps'] for x in r), worst_ms=max(x['worst_ms'] for x in r), render_ms=avg('render_ms'), geom_ms=avg('geom_ms'), tris=round(avg('tris')), splats=round(avg('splats')), mcyc={k: round(sum(x['mcyc'][k] for x in r) / len(r), 2) for k in r[0]['mcyc'] if k != '-'})
    b.cmd('H0')
    for t in b.trouble: fail('the board reports trouble', line=t)


def verify(a):
    b = Board()
    for i in range(a.times):
        b.cmd('V'); r = b.lines(10, 'verify')
        if not r: die('the board does not answer')
        say(**r[-1]); r[-1]['wrong'] and fail('the panel received wrong pixels: lower Board::lcdMHz'); b.lines(3)


def grab(a):
    b = Board()
    if a.show is not None: b.cmd(f'G{a.show}'); b.lines(5)
    tile([b.frame()], 1, a.out or 'build/board.png')


def touch(a): b = Board(); b.cmd('T' + ' '.join(str(x) for x in a.at)); b.lines(a.at[4] + 1); tile([b.frame()], 1, 'build/board.png')


def soak(a):
    b = Board(True); t0 = time.time(); by = {}; low = 1e9; seen = 0
    while time.time() - t0 < a.minutes * 60:
        for x in b.lines(10):
            if x['type'] == 'boot': seen += 1
            if x['type'] == 'perf': by.setdefault(x['show'], []).append(x); low = min(low, x['heap'])
    for s, r in sorted(by.items()): say(type='soak', show=s, reports=len(r), fps=round(sum(x['fps'] for x in r) / len(r), 1), lowest=min(x['fps'] for x in r), worst_ms=max(x['worst_ms'] for x in r))
    say(type='soak', minutes=a.minutes, boots=seen, heap_lowest=low)
    if seen != 1: fail('the board restarted', boots=seen)
    for t in b.trouble: fail('the board reports trouble', line=t)


def doctor(a):
    say(type='doctor', cxx=shutil.which(CXX), uv=shutil.which('uv'), port=port(False)); env = idf_env(); say(type='doctor', idf=env.get('IDF_PATH'))
    if port(False): r = Board(True).lines(8, 'boot'); say(type='doctor', demo=r[-1] if r else 'no answer: not flashed yet, or the USB port hangs (docs/troubleshooting.md)')


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); p.add_argument('-C', dest='project', default='.'); s = p.add_subparsers(dest='cmd', required=True, metavar='command')
    def add(name, fn, *args):
        q = s.add_parser(name)
        for n, k in args: q.add_argument(n, **k)
        q.set_defaults(fn=fn)
    num = lambda d: dict(type=float, default=d); integer = lambda d: dict(type=int, default=d); opt = dict(nargs='?')
    add('new', new, ('dir', {})); add('bake', bake, ('packs', dict(nargs='*')), ('--no-optimize', dict(action='store_true')))
    add('sheet', sheet, ('out', opt), ('--at', num(14)), ('--step', num(11)), ('--cols', integer(2))); add('shot', shot, ('show', {}), ('out', opt), ('--at', num(8)), ('--step', num(4)), ('--frames', integer(4)), ('--cols', integer(2)), ('--tap', {}))
    add('check', check, ('--min-fps', num(12))); add('golden', golden, ('what', dict(choices=['save', 'diff'])), ('--allow', num(0)))
    add('build', build); add('flash', flash, ('--app', dict(action='store_true'))); add('perf', perf, ('--long', dict(action='store_true'))); add('verify', verify, ('--times', integer(3)))
    add('grab', grab, ('out', opt), ('--show', dict(type=int))); add('touch', touch, ('at', dict(type=float, nargs=5))); add('soak', soak, ('minutes', dict(nargs='?', type=float, default=10))); add('doctor', doctor); add('_titles', lambda a: titles(json.loads(a.json)), ('json', {}))
    sys.argv[0] = os.path.abspath(__file__); a = p.parse_args(); 
    if a.cmd != 'new':
        os.chdir(a.project)
        if a.project != '.' : sys.argv = [sys.argv[0]] + [x for i, x in enumerate(sys.argv[1:]) if x != '-C' and sys.argv[i] != '-C']
        if not (os.path.isdir('scenes') or os.path.isdir('bake') or a.cmd == 'doctor'): die('this is not a project', 'go to one, or use -C <folder>')
        os.makedirs('build', exist_ok=True)
    a.fn(a); sys.exit(bool(failed))


if __name__ == '__main__': main()
