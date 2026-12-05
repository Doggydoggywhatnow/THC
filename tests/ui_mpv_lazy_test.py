#!/usr/bin/env python3
"""libmpv is loaded when something first needs it, not at start-up (#29: loading it pulls in FFmpeg and friends, about 35 MB
that a music-only session never uses). Runs the real THC in a headless X server (xvfb-run); THC logs "THC: libmpv loaded"
when it loads it. Skipped (exit 77) where xvfb-run, THC or libmpv is missing."""
import os, shutil, subprocess, sys, tempfile

thc = sys.argv[1] if len(sys.argv) > 1 else "build/thc"
xvfb = shutil.which("xvfb-run")
have_libmpv = any(os.path.exists(p) for p in ("/usr/lib/x86_64-linux-gnu/libmpv.so.2", "/usr/lib/libmpv.so.2", "/usr/lib64/libmpv.so.2")) \
    or bool(os.environ.get("THC_LIBMPV"))
if not xvfb or not os.path.exists(thc) or not have_libmpv:
    print("SKIP: xvfb-run, thc or libmpv not found")
    sys.exit(77)

failures = 0


def check(cond, what):
    global failures
    if not cond:
        failures += 1
        print("FAILED:", what)


root = tempfile.mkdtemp(prefix="thc-ui-lazy-")
data = os.path.join(root, "xdg", "THC", "THC")
music = os.path.join(root, "Music")
os.makedirs(data)
os.makedirs(music)
fakebin = os.path.join(root, "bin")
os.makedirs(fakebin)
fake = os.path.join(fakebin, "yt-dlp")
open(fake, "w").write("#!/bin/sh\ncat <<'JSON'\n"
                      '{"_type":"playlist","id":"q","title":"q","entries":['
                      '{"_type":"url","ie_key":"Youtube","id":"dQw4w9WgXcQ","url":"https://www.youtube.com/watch?v=dQw4w9WgXcQ","title":"First"},'
                      '{"_type":"url","ie_key":"Youtube","id":"aaaaaaaaaaa","url":"https://www.youtube.com/watch?v=aaaaaaaaaaa","title":"Second"}]}\n'
                      "JSON\n")
os.chmod(fake, 0o755)


def run(keys, extra=""):
    open(os.path.join(data, "settings.ini"), "w").write("setup_done = 1\nmusic_dir = %s\nvideo_thumbs = 0\n%s" % (music, extra))
    env = dict(os.environ, XDG_DATA_HOME=os.path.join(root, "xdg"), SDL_AUDIO_DRIVER="dummy",
               PATH=fakebin + os.pathsep + os.environ.get("PATH", ""),
               THC_KEYS=",".join(["wait", "wait"] + keys + ["wait", "wait"]))
    env.pop("THC_SCREENSHOT", None)
    r = subprocess.run([xvfb, "-a", "-s", "-screen 0 1280x800x24", thc], env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, text=True, timeout=120)
    return r.returncode, r.stdout + r.stderr


# 1. an idle session, even one that visits the music and audiobook tabs, never loads libmpv
rc, out = run(["click:262:36", "wait", "click:386:36", "wait", "click:160:36"])
check(rc == 0, "runs")
check("libmpv loaded" not in out and "libmpv not found" not in out, "libmpv is not loaded at start-up or by browsing music")

# 2. the first thing that needs it loads it: a YouTube search (allowed)
rc, out = run(["click:675:36", "wait", "text:hello", "wait", "Return", "wait", "wait", "wait"], "youtube_allowed = 1\n")
check(rc == 0, "runs")
check("THC: libmpv loaded" in out, "a YouTube search loads libmpv when it needs it")

shutil.rmtree(root, ignore_errors=True)
if failures:
    sys.exit(1)
print("ok")
