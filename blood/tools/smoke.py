#!/usr/bin/env python3
"""Starts the packed app against tools/mock_core.py, checks that it logs in, and saves pictures of
the window: smoke.py APP FOLDER. On Linux it wants an X display and xdotool; on macOS the password
goes in the Keychain, as nothing there may type into a window."""
import os, subprocess as sp, sys, tempfile, threading, time
app, out = sys.argv[1], sys.argv[2]
mac = sys.platform == "darwin"
os.makedirs(out, exist_ok=True)
here = os.path.dirname(os.path.abspath(__file__))
core = sp.Popen([sys.executable, here + "/mock_core.py", "--format"], stdout=sp.PIPE, text=True)
port = core.stdout.readline().strip()
said = []
threading.Thread(target=lambda: said.extend(l.strip() for l in core.stdout), daemon=True).start()
said_now = lambda text: any(text in l for l in said)
login = f"test@127.0.0.1:{port}"
env = dict(os.environ, XDG_CONFIG_HOME=tempfile.mkdtemp(), LANG="nb_NO.UTF-8")
run = lambda *a: sp.run(a, check=True, env=env)
if mac:
    folder = env["XDG_CONFIG_HOME"] + "/quasselglow"
    os.makedirs(folder)
    open(folder + "/blood-connection", "w").write(f"host=127.0.0.1\nport={port}\nuser=test\ntrust=true\nremember=true\non_start=true\nreconnect=true\nkeyring={login}\n")
    run("security", "add-generic-password", "-s", "QuasselGlow", "-a", login, "-w", "test", "-A")
def shot(name):
    if mac: run("screencapture", "-x", f"{out}/{name}.png")
    else: run("import", "-window", "root", f"{out}/{name}.png")
def click(x, y): run("xdotool", "mousemove", str(x), str(y), "click", "1"); time.sleep(0.2)
p = sp.Popen([app], env=env)
ok = False
try:
    time.sleep(5)
    if not mac:
        window = sp.run(["xdotool", "search", "--name", "Quassel Glow"], capture_output=True, text=True, env=env).stdout.split()[0]
        run("xdotool", "windowfocus", window)
        for x, y, text in ((880, 239, "127.0.0.1"), (1200, 239, port), (860, 289, "test"), (1120, 289, "test")):
            click(x, y); run("xdotool", "key", "ctrl+a"); run("xdotool", "type", text)
        click(850, 415); click(820, 456); time.sleep(3)
        click(660, 764); run("xdotool", "type", "hei"); run("xdotool", "key", "Return"); time.sleep(2)
        ok = said_now("hei")
    else:
        time.sleep(3)
        ok = bool(sp.run(["lsof", "-a", "-p", str(p.pid), f"-iTCP:{port}", "-sTCP:ESTABLISHED"], capture_output=True).stdout)
    shot("window")
    ok = ok and p.poll() is None
finally:
    print("the app", "runs" if p.poll() is None else f"ended with {p.returncode}", "| the core heard:", said)
    p.kill(); core.kill()
    if mac: sp.run(["security", "delete-generic-password", "-s", "QuasselGlow", "-a", login], capture_output=True)
sys.exit(0 if ok else 1)
