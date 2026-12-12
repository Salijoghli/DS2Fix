# Short in-game video clips from the game's own picture (test session only, the game stays in the background).
#   rec = record.Recorder(); rec.start(); ...drive the game...; frames = rec.stop()
#   record.clip(frames, 'caption', 'out.mp4')  or  record.write_video('all.mp4', [record.title('text'), frames_with_caption, ...])
# A screenshot request (drv K_SHOT) goes out every `interval` s; DS2Fix captures the back buffer at the next frame and
# writes <id>.bmp off the render thread. Frames are placed by request time and resampled to a steady fps.
# python -I tools/session/record.py <seconds> <caption> <out.mp4> : record that long from now into one clip.
import os
import random
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

W, H, FPS = 1280, 720, 25


class Recorder:
    def __init__(self, interval=0.04):
        self.interval = interval
        self.reqs = []  # (time, id)
        self.frames = []  # (time, small RGB numpy image)
        self._stop = threading.Event()

    def _post(self):
        while not self._stop.is_set():
            sid = random.randrange(1, 1 << 31)
            if drv.post(drv.K_SHOT, 0, sid):
                self.reqs.append((time.time(), sid))
            time.sleep(self.interval)

    def _collect(self):
        import cv2
        done = set()
        while True:
            pending = [(t, s) for t, s in self.reqs if s not in done]
            if self._stop.is_set() and (not pending or time.time() > self._deadline):
                break
            for t, s in pending:
                p = os.path.join(drv.SHOT_DIR, '%d.bmp' % s)
                if os.path.exists(p):
                    im = cv2.imread(p)
                    if im is None:
                        continue  # still being renamed into place
                    self.frames.append((t, cv2.resize(im, (W, H), interpolation=cv2.INTER_AREA)))
                    done.add(s)
                    try:
                        os.remove(p)
                    except OSError:
                        pass
            time.sleep(0.01)

    def start(self):
        self.t0 = time.time()
        self._deadline = 1e18
        self._threads = [threading.Thread(target=self._post, daemon=True),
                         threading.Thread(target=self._collect, daemon=True)]
        for th in self._threads:
            th.start()
        return self

    def stop(self):
        self.t1 = time.time()
        self._deadline = self.t1 + 8
        self._stop.set()
        for th in self._threads:
            th.join()
        self.frames.sort(key=lambda f: f[0])
        return self.frames


def caption(img, text, sub=''):
    import cv2
    out = img.copy()
    bar = 64 if not sub else 100
    out[:bar] = (out[:bar] * 0.25).astype(out.dtype)
    cv2.putText(out, text, (24, 44), cv2.FONT_HERSHEY_SIMPLEX, 1.2, (255, 255, 255), 2, cv2.LINE_AA)
    if sub:
        cv2.putText(out, sub, (24, 84), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (200, 230, 255), 2, cv2.LINE_AA)
    return out


def resample(frames, text='', sub='', fps=FPS):
    """Frames (time, image) -> a list of images at a steady fps (each slot shows the newest frame taken by then)."""
    if not frames:
        return []
    t0, t1 = frames[0][0], frames[-1][0]
    out, i = [], 0
    n = max(1, int((t1 - t0) * fps) + 1)
    for k in range(n):
        t = t0 + k / fps
        while i + 1 < len(frames) and frames[i + 1][0] <= t:
            i += 1
        out.append(caption(frames[i][1], text, sub) if text else frames[i][1])
    return out


def title(text, sub='', seconds=1.0, fps=FPS):
    import cv2
    import numpy as np
    img = np.zeros((H, W, 3), np.uint8)
    for j, (s, scale, y) in enumerate(((text, 1.4, H // 2 - 10), (sub, 0.9, H // 2 + 50))):
        if not s:
            continue
        (tw, _), _ = cv2.getTextSize(s, cv2.FONT_HERSHEY_SIMPLEX, scale, 2)
        cv2.putText(img, s, ((W - tw) // 2, y), cv2.FONT_HERSHEY_SIMPLEX, scale, (255, 255, 255) if j == 0 else
                    (200, 230, 255), 2, cv2.LINE_AA)
    return [img] * int(seconds * fps)


def write_video(path, parts, fps=FPS):
    """parts: lists of images; H.264 (avc1) where cv2 has it, else mp4v. Returns the codec used."""
    import cv2
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    for codec in ('avc1', 'mp4v'):
        w = cv2.VideoWriter(path, cv2.VideoWriter_fourcc(*codec), fps, (W, H))
        if w.isOpened():
            break
    for part in parts:
        for img in part:
            w.write(img)
    w.release()
    return codec


def clip(frames, text, path, sub=''):
    return write_video(path, [resample(frames, text, sub)])


if __name__ == '__main__':
    secs, text, out = float(sys.argv[1]), sys.argv[2], sys.argv[3]
    r = Recorder().start()
    time.sleep(secs)
    f = r.stop()
    print('%d frames in %.1f s, codec %s -> %s' % (len(f), r.t1 - r.t0, clip(f, text, out), out))
