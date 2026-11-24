"""
AS.AUDIO Same Diff v0.9.0  |  Flask + pywebview launcher
Drop a reference mix plus one or two masters; get a full mastering comparison.
Run: python3 server.py
"""

import json
import os
import shutil
import sys
import tempfile
import threading
import traceback
import uuid

import soundfile as sf
from flask import Flask, Response, jsonify, request, send_file

import analysis

APP_NAME = "AS.AUDIO Same Diff"
OLD_APP_NAMES = ["AS.AUDIO Master Compare"]   # settings are carried over from these
APP_VERSION = "0.9.4"
PORT = 5763
HTML = "same-diff.html"

BASE_DIR = getattr(sys, "_MEIPASS", os.path.dirname(os.path.abspath(__file__)))
# Places the UI file can live: PyInstaller's _MEIPASS (Contents/Frameworks), the .app's
# Contents/Resources, next to the executable, and next to this script when run from source.
_exe_dir = os.path.dirname(os.path.abspath(sys.executable))
HTML_CANDIDATES = [
    os.path.join(BASE_DIR, HTML),
    os.path.join(_exe_dir, "..", "Resources", HTML),
    os.path.join(_exe_dir, "_internal", HTML),
    os.path.join(os.path.dirname(os.path.abspath(__file__)), HTML),
]
LOG_PATH = os.path.expanduser(f"~/Library/Logs/{APP_NAME}.log")
SETTINGS_DIR = os.path.expanduser(f"~/Library/Application Support/{APP_NAME}")
SETTINGS_PATH = os.path.join(SETTINGS_DIR, "settings.json")
UPLOAD_DIR = tempfile.mkdtemp(prefix="samediff_")

DEFAULT_SETTINGS = {
    "tp_ceiling": -1.0,
    "balance_tol": 0.5,
    "streaming_target": -14.0,
    "codec_check": True,
}

app = Flask(__name__, static_folder=None)
app.config["MAX_CONTENT_LENGTH"] = 4 * 1024 ** 3

SLOTS = {}          # slot -> {"path": str, "meta": dict, "temp": bool}
JOBS = {}           # id -> job dict
LAST_REPORT = {}    # "report": dict


# ─────────────────────────────────────────── settings

def _migrate_settings():
    """First run after the rename: copy settings from the old app's folder (never moves or deletes it)."""
    if os.path.exists(SETTINGS_PATH):
        return
    for old in OLD_APP_NAMES:
        p = os.path.expanduser(f"~/Library/Application Support/{old}/settings.json")
        if os.path.isfile(p):
            try:
                os.makedirs(SETTINGS_DIR, exist_ok=True)
                shutil.copy2(p, SETTINGS_PATH)
            except OSError:
                pass
            return


def load_settings():
    _migrate_settings()
    s = dict(DEFAULT_SETTINGS)
    try:
        with open(SETTINGS_PATH) as f:
            saved = json.load(f)
        # only known keys (drops the old API key/model from 0.2.0 settings files)
        s.update({k: v for k, v in saved.items() if k in DEFAULT_SETTINGS})
    except Exception:
        pass
    return s


def save_settings(s):
    os.makedirs(SETTINGS_DIR, exist_ok=True)
    tmp = SETTINGS_PATH + ".tmp"
    with open(tmp, "w") as f:
        json.dump(s, f, indent=2)
    os.replace(tmp, SETTINGS_PATH)


@app.route("/")
def index():
    for p in HTML_CANDIDATES:
        if os.path.isfile(p):
            with open(p, encoding="utf-8") as f:
                return Response(f.read(), mimetype="text/html")
    tried = "".join(f"<li>{p}</li>" for p in HTML_CANDIDATES)
    log(f"UI file not found. Tried: {HTML_CANDIDATES}")
    return Response(f"<body style='font-family:-apple-system;background:#0e0e0f;color:#e7e5e0;padding:24px'>"
                    f"<h3>Same Diff couldn't find its interface file</h3><p>Looked in:</p><ul>{tried}</ul>"
                    f"<p>Log: {LOG_PATH}</p></body>", status=500, mimetype="text/html")


@app.route("/api/ping")
def ping():
    return jsonify({"app": APP_NAME, "version": APP_VERSION})


@app.route("/api/settings", methods=["GET"])
def get_settings():
    s = load_settings()
    s["app_version"] = APP_VERSION
    return jsonify(s)


@app.route("/api/settings", methods=["POST"])
def post_settings():
    s = load_settings()
    body = request.get_json(force=True) or {}
    for k in DEFAULT_SETTINGS:
        if k not in body:
            continue
        v = body[k]
        if k in ("tp_ceiling", "balance_tol", "streaming_target"):
            try:
                v = float(v)
            except (TypeError, ValueError):
                continue
        elif k == "codec_check":
            v = bool(v)
        s[k] = v
    save_settings(s)
    return get_settings()


# ─────────────────────────────────────────── files

def overview_peaks(path, n=120):
    """Thumbnail envelope in n bins: peak and RMS (both 0..1 linear).
    Mastered files sit near full scale almost everywhere, so the slot draws the RMS
    (which shows the song's sections) with the peak as a faint outline."""
    info = sf.info(path)
    bs = max(1024, info.frames // n + 1)
    pk, rms = [], []
    for blk in sf.blocks(path, blocksize=bs, dtype="float32", always_2d=True):
        if not len(blk):
            continue
        b = blk[:, :2]
        pk.append(float(abs(b).max()))
        rms.append(float((b.astype("float64") ** 2).mean() ** 0.5))
    return [round(v, 4) for v in pk[:n]], [round(v, 4) for v in rms[:n]]


def describe(path):
    info = sf.info(path)
    try:
        peaks, rms = overview_peaks(path)
    except Exception:
        peaks, rms = [], []
    return {
        "peaks": peaks,
        "rms": rms,
        "name": os.path.basename(path),
        "sample_rate": info.samplerate,
        "channels": info.channels,
        "duration": round(info.duration, 2),
        "subtype": info.subtype,
        "format": info.format,
        "size": os.path.getsize(path),
    }


def _drop_slot(slot):
    old = SLOTS.pop(slot, None)
    if old and old.get("temp"):
        try:
            os.remove(old["path"])
        except OSError:
            pass


@app.route("/api/upload", methods=["POST"])
def upload():
    slot = request.form.get("slot")
    f = request.files.get("file")
    if slot not in ("ref", "a", "b") or not f:
        return jsonify({"error": "Missing slot or file"}), 400
    _drop_slot(slot)
    safe = os.path.basename(f.filename) or "audio"
    path = os.path.join(UPLOAD_DIR, f"{slot}_{uuid.uuid4().hex[:6]}_{safe}")
    f.save(path)
    try:
        meta = describe(path)
        meta["name"] = safe
    except Exception as e:
        os.remove(path)
        return jsonify({"error": f"Couldn't read audio: {e}"}), 400
    SLOTS[slot] = {"path": path, "meta": meta, "temp": True}
    return jsonify(meta)


@app.route("/api/register", methods=["POST"])
def register():
    body = request.get_json(force=True) or {}
    slot, path = body.get("slot"), body.get("path")
    if slot not in ("ref", "a", "b") or not path or not os.path.isfile(path):
        return jsonify({"error": "File not found"}), 400
    try:
        meta = describe(path)
    except Exception as e:
        return jsonify({"error": f"Couldn't read audio: {e}"}), 400
    _drop_slot(slot)
    SLOTS[slot] = {"path": path, "meta": meta, "temp": False}
    return jsonify(meta)


@app.route("/api/clear", methods=["POST"])
def clear():
    slot = (request.get_json(force=True) or {}).get("slot")
    _drop_slot(slot)
    return jsonify({"ok": True})


@app.route("/api/swap", methods=["POST"])
def swap():
    a, b = SLOTS.get("a"), SLOTS.get("b")
    SLOTS.pop("a", None)
    SLOTS.pop("b", None)
    if b:
        SLOTS["a"] = b
    if a:
        SLOTS["b"] = a
    return jsonify({"a": SLOTS.get("a", {}).get("meta"), "b": SLOTS.get("b", {}).get("meta")})


# ─────────────────────────────────────────── analysis jobs

# ─────────────────────────────────────────── playback

_PCM_CACHE = {}   # source path -> converted 16-bit WAV path (fallback for the player)


@app.route("/api/audio/<slot>")
def audio(slot):
    """Stream a slot's file to the player. ?pcm16=1 serves a 16-bit WAV copy for
    formats the web view can't decode (it never modifies the original)."""
    s = SLOTS.get(slot)
    if not s or not os.path.isfile(s["path"]):
        return jsonify({"error": "No file in that slot"}), 404
    path = s["path"]
    if request.args.get("pcm16"):
        out = _PCM_CACHE.get(path)
        if not out or not os.path.isfile(out):
            out = os.path.join(UPLOAD_DIR, f"play_{slot}_{uuid.uuid4().hex[:6]}.wav")
            info = sf.info(path)
            with sf.SoundFile(out, "w", samplerate=info.samplerate, channels=min(2, info.channels), subtype="PCM_16") as w:
                for blk in sf.blocks(path, blocksize=65536, dtype="float32", always_2d=True):
                    w.write(blk[:, :2])
            _PCM_CACHE[path] = out
        return send_file(out, mimetype="audio/wav", conditional=True)
    ext = os.path.splitext(path)[1].lower()
    mime = {".wav": "audio/wav", ".aif": "audio/aiff", ".aiff": "audio/aiff", ".flac": "audio/flac",
            ".mp3": "audio/mpeg"}.get(ext, "application/octet-stream")
    return send_file(path, mimetype=mime, conditional=True)


@app.route("/api/analyze", methods=["POST"])
def analyze():
    if "ref" not in SLOTS or "a" not in SLOTS:
        return jsonify({"error": "Add a reference mix and at least one master"}), 400
    _cancel_all()
    body = request.get_json(force=True) or {}
    settings = load_settings()
    for k in ("ref", "a", "b"):
        if body.get(f"label_{k}"):
            settings[f"label_{k}"] = body[f"label_{k}"]
    paths = {k: SLOTS[k]["path"] for k in ("ref", "a", "b") if k in SLOTS}
    names = {k: SLOTS[k]["meta"]["name"] for k in paths}
    jid = uuid.uuid4().hex[:8]
    job = {"id": jid, "state": "running", "stage": "Queued", "progress": 0.0, "log": [], "error": None,
           "report": None, "paths": paths, "names": names, "settings": settings, "cache": {},
           "cancel": threading.Event()}
    JOBS[jid] = job
    _start(job)
    return jsonify({"id": jid})


def _start(job):
    job["cancel"] = threading.Event()
    job["state"] = "running"
    job["error"] = None

    def prog(stage, frac):
        if job["log"] and job["log"][-1]["stage"] != stage:
            job["log"][-1]["done"] = True
        if not job["log"] or job["log"][-1]["stage"] != stage:
            job["log"].append({"stage": stage, "done": stage == "Done"})
        job["log"][-1].pop("stopped", None)
        job["stage"], job["progress"] = stage, frac

    def work():
        try:
            rep = analysis.run(job["paths"], job["settings"], prog, job["names"],
                               cache=job["cache"], should_stop=job["cancel"].is_set)
            job["report"] = rep
            LAST_REPORT["report"] = rep
            job["cache"] = {}          # free audio memory once finished
            for l in job["log"]:
                l["done"] = True
            job["state"] = "done"
        except analysis.Cancelled:
            if job["log"] and not job["log"][-1]["done"]:
                job["log"][-1]["stopped"] = True
            job["state"] = "stopped"
        except Exception as e:
            traceback.print_exc()
            job["error"] = str(e)
            job["state"] = "error"
            job["cache"] = {}

    threading.Thread(target=work, daemon=True).start()


def _cancel_all():
    for j in JOBS.values():
        if j["state"] == "running":
            j["cancel"].set()


@app.route("/api/stop/<jid>", methods=["POST"])
def stop(jid):
    job = JOBS.get(jid)
    if not job:
        return jsonify({"error": "Unknown job"}), 404
    job["cancel"].set()
    return jsonify({"ok": True})


@app.route("/api/resume/<jid>", methods=["POST"])
def resume(jid):
    job = JOBS.get(jid)
    if not job or job["state"] != "stopped":
        return jsonify({"error": "Nothing to resume"}), 400
    current = {k: SLOTS[k]["path"] for k in ("ref", "a", "b") if k in SLOTS}
    if current != job["paths"]:
        return jsonify({"error": "Files changed since stopping — start a new analysis"}), 409
    _start(job)
    return jsonify({"id": jid})


@app.route("/api/reset", methods=["POST"])
def reset():
    _cancel_all()
    for slot in list(SLOTS):
        _drop_slot(slot)
    JOBS.clear()
    LAST_REPORT.clear()
    return jsonify({"ok": True})


@app.route("/api/job/<jid>")
def job_status(jid):
    job = JOBS.get(jid)
    if not job:
        return jsonify({"error": "Unknown job"}), 404
    out = {k: job[k] for k in ("id", "state", "stage", "progress", "log", "error")}
    if job["state"] == "done":
        out["report"] = job["report"]
    return jsonify(out)


# ─────────────────────────────────────────── native bridge (pywebview)

class Api:
    _window = None

    def fit(self, width, height):
        """Resize the window and keep it centred on its screen."""
        try:
            import webview
            w, h = int(width), int(height)
            scr = webview.screens[0] if webview.screens else None
            if scr:
                w, h = min(w, scr.width - 40), min(h, scr.height - 60)
            x0, y0 = self._window.x, self._window.y
            ow, oh = self._window.width, self._window.height
            self._window.resize(w, h)
            if scr:
                nx = max(scr.x if hasattr(scr, "x") else 0, x0 - (w - ow) // 2)
                ny = max(scr.y if hasattr(scr, "y") else 0, y0 - (h - oh) // 2)
                nx = min(nx, scr.width - w)
                ny = min(max(ny, 25), scr.height - h)
                self._window.move(nx, ny)
        except Exception:
            traceback.print_exc()
        return True

    def pick_file(self):
        import webview
        types = ("Audio files (*.wav;*.aif;*.aiff;*.flac;*.mp3)", "All files (*.*)")
        res = self._window.create_file_dialog(webview.OPEN_DIALOG, allow_multiple=False, file_types=types)
        return res[0] if res else None

    def save_report(self, html, json_text, suggested):
        import webview
        res = self._window.create_file_dialog(webview.SAVE_DIALOG, save_filename=suggested + ".html")
        if not res:
            return None
        path = res if isinstance(res, str) else res[0]
        if not path.lower().endswith(".html"):
            path += ".html"
        # safe-by-default: never overwrite silently — add a suffix if the file exists
        base, ext = os.path.splitext(path)
        n = 2
        while os.path.exists(path):
            path = f"{base} ({n}){ext}"
            n += 1
        with open(path, "w", encoding="utf-8") as f:
            f.write(html)
        jpath = os.path.splitext(path)[0] + ".json"
        if not os.path.exists(jpath):
            with open(jpath, "w", encoding="utf-8") as f:
                f.write(json_text)
        return path


def log(msg):
    try:
        os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
        import datetime
        with open(LOG_PATH, "a") as f:
            f.write(f"{datetime.datetime.now():%Y-%m-%d %H:%M:%S}  v{APP_VERSION}  {msg}\n")
    except Exception:
        pass


def make_http_server():
    """Bind our own server before opening the window. If 5763 is taken (another copy or
    another tool), fall back to a free port, so the window never shows someone else's server."""
    from werkzeug.serving import make_server
    for port in (PORT, 0):
        try:
            srv = make_server("127.0.0.1", port, app, threaded=True)
            if port != PORT:
                log(f"Port {PORT} busy; using {srv.server_port}")
            return srv
        except (OSError, SystemExit) as e:   # werkzeug exits instead of raising when the port is busy
            log(f"Could not bind port {port}: {e!r}")
    raise RuntimeError("No free port for the local server")


def run_flask():
    srv = make_http_server()
    print(f" * Serving on http://127.0.0.1:{srv.server_port}")
    srv.serve_forever()


def cleanup():
    shutil.rmtree(UPLOAD_DIR, ignore_errors=True)


if __name__ == "__main__":
    import atexit
    atexit.register(cleanup)
    if "--headless" in sys.argv:
        run_flask()
    else:
        import webview
        srv = make_http_server()
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        log(f"Started on port {srv.server_port}; UI file: "
            f"{next((p for p in HTML_CANDIDATES if os.path.isfile(p)), 'NOT FOUND')}")
        api = Api()
        window = webview.create_window(
            f"Same Diff {APP_VERSION}",
            f"http://127.0.0.1:{srv.server_port}",
            width=900,
            height=520,
            min_size=(760, 500),
            resizable=True,
            background_color="#0f0f10",
            js_api=api,
        )
        api._window = window
        webview.start()
