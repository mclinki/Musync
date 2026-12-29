"""Mesure la synchro pendant un vrai morceau : chaque appareil joue seul quelques secondes, et on cherche
où en est la musique au micro par rapport à l'heure prévue.
usage : mesure_musique.py morceau.mp3 [secondes par appareil]"""
import json, subprocess, sys, time
from pathlib import Path
import numpy as np
from mesure import enregistre, lit_etat, FS

R = Path(__file__).parent.parent


def dis(c):
    with open(R / "sortie/journaux/cmd", "w") as f: f.write(c + "\n")


def volume(e, n, v): dis(f"volume_de {e['ids'][n]} {v}" if n in e["ids"] else f"vol_local {v}")


def retard(x, t, debut, ref):
    """Retard (ms) de la musique entendue sur la musique prévue, par corrélation à phase seule."""
    p = (t - debut) * FS / 1e9; i = int(np.floor(p)); marge = 12000        # +-250 ms
    if i - marge < 0 or i + len(x) + marge > len(ref): return None
    r = ref[i - marge:i + len(x) + marge]; N = 1 << int(np.ceil(np.log2(len(r) + len(x))))
    G = np.fft.rfft(x, N) * np.conj(np.fft.rfft(r, N)); f = np.fft.rfftfreq(N, 1 / FS)
    G = np.where((f > 300) & (f < 8000), G / (np.abs(G) + 1e-9), 0)
    c = np.abs(np.fft.irfft(G, N)); lag = (np.arange(N) + N // 2) % N - N // 2 + marge
    ok = np.abs(lag) < marge; c = np.where(ok, c, 0); haut = c.max(); sb = haut / np.median(c[ok])
    prem = np.where((c > 0.5 * haut))[0]; k = prem[np.argmin(lag[prem])]       # son direct = premier vrai pic
    w = [(k + d) % N for d in range(-12, 13)]; k = w[int(np.argmax(c[w]))]
    return (lag[k] - (p - i)) / FS * 1e3, sb


def main():
    duree = float(sys.argv[2]) if len(sys.argv) > 2 else 8
    raw = R / "sortie/ref.raw"; subprocess.run([R / "sortie/musync2", "decode", sys.argv[1], raw], check=True)
    ref = np.fromfile(raw, "<i2").reshape(-1, 2).mean(1) / 32768
    e = lit_etat(); noms = list(e["creneaux"]); res = {}
    for n in noms:
        for m in noms: volume(e, m, int(m == n))
        time.sleep(0.9); x, t = enregistre(duree); k = int(2 * FS); res[n] = []
        for a in range(0, len(x) - k + 1, k):
            r = retard(x[a:a + k], t + a * 1e9 / FS, e["debut"], ref)
            if r and r[1] > 12: res[n].append(r)
    for m in noms: volume(e, m, 1)
    base = np.median([v for v, _ in res[noms[0]]]) if res[noms[0]] else float("nan")
    for n, v in res.items():
        if not v: print(f"{n:14s} pas reconnu"); continue
        y = np.array([a for a, _ in v]); print(f"{n:14s} écart à l'hôte {np.median(y) - base:+6.2f} ms   (mesures : {' '.join(f'{a - base:+.2f}' for a in y)} ; netteté {np.median([b for _, b in v]):.0f})")


main()
