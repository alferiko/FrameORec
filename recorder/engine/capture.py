"""FrameORec recording worker. The only capture input on SteamOS is the SteamVR loopback."""
import argparse
import datetime
import errno
import os
from pathlib import Path
import queue
import shutil
import signal
import subprocess as sp
import sys
import threading
import time

ROOT = Path(__file__).resolve().parent
RESERVE = 256 << 20
RATES = (3200, 6000, 10000, 18000)
CRF = (30, 26, 23, 19)
FF = ['ffmpeg', '-hide_banner', '-nostdin', '-loglevel', 'error', '-n']
DEV = sp.DEVNULL


class Failure(Exception):
    pass


def report(message):
    print(message, flush=True)


def options(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('folder', type=Path)
    ap.add_argument('--width', type=int, choices=(1280, 1920), default=1920)
    ap.add_argument('--fps', type=int, choices=(20, 24, 30, 60), default=60)
    ap.add_argument('--quality', type=int, choices=range(4), default=2)
    ap.add_argument('--codec', choices=('auto', 'h264', 'hevc', 'x264'), default='auto')
    ap.add_argument('--gop', type=int, choices=(1, 2, 4), default=1)
    ap.add_argument('--discord', type=int, choices=(0, 20, 50, 100, 200), default=0)
    ap.add_argument('--mic', action='store_true')
    ap.add_argument('--all-cores', action='store_true')
    ap.add_argument('--mkv-only', action='store_true')
    # Explicit non-VR integration fixture. It never opens Pulse or the mirror.
    ap.add_argument('--test-pattern', type=int, choices=range(1, 61), default=0)
    ap.add_argument('--controlled', action='store_true')
    a = ap.parse_args(argv)
    a.height = a.width * 9 // 16
    a.kbps = RATES[a.quality] if a.width == 1920 else RATES[a.quality] * 2 // 3
    return a


def node(name, root=Path('/sys/class/video4linux')):
    for path in root.glob('video*/name'):
        try:
            dev = Path('/dev') / path.parent.name
            if (path.read_text().strip() == name and dev.is_char_device()
                    and os.access(dev, os.R_OK | os.W_OK)):
                return str(dev)
        except OSError:
            pass
    return None


def iris_args(a, device, codec):
    # Iris on SteamOS clocks its rate controller at 30 Hz. Budget per picture.
    size = f'width={a.width},height={a.height}'
    rate = round(a.kbps * 1000 * 30 / a.fps)
    return ['stdbuf', '-o0', 'v4l2-ctl', '-d', device, '--set-fmt-video-out='+size+',pixelformat=NV12',
            '--set-selection-output=target=crop,'+size,
            '--set-fmt-video='+size+',pixelformat='+codec.upper(),
            f'--set-ctrl=video_bitrate_mode=1,video_bitrate={rate},video_gop_size={a.fps*a.gop-1},video_b_frames=0',
            '--stream-mmap=6', '--stream-out-mmap=4', '--stream-from=-', '--stream-to=-']


def cpu_args(a):
    # Keep raw NV12 ingestion independent of the live audio input scheduler.
    # The muxer still assigns arrival times when the compositor slows down.
    return FF + ['-f', 'rawvideo', '-pixel_format', 'nv12', '-video_size', f'{a.width}x{a.height}',
                 '-framerate', str(a.fps), '-i', 'pipe:0', '-an', '-c:v', 'libx264', '-preset',
                 'ultrafast', '-tune', 'zerolatency', '-threads:v', '3', '-crf', str(CRF[a.quality]),
                 '-g', str(a.fps*a.gop), '-bf', '0', '-f', 'h264', 'pipe:1']


def video_input(a, mirror):
    if a.test_pattern:
        return FF + ['-re', '-readrate_initial_burst', '0', '-readrate_catchup', '1',
                     '-f', 'lavfi', '-i', f'testsrc2=size={a.width}x{a.height}:rate={a.fps}',
                     '-pix_fmt', 'nv12', '-threads', '1', '-f', 'rawvideo', 'pipe:1']
    return [sys.executable, '-I', '-u', str(ROOT/'mirror.py'), mirror, 'eye', str(a.width), str(a.fps)]


def pulse_monitor():
    name = sp.check_output(['pactl', 'get-default-sink'], text=True, timeout=3).strip()
    if not name or '\n' in name:
        raise Failure('AUDIO')
    return name+'.monitor'


def finish_process(proc, wait=0):
    if proc is None or proc.poll() is not None:
        return
    for action, timeout in ((None, wait), (proc.terminate, 1), (proc.kill, 1)):
        try:
            if action:
                action()
            proc.wait(timeout)
            return
        except sp.TimeoutExpired:
            pass


class Mic:
    """Supply the muxer with a continuous 48 kHz mono stream. Muted means no source open."""
    def __init__(self, fixture, events):
        self.fixture, self.events = fixture, events
        self.reader, self.writer = os.pipe()
        os.set_blocking(self.writer, False)
        self.want, self.done = threading.Event(), threading.Event()
        self.thread = threading.Thread(target=self.pump, daemon=True)

    def start(self, enabled):
        if enabled:
            self.want.set()
        self.thread.start()

    def close(self):
        self.done.set()
        os.close(self.reader)
        if self.thread.ident:
            self.thread.join(2)
        else:
            os.close(self.writer)

    def pump(self):
        src = None
        buf = bytearray()
        tick = time.monotonic()
        try:
            while not self.done.is_set():
                if self.want.is_set() and not src:
                    cmd = (FF + ['-re', '-f', 'lavfi', '-i', 'sine=frequency=900:sample_rate=48000',
                                 '-f', 's16le', 'pipe:1'] if self.fixture else
                           ['parec', '--raw', '--rate=48000', '--format=s16le', '--channels=1', '--latency-msec=20'])
                    try:
                        src = sp.Popen(cmd, stdin=DEV, stdout=sp.PIPE, bufsize=0)
                        os.set_blocking(src.stdout.fileno(), False)
                    except OSError:
                        self.want.clear()
                        self.events.put('MIC_ERROR')
                if src and (not self.want.is_set() or src.poll() is not None):
                    if self.want.is_set():
                        self.want.clear()
                        self.events.put('MIC_ERROR')
                    finish_process(src)
                    src.stdout.close()
                    src = None
                    buf.clear()
                if src:
                    try:
                        buf.extend(os.read(src.stdout.fileno(), 16384))
                    except BlockingIOError:
                        pass
                # 20 ms per block. Bound microphone latency after process stalls.
                if len(buf) > 9600:
                    del buf[:-3840]
                block = bytes(buf[:1920]).ljust(1920, b'\0')
                del buf[:1920]
                try:
                    os.write(self.writer, block)
                except BlockingIOError:
                    pass
                tick += .02
                self.done.wait(max(0, tick-time.monotonic()))
        except BrokenPipeError:
            pass
        finally:
            finish_process(src)
            os.close(self.writer)


def packet_timestamps(fps):
    # Iris drains several frames at once on EOF. Arrival time still matters
    # when SteamVR slows down, so do not replace the clock with frame count.
    period = f'(1/({fps}*TB))'
    # Difference of rounded boundaries also handles a coarse (e.g. 1 ms)
    # time base without accumulating rounding error at 24/30/60 fps.
    step = f'(round(N*{period})-round((N-1)*{period}))'
    # Space bursts at the nominal rate. Once arrivals resume, let the clock
    # catch up gradually rather than compressing the very next frame.
    gap = f'if(lt(PTS-PREV_INPTS,0.5*{period}),{step},round(0.75*{period}))'
    expr = f'if(eq(N,0),PTS,max(PTS,PREV_OUTPTS+{gap}))'
    return 'setts=ts=' + expr.replace(',', r'\,')


def mux_args(a, codec, pipe, output_fd):
    system = (['-re', '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=48000']
              if a.test_pattern else ['-f', 'pulse', '-i', pulse_monitor()])
    args = FF + ['-stats_period', '0.25', '-progress', 'pipe:1', '-filter_complex_threads', '1',
                 '-thread_queue_size', '64', *system, '-thread_queue_size', '64', '-probesize', '32',
                 '-analyzeduration', '1', '-f', 's16le', '-ar', '48000', '-ac', '1', '-i', f'pipe:{pipe}',
                 '-thread_queue_size', '8', '-fflags', '+genpts', '-probesize', '32', '-analyzeduration', '1',
                 '-use_wallclock_as_timestamps', '1', '-framerate', str(a.fps)]
    args += ['-f', 'hevc' if codec == 'hevc' else 'h264']
    # Neither encoder uses B frames, so DTS and PTS can share a clock.
    enc = ['-c:v', 'copy', '-bsf:v', packet_timestamps(a.fps)]
    return args + ['-i', 'pipe:0', '-filter_complex',
                   '[0:a]aresample=48000:async=1000:first_pts=0[sys];'
                   '[sys][1:a]amix=inputs=2:duration=first:normalize=0,alimiter=limit=0.96[mixed]',
                   '-map', '2:v:0', '-map', '[mixed]', *enc, '-c:a', 'aac', '-ac', '2', '-ar', '48000',
                   '-b:a', '160k', '-shortest', '-metadata', 'comment=FrameORec / '+codec,
                   '-cluster_time_limit', '1000', '-flush_packets', '1', '-f', 'matroska',
                   '-fd', str(output_fd), 'fd:']


def progress(stream, events):
    for line in stream:
        if line.startswith(b'frame='):
            events.put(('frame', int(line[6:])))


def capture(a, codec, device, mirror, output_fd, commands):
    events = queue.Queue()
    mic = Mic(a.test_pattern, events)
    mux = enc = cap = None
    ready = False
    try:
        # Open the system monitor before consuming the live loopback buffers.
        mux = sp.Popen(mux_args(a, codec, mic.reader, output_fd), stdin=sp.PIPE, stdout=sp.PIPE,
                       pass_fds=(mic.reader, output_fd), bufsize=0)
        threading.Thread(target=progress, args=(mux.stdout, events), daemon=True).start()
        mic.start(a.mic)
        encoder = cpu_args(a) if codec == 'x264' else iris_args(a, device, codec)
        enc = sp.Popen(encoder, stdin=sp.PIPE, stdout=mux.stdin, bufsize=0)
        mux.stdin.close()
        cap = sp.Popen(video_input(a, mirror), stdin=DEV, stdout=enc.stdin)
        enc.stdin.close()
        started = last = check = time.monotonic()
        frames = 0
        while True:
            now = time.monotonic()
            try:
                cmd = commands.get(timeout=.045)
            except queue.Empty:
                cmd = ''
            if cmd == 'STOP' or (a.test_pattern and ready and now-started >= a.test_pattern):
                break
            if cmd in ('MIC 0', 'MIC 1'):
                a.mic = cmd == 'MIC 1'
                (mic.want.set if a.mic else mic.want.clear)()
                report(cmd)
            while not events.empty():
                event = events.get()
                if event == 'MIC_ERROR':
                    report('MIC_ERROR')
                    a.mic = False
                elif event[1] > frames:
                    frames, last = event[1], now
                    if not ready and frames >= 3:
                        report('READY '+codec)
                        started = now
                        ready = True
            if now >= check:
                if shutil.disk_usage(a.folder).free < RESERVE:
                    report('LOW_SPACE')
                    break
                check = now+1
            if (cap.poll() is not None or mux.poll() is not None or
                    (enc and enc.poll() is not None) or now-last > (8 if ready else 10)):
                raise Failure('INTERRUPTED' if ready else 'START')
        report('FINISH')
        finish_process(cap)
        finish_process(enc, 2)
        try:
            mux.wait(4)
        except sp.TimeoutExpired:
            mux.send_signal(signal.SIGINT)
            finish_process(mux, 3)
        if not ready:
            return False
        if mux.returncode not in (0, 255):
            raise Failure('INTERRUPTED')
        return True
    finally:
        finish_process(cap)
        finish_process(enc)
        if mux and mux.poll() is None:
            mux.send_signal(signal.SIGINT)
            finish_process(mux, 2)
        mic.close()


def record_file(a, codec, device, mirror, path, commands):
    # Keep a seekable MKV from the first packet, including on an unexpected
    # shutdown. Only remove our own cancelled or empty file after muxer exit.
    with path.open('xb') as output:
        saved = None
        try:
            saved = capture(a, codec, device, mirror, output.fileno(), commands)
            return saved
        finally:
            owned = os.fstat(output.fileno())
            if saved is False or owned.st_size == 0:
                try:
                    if os.path.samestat(owned, path.lstat()):
                        output.close()
                        path.unlink()
                except FileNotFoundError:
                    pass


def duration(path):
    try:
        info = sp.check_output(['ffprobe', '-v', 'error', '-select_streams', 'v:0',
                                '-show_entries', 'stream=codec_name:format=duration', '-of', 'csv=p=0',
                                str(path)], timeout=15, text=True).splitlines()
        return float(info[-1]) if len(info) >= 2 else 0
    except (OSError, ValueError, sp.SubprocessError):
        return 0


def export(a, path, seconds):
    mp4 = path.with_suffix('.mp4')
    if a.mkv_only:
        return
    if shutil.disk_usage(path.parent).free < path.stat().st_size + RESERVE:
        report('MKV_ONLY')
        return
    report('EXPORT')
    try:
        sp.run(FF+['-i', str(path), '-map', '0:v', '-map', '0:a', '-c', 'copy',
                   '-movflags', '+faststart', str(mp4)], check=True)
        if not a.discord or mp4.stat().st_size <= a.discord * 1000000:
            return
        target = path.with_name(path.stem+f'_discord_{a.discord}MB.mp4')
        rate = int(a.discord*7600/seconds)-96
        if rate < 100 or shutil.disk_usage(path.parent).free < a.discord*1000000+RESERVE:
            report('SIZE_LIMIT')
            return
        # Offline, low priority. The MKV and lossless remux always survive.
        sp.run(['nice', '-n', '12', *FF, '-i', str(mp4), '-vf', 'scale=1280:720:flags=fast_bilinear',
                '-c:v', 'libx264', '-threads', '2', '-preset', 'veryfast', '-b:v', f'{rate}k',
                '-maxrate', f'{rate}k', '-bufsize', f'{rate}k', '-c:a', 'aac', '-b:a', '96k',
                '-movflags', '+faststart', str(target)], check=True)
        if target.stat().st_size > a.discord*1000000:
            report('SIZE_LIMIT')
    except (sp.SubprocessError, OSError):
        report('MKV_ONLY' if not mp4.is_file() else 'SIZE_LIMIT')


def listen(commands):
    pending = b''
    while True:
        part = os.read(0, 512)
        if not part:
            commands.put('STOP')
            return
        pending += part
        while b'\n' in pending:
            line, pending = pending.split(b'\n', 1)
            commands.put(line.decode('ascii', 'ignore').strip())
        if len(pending)>512:
            pending = b''


def run(a):
    if not a.all_cores and hasattr(os, 'sched_getaffinity'):
        cores = os.sched_getaffinity(0) & {4, 5, 6, 7}
        if cores:
            os.sched_setaffinity(0, cores)
    a.folder = a.folder.expanduser().resolve()
    a.folder.mkdir(mode=0o700, parents=True, exist_ok=True)
    if not os.access(a.folder, os.W_OK) or shutil.disk_usage(a.folder).free < RESERVE:
        raise Failure('SPACE')
    if not all(shutil.which(x) for x in ('ffmpeg', 'ffprobe')):
        raise Failure('TOOLS')
    mirror = None if a.test_pattern else node('SteamVR')
    if not a.test_pattern and not mirror:
        raise Failure('MIRROR')
    device = node('qcom-iris-encoder') if shutil.which('stdbuf') and shutil.which('v4l2-ctl') else None
    if not device and a.codec in ('h264', 'hevc'):
        raise Failure('HARDWARE')
    commands = queue.Queue()
    for sig in (signal.SIGTERM, signal.SIGINT):
        signal.signal(sig, lambda *_: commands.put('STOP'))
    if not a.test_pattern or a.controlled:
        threading.Thread(target=listen, args=(commands,), daemon=True).start()
    codecs = (['h264', 'x264'] if device else ['x264']) if a.codec == 'auto' else [a.codec]
    for codec in codecs:
        stamp = datetime.datetime.now().strftime('%Y-%m-%d_%H-%M-%S_%f')
        path = a.folder / f'FrameORec_{stamp}.mkv'
        report('START '+codec)
        try:
            saved = record_file(a, codec, device, mirror, path, commands)
        except Failure as err:
            if str(err) == 'START' and codec != codecs[-1]:
                continue
            raise
        if not saved:
            report('CANCEL')
            return
        secs = duration(path)
        if secs <= 0 or (a.test_pattern and secs < a.test_pattern*.8):
            raise Failure('FILE')
        export(a, path, secs)
        report('DONE '+path.name)
        return


if __name__ == '__main__':
    os.umask(0o077)
    try:
        run(options())
    except Failure as exc:
        report('ERROR '+str(exc))
        sys.exit(1)
    except (OSError, sp.SubprocessError) as exc:
        print(exc, file=sys.stderr)
        report('ERROR '+('SPACE' if getattr(exc, 'errno', None) == errno.ENOSPC else 'SYSTEM'))
        sys.exit(1)
