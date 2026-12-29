"""Écart au micro quand un téléphone mène et que ce PC est invité : chacun joue seul, à tour de rôle, dans un seul enregistrement.
usage : H=<appareil adb> mesure_invite.py [volume du téléphone]   (l'écoute doit être en pause, avec un morceau choisi)"""
import json, os, subprocess, sys, tempfile, threading, time
from pathlib import Path
import numpy as np

FS = 48000; R = Path(__file__).parent.parent; ADB = os.path.expanduser("~/Android/platform-tools/adb"); H = os.environ["H"]
CACHE = Path(tempfile.gettempdir()) / "musync2-cache"


def sh(c): return subprocess.run([ADB, "-s", H, "shell", c], capture_output=True, text=True, timeout=10).stdout
def lit_vol(): return int(sh("cmd media_session volume --stream 3 --get").split("volume is ")[1].split()[0])


def vol(n):
    """Par les touches du téléphone : le Honor ignore « volume --set ». 0 = muet ; vérifié à chaque fois."""
    v = lit_vol()
    if n == 0:
        if v: sh("input keyevent 164")
    else:
        if v == 0: sh("input keyevent 164"); time.sleep(0.15); v = lit_vol()
        if v != n: sh("input keyevent " + " ".join(["24" if n > v else "25"] * abs(n - v)))
    for _ in range(10):
        if lit_vol() == n: return
        time.sleep(0.15)
    raise RuntimeError(f"volume du téléphone : {lit_vol()} au lieu de {n}")


def pic(x, ref, centre=None, marge=2400):
    """Place (en échantillons) du son direct de x dans ref, et netteté du pic."""
    d = 0
    if centre is not None: d = max(0, int(centre) - marge); ref = ref[d:int(centre) + len(x) + marge]
    N = 1 << int(np.ceil(np.log2(len(ref) + len(x)))); G = np.fft.rfft(ref, N) * np.conj(np.fft.rfft(x, N)); f = np.fft.rfftfreq(N, 1 / FS)
    G = np.where((f > 300) & (f < 8000), G / (np.abs(G) + 1e-9), 0); c = np.abs(np.fft.irfft(G, N))[:len(ref) - len(x)]
    c[:48] = c[-48:] = 0                                              # le bord de la fenêtre n'est pas un pic
    haut = c.max(); k = np.where(c > 0.5 * haut)[0][-1]               # le plus loin dans le morceau = arrivé le premier au micro
    a = max(0, k - 12); k = a + int(np.argmax(c[a:k + 13]))
    return d + k, haut / np.median(c)


fort = int(sys.argv[1]) if len(sys.argv) > 1 else 11
avant = int(os.environ.get("AVANT") or lit_vol()); etats = []
m = subprocess.Popen([R / "sortie/musync2", "invite", "--nom", "linux", "--duree", "70"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
def lit():
    for l in m.stdout:
        try: etats.append(json.loads(l))
        except ValueError: pass
threading.Thread(target=lit, daemon=True).start()
def pc(v): m.stdin.write(f"vol_local {v}\n"); m.stdin.flush()
rec = None; joue = False
try:
    pc(0); t = time.time()
    while not (etats and etats[-1].get("recu") == 100 and etats[-1].get("etat") == 2):
        if time.time() - t > 15: sys.exit(f"pas prêt : {etats[-1:]}")
        time.sleep(0.3)
    if etats[-1]["lecture"]: sys.exit("déjà en lecture : rien touché")
    vol(fort); vol(0); sh("cmd media_session dispatch play"); joue = True; time.sleep(3)
    if not etats[-1]["lecture"]: sys.exit("la lecture n'a pas démarré")
    fichier = tempfile.TemporaryFile()
    rec = subprocess.Popen(["arecord", "-q", "-D", "default", "-f", "S16_LE", "-r", str(FS), "-c", "1", "-t", "raw"], stdout=fichier); t0 = time.time(); z = []
    time.sleep(3); z.append(("silence", 0.5, 3))
    for _ in range(4):
        for n in ("pc", "tel"):
            pc(0.5 if n == "pc" else 0); vol(0 if n == "pc" else fort); a = time.time() - t0 + 0.7; time.sleep(4.2); z.append((n, a, time.time() - t0 - 0.2))
    rec.terminate(); rec.wait(); rec = None; fichier.seek(0); x = np.frombuffer(fichier.read(), "<i2") / 32768
finally:
    if rec: rec.terminate()
    if joue: sh("cmd media_session dispatch pause")
    vol(avant)
    try: m.stdin.write("fin\n"); m.stdin.flush(); m.wait(5)
    except Exception: m.kill()
e = etats[-1]; print("sauts", e["sauts"], "| écart calculé", e["ecart"], "| appareils", e["nb"], "| volume remis à", lit_vol())
src = sorted(CACHE.glob("*"), key=lambda p: p.stat().st_mtime) if CACHE.is_dir() else []
src = [p for p in src if p.is_file()]; print("morceau :", src[-1].name if src else None)
raw = R / "sortie/tmp/ref.raw"; subprocess.run([R / "sortie/musync2", "decode", src[-1], raw], check=True)
ref = np.fromfile(raw, "<i2").reshape(-1, 2).mean(1) / 32768; raw.unlink()
np.savez(R / "sortie/tmp/invite.npz", x=x, z=json.dumps(z))
dec = []; k = 2 * FS
for n, a, b in z:
    print(f"{n:8s} niveau {20*np.log10(x[int(a*FS):int(b*FS)].std()+1e-9):.0f} dB")
    for i in range(int(a * FS), int(b * FS) - k + 1, FS // 2): dec.append((n, i))
gros = []                                                             # recherche dans tout le morceau : un extrait par passage suffit
for n, a, b in z[1:]: i = int((a + b) / 2 * FS) - k // 2; p, s = pic(x[i:i + k], ref); gros += [p - i] if s > 12 else []
if not gros: sys.exit("morceau pas reconnu au micro")
c = np.median(gros); pts = []
for n, i in dec:
    p, s = pic(x[i:i + k], ref, c + i); pts.append((n, i / FS, (c - (p - i)) / FS * 1e3, s))
for n in ("silence", "pc", "tel"): print(n, " ".join(f"{v:+.2f}({s:.0f})" for q, _, v, s in pts if q == n))
if any(p[0] == "silence" and p[3] > 12 for p in pts): sys.exit("musique entendue alors que tout est muet : mesure non valable (autre appareil ?)")
g = [p for p in pts if p[0] != "silence" and p[3] > 12]
if len({p[0] for p in g}) < 2: sys.exit("un des deux n'est pas reconnu")
def ajuste(g):                                                       # dérive de l'horloge du micro + écart entre les deux
    M = np.array([[1, t, n == "pc"] for n, t, _, _ in g], float); y = np.array([v for *_, v, _ in g]); s = np.linalg.lstsq(M, y, rcond=None)[0]; return s, y - M @ s
s, r = ajuste(g); garde = [p for p, q in zip(g, r) if abs(q - np.median(r)) < 3 * np.median(np.abs(r - np.median(r))) + 0.1]; s, r = ajuste(garde)
print(f"PC par rapport au téléphone : {s[2]:+.2f} ms (dispersion {r.std():.2f} ms, {len(garde)}/{len(pts)} extraits gardés, dérive micro {s[1]*1000:.0f} ppm)")
