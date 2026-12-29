"""Écoute les appareils au micro et donne l'écart de chacun par rapport à l'hôte.
usage : mesure.py [secondes] [--garde fichier.npz] [--rejoue fichier.npz] [--suite]   (l'hôte doit avoir reçu l'ordre « clics 1 »)"""
import json, subprocess, sys, time
from pathlib import Path
import numpy as np

FS, PAS = 48000, 24000
ETAT = Path(__file__).parent.parent / "sortie/hote.json"


def lit_etat():
    """État de l'hôte, avec « creneaux » : nom -> créneau (l'hôte est au 0), et « ids » pour les ordres."""
    e = json.loads(ETAT.read_text()); la = [a for a in e["appareils"] if not a["absent"]]
    e["creneaux"] = {e["nom"]: 0, **{a["nom"]: a["creneau"] for a in la}}; e["ids"] = {a["nom"]: a["id"] for a in la}
    return e


def balayage():
    n = int(0.030 * FS); i = np.arange(n); t = i / FS
    return np.sin(2 * np.pi * (1500 * t + (5500 / 0.030) * t * t / 2)) * (0.5 - 0.5 * np.cos(2 * np.pi * i / n))


def enregistre(duree):
    p = subprocess.Popen(["arecord", "-q", "-D", "default", "-f", "S16_LE", "-r", str(FS), "-c", "1", "-t", "raw",
                          "--buffer-time=100000", "--period-time=10000"], stdout=subprocess.PIPE)
    b = p.stdout.read(960); t = time.monotonic_ns() - 10_000_000
    b += p.stdout.read(int(duree * FS) * 2 - 960); p.kill(); p.wait()
    return np.frombuffer(b, "<i2").astype(float) / 32768, t


def analyse(x, t_debut, debut, creneaux):
    PERIODE = PAS * max(4, len(creneaux)); c = balayage(); N = 1 << int(np.ceil(np.log2(len(x) + len(c))))
    X = np.fft.rfft(x, N) * np.conj(np.fft.rfft(c, N))
    X[len(X):] = 0
    A = np.zeros(N, complex); A[:len(X)] = 2 * X; env = np.abs(np.fft.ifft(A))[:len(x)]   # enveloppe de corrélation
    bruit = np.median(env); origine = (debut - t_debut) * FS / 1e9
    res = {}
    for nom, k in creneaux.items():
        base = origine + k * PAS; F, J = [], []
        for j in range(int(np.ceil((4800 - base) / PERIODE)), int((len(x) - base + 4800 - PAS) / PERIODE) + 1):
            a = base + j * PERIODE - 4800; i = int(np.floor(a))     # de -100 à +400 ms autour de l'heure prévue
            if i >= 0 and i + PAS <= len(x): F.append(env[i:i + PAS]); J.append((j, a - i))
        if len(F) < 3: res[nom] = (0, []); continue
        F = np.array(F); typ = np.median(F, 0)
        # Le profil type (médiane) porte tous les échos de la pièce. Le son direct est son premier vrai pic,
        # même si un écho est plus fort. Chaque clic est ensuite calé sur le profil ENTIER : dater chaque
        # clic par son seul maximum saute d'un écho à l'autre (faux paliers de 6 ms sur le Redmi, 29/12).
        haut = typ.max(); sb = haut / np.median(typ)
        if sb < 4: res[nom] = (sb, []); continue
        pics = [i for i in range(48, PAS - 48) if typ[i] > 0.4 * haut and typ[i] == typ[i - 36:i + 37].max()]
        direct = pics[0]; z = slice(max(0, direct - 480), direct + 2880); g = typ[z] - typ[z].mean(); d = []
        for f, (j, fr) in zip(F, J):
            lags = range(-480, 481); c0 = []
            for l in lags:
                q = f[max(0, z.start + l):z.stop + l]
                c0.append(np.dot(q - q.mean(), g) / (np.linalg.norm(q - q.mean()) * np.linalg.norm(g) + 1e-12) if len(q) == len(g) else -1)
            c0 = np.array(c0); i = int(c0.argmax())
            if c0[i] < 0.5 or i in (0, 960): continue                # clic couvert par un bruit
            p = (c0[i - 1] - c0[i + 1]) / (2 * (c0[i - 1] - 2 * c0[i] + c0[i + 1]))
            d.append((j, (direct - 4800 + lags[i] + p - fr) / FS * 1e3, sb))
        res[nom] = (sb, d)
    return res


def main():
    duree = float(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else 20
    e = lit_etat()
    if "--rejoue" in sys.argv:                                       # réanalyse d'un enregistrement gardé
        z = np.load(sys.argv[sys.argv.index("--rejoue") + 1]); x, t = z["x"], int(z["t"]); e = json.loads(str(z["e"]))
    else: x, t = enregistre(duree)
    if "--garde" in sys.argv: np.savez(sys.argv[sys.argv.index("--garde") + 1], x=x, t=t, e=json.dumps(e))
    print(f"micro : niveau moyen {20*np.log10(np.sqrt(np.mean(x**2))+1e-9):.0f} dB, crête {20*np.log10(np.abs(x).max()+1e-9):.0f} dB")
    r = analyse(x, t, e["debut"], e["creneaux"])
    ref = next(n for n, k in e["creneaux"].items() if k == 0); par_j = {j: d for j, d, _ in r[ref][1]}
    for nom, (s, d) in r.items():
        if len(d) < 3: print(f"{nom:14s} pas entendu (signal/bruit {s:.1f})"); continue
        v = np.array([y for _, y, _ in d])
        rel = np.array([y - par_j[j] for j, y, _ in d if j in par_j])
        l = f"{nom:14s} {len(d):3d} clics, signal/bruit {s:5.0f}, brut {np.median(v):7.2f} ms"
        if nom != ref and len(rel) > 2: l += f"  | écart à l'hôte {np.median(rel):+7.2f} ms (dispersion {np.percentile(rel,90)-np.percentile(rel,10):.2f}, min {rel.min():+.2f}, max {rel.max():+.2f})"
        print(l)
        if "--suite" in sys.argv: print("   ", " ".join(f"{y - par_j.get(j, float('nan')) if nom != ref else y:.1f}" for j, y, _ in d))


if __name__ == "__main__":
    main()
