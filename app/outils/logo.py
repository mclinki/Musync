#!/usr/bin/env python3
"""Dessine le logo (deux « lecture » qui se rejoignent) et écrit toutes les icônes. À lancer depuis app/ : python3 outils/logo.py"""
import io, math, os
import cairo
from PIL import Image

R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
FOND, BLANC, MENTHE = '#0F1214', '#F4F6F6', '#7FE3C6'
G = 2.0  # demi-largeur des vides


def triangle(x, r, grossi=0.0, arrondi=5.0, n=40):
    """« Lecture » aux coins ronds : le petit triangle intérieur, regonflé d'un cercle. Points dans le sens horaire."""
    s = [(x - r * .72, -r), (x + r * 1.02, 0), (x - r * .72, r)]
    def rentre(d):
        dr = []
        for a, b in zip(s, s[1:] + s[:1]):
            l = math.dist(a, b); u = ((b[0] - a[0]) / l, (b[1] - a[1]) / l)
            dr.append(((a[0] - u[1] * d, a[1] + u[0] * d), u))
        q = []
        for (p, u), (p2, u2) in zip(dr[-1:] + dr[:-1], dr):
            t = ((p2[0] - p[0]) * u2[1] - (p2[1] - p[1]) * u2[0]) / (u[0] * u2[1] - u[1] * u2[0])
            q.append((p[0] + u[0] * t, p[1] + u[1] * t))
        return q, [u for _, u in dr]
    q, us = rentre(arrondi)
    pts, ray = [], arrondi + grossi
    for i, c in enumerate(q):
        a0, a1 = (math.atan2(-u[0], u[1]) for u in (us[i - 1], us[i]))
        while a1 < a0: a1 += 2 * math.pi
        pts += [(c[0] + ray * math.cos(a0 + (a1 - a0) * k / n), c[1] + ray * math.sin(a0 + (a1 - a0) * k / n)) for k in range(n + 1)]
    return pts


def dense(p, pas=.05):
    r = []
    for a, b in zip(p, p[1:] + p[:1]):
        n = max(1, int(math.dist(a, b) / pas)); r += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(n)]
    return r


def dedans(p, q):  # q convexe, sens horaire à l'écran
    return all((b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]) >= -1e-9 for a, b in zip(q, q[1:] + q[:1]) if a != b)


def suite(p, garde):  # le morceau continu de contour gardé
    k = [garde(x) for x in p]; i = next(i for i in range(len(p)) if k[i] and not k[i - 1])
    r = []
    while k[i % len(p)] and len(r) < len(p): r.append(p[i % len(p)]); i += 1
    return r


def allege(p, tol=.012):
    if len(p) < 3: return p
    a, b = p[0], p[-1]; l = math.dist(a, b) or 1e-9
    d = [abs((b[0] - a[0]) * (a[1] - q[1]) - (a[0] - q[0]) * (b[1] - a[1])) / l if l > 1e-6 else math.dist(a, q) for q in p]
    i = max(range(len(p)), key=d.__getitem__)
    return [a, b] if d[i] < tol else allege(p[:i + 1], tol)[:-1] + allege(p[i:], tol)


def formes():
    r, e = 21, 7.5
    a, z = triangle(-e, r), triangle(e, r); gauche = min(x for x, _ in z)
    coupe = gauche - G
    A = suite(dense(a), lambda p: p[0] <= coupe)
    grand = triangle(-e, r, grossi=G)
    Z = suite(dense(z), lambda p: not dedans(p, grand)) + suite(dense(grand), lambda p: dedans(p, z))[::-1]
    # le cœur : même pente que les deux autres, à distance égale des bords
    bout = max(x for x, _ in a) - G
    ri = (bout - gauche - G) / 1.3
    M = triangle(gauche + G + ri * .72, ri, arrondi=1.6)
    l = [(A, BLANC), (Z, BLANC), (M, MENTHE)]
    xs = [x for p, _ in l for x, _ in p]; dx = -(min(xs) + max(xs)) / 2 + .8
    return [([(x + dx, y) for x, y in allege(p[:len(p) // 2]) + allege(p[len(p) // 2:])], c) for p, c in l]


def chemin(p, k, c): return 'M' + 'L'.join(f'{x * k + c:.2f},{y * k + c:.2f}' for x, y in p) + 'z'


def vecteur(nom, cote, k, blanc=False):
    corps = ''.join(f'    <path android:fillColor="{"#FFFFFFFF" if blanc else "#FF" + c[1:]}" android:pathData="{chemin(p, k, cote / 2)}"/>\n' for p, c in F)
    open(f'{RES}/drawable/{nom}.xml', 'w').write(f'<vector xmlns:android="http://schemas.android.com/apk/res/android" android:width="{cote}dp" android:height="{cote}dp" android:viewportWidth="{cote}" android:viewportHeight="{cote}">\n{corps}</vector>\n')


def image(t, k=1.18):
    n = t * 4; s = cairo.ImageSurface(cairo.FORMAT_ARGB32, n, n); c = cairo.Context(s); c.scale(n / 100, n / 100)
    rgb = lambda h: [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    r = 23
    for x, y, a in ((100 - r, r, -90), (100 - r, 100 - r, 0), (r, 100 - r, 90), (r, r, 180)): c.arc(x, y, r, math.radians(a), math.radians(a + 90))
    c.close_path(); c.set_source_rgb(*rgb(FOND)); c.fill()
    for p, h in F:
        for x, y in p: c.line_to(x * k + 50, y * k + 50)
        c.close_path(); c.set_source_rgb(*rgb(h)); c.fill()
    b = io.BytesIO(); s.write_to_png(b); return Image.open(b).convert('RGBA').resize((t, t), Image.LANCZOS)


F = formes()
RES = f'{R}/android/app/src/main/res'
if __name__ == '__main__':
    vecteur('ic_logo', 108, .86)
    vecteur('ic_ecoute', 24, .41, blanc=True)
    for d, t in (('m', 48), ('h', 72), ('xh', 96), ('xxh', 144), ('xxxh', 192)): image(t).save(f'{RES}/mipmap-{d}dpi/ic_launcher.png')
    T = [256, 128, 64, 48, 32, 16]
    ims = [image(t) for t in T]; ims[0].save(f'{R}/windows/runner/resources/app_icon.ico', sizes=[(t, t) for t in T], append_images=ims[1:])
    image(256).save(f'{R}/outils/logo.png')
