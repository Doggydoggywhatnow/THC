#!/usr/bin/env python3
"""End-to-end test of the YouTube portal's consent prompt (0.4.0), run against the real THC in a headless X server
(xvfb-run). THC_KEYS makes THC click and press keys itself, then exit; the result is read from settings.ini.
Skipped (exit 77) where xvfb-run or THC is missing."""
import os, re, shutil, subprocess, sys, tempfile

thc = sys.argv[1] if len(sys.argv) > 1 else "build/thc"
xvfb = shutil.which("xvfb-run")
if not xvfb or not os.path.exists(thc):
    print("SKIP: xvfb-run or thc not found")
    sys.exit(77)

failures = 0


def check(cond, what):
    global failures
    if not cond:
        failures += 1
        print("FAILED:", what)


root = tempfile.mkdtemp(prefix="thc-ui-yt-")
data = os.path.join(root, "xdg", "THC", "THC")
video = os.path.join(root, "Videos")
os.makedirs(data)
os.makedirs(video)
log = os.path.join(root, "ytdlp-calls.log")
# a yt-dlp stand-in on PATH that records every call: with no consent it must never be started
fakebin = os.path.join(root, "bin")
os.makedirs(fakebin)
fake = os.path.join(fakebin, "yt-dlp")
open(fake, "w").write("#!/bin/sh\necho \"$*\" >> %s\ncat <<'JSON'\n"
                      '{"_type":"playlist","id":"q","title":"q","entries":['
                      '{"_type":"url","ie_key":"Youtube","id":"dQw4w9WgXcQ","url":"https://www.youtube.com/watch?v=dQw4w9WgXcQ","title":"First result"},'
                      '{"_type":"url","ie_key":"Youtube","id":"aaaaaaaaaaa","url":"https://www.youtube.com/watch?v=aaaaaaaaaaa","title":"Second result"}]}\n'
                      "JSON\n" % log)
os.chmod(fake, 0o755)


def write_settings(extra=""):
    open(os.path.join(data, "settings.ini"), "w").write("setup_done = 1\nvideo_dir = %s\n%s" % (video, extra))


def value(key):
    m = re.search(r"^%s = (.*)$" % re.escape(key), open(os.path.join(data, "settings.ini")).read(), re.M)
    return m.group(1).strip() if m else None


def run(keys):
    env = dict(os.environ, XDG_DATA_HOME=os.path.join(root, "xdg"), SDL_AUDIO_DRIVER="dummy",
               PATH=fakebin + os.pathsep + os.environ.get("PATH", ""),
               THC_KEYS=",".join(["wait", "wait"] + keys + ["wait", "wait"]))
    env.pop("THC_SCREENSHOT", None)
    r = subprocess.run([xvfb, "-a", "-s", "-screen 0 1280x800x24", thc], env=env, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, timeout=120)
    return r.returncode


TAB = "click:675:36"          # the YouTube tab in a 1280x800 window
NOT_NOW, ALLOW = "click:530:485", "click:749:485"

# 1. off by default; opening the portal asks, "Not now" changes nothing
write_settings()
check(run([TAB, "wait", NOT_NOW]) == 0, "runs")
check(value("youtube_allowed") == "0", "consent is off by default and after Not now")
check(not os.path.exists(log), "yt-dlp was never started without consent")

# 2. a click outside the prompt does not allow it; Allow does
check(run([TAB, "wait", "click:100:700"]) == 0 and value("youtube_allowed") == "0", "a click elsewhere does not allow it")
check(run([TAB, "wait", ALLOW]) == 0, "runs")
check(value("youtube_allowed") == "1", "Allow YouTube turns it on")

# 3. once allowed it stays allowed across a restart, and hiding the tab does not change consent
write_settings("youtube_allowed = 1\nyoutube_tab = 0\n")
check(run([]) == 0 and value("youtube_allowed") == "1" and value("youtube_tab") == "0", "consent survives; the tab can be hidden")

# 4. allowed: typing a search and pressing Enter reaches yt-dlp (through MPV's hook), once, with the query as one argument
if not os.path.exists("/usr/lib/x86_64-linux-gnu/libmpv.so.2") and not shutil.which("mpv") and not os.environ.get("THC_LIBMPV"):
    print("note: libmpv not found, skipping the search step")
else:
    write_settings("youtube_allowed = 1\n")
    try:
        os.remove(log)
    except OSError:
        pass
    check(run([TAB, "wait", "text:hello world", "wait", "Return", "wait", "wait", "wait"]) == 0, "runs")
    calls = open(log).read().splitlines() if os.path.exists(log) else []
    check(len(calls) == 1, "one yt-dlp call for one search (got %d)" % len(calls))
    check(calls and "-- ytsearch20:hello world" in calls[0], "the query is one argument after --")
    # and without consent the same keys do nothing at all
    write_settings("youtube_allowed = 0\n")
    os.remove(log)
    check(run([TAB, "wait", "click:530:485", "text:hello world", "wait", "Return", "wait", "wait"]) == 0, "runs")
    check(not os.path.exists(log), "no consent: yt-dlp is never started")

shutil.rmtree(root, ignore_errors=True)
if failures:
    print("%d failure(s)" % failures)
    sys.exit(1)
print("ok")
