#!/usr/bin/env python3
"""analizar_reto2.py -- tablas (Markdown/CSV) y graficas del reto Monte Carlo (Dartboard y Needles).

Uso:  python3 analizar_reto2.py [resultados_reto2.csv] [carpeta_salida]
Genera en la carpeta de salida:
    tablas_reto2.md                    todas las tablas, con coma decimal, listas para pegar
    g1_variantes.png ... g8_banderas.png
"""
import sys, os, math
import numpy as np
import pandas as pd
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ruta = sys.argv[1] if len(sys.argv) > 1 else "resultados_reto2.csv"
sal = sys.argv[2] if len(sys.argv) > 2 else os.path.dirname(os.path.abspath(ruta))
os.makedirs(sal, exist_ok=True)

df = pd.read_csv(ruta)
df["ns_dardo"] = df["tiempo_s"] / df["n"] * 1e9
df["omp_schedule"] = df["omp_schedule"].fillna("")
ALG = {"dart": "Dartboard", "needle": "Needles"}
ACC, G1, G2, G3, NAR = "#2a6fdb", "#555555", "#888888", "#bbbbbb", "#d9822b"
plt.rcParams.update({"font.size": 10.5, "axes.spines.top": False, "axes.spines.right": False,
                     "axes.grid": True, "grid.color": "#eeeeee", "axes.axisbelow": True})
md = []


def f(x, d=3):
    if x is None or (isinstance(x, float) and (math.isnan(x) or math.isinf(x))):
        return "-"
    return f"{x:.{d}f}".replace(".", ",")


def sci(x):
    return f"{x:.2e}".replace(".", ",")


def tabla(cab, filas):
    s = "| " + " | ".join(cab) + " |\n| " + " | ".join("---" for _ in cab) + " |\n"
    return s + "\n".join("| " + " | ".join(str(c) for c in r) + " |" for r in filas) + "\n"


def media(d):
    return d["tiempo_s"].mean() if len(d) else float("nan")


def sel(exp, **kw):
    d = df[df["experimento"] == exp]
    for k, v in kw.items():
        d = d[d[k] == v]
    return d


def guardar(fig, nombre):
    fig.tight_layout()
    fig.savefig(os.path.join(sal, nombre), dpi=160)
    plt.close(fig)


# ---------------------------------------------------------------- E1 -------------
e1 = df[df["experimento"] == "E1_variantes"].copy()
if len(e1):
    e1["etiq"] = e1["variante"]
    e1.loc[(e1["variante"] == "omp_simd") & (e1["binario"] == "pi_mc_O3n"), "etiq"] = "omp_simd (-O3 -march=native)"
    e1.loc[(e1["variante"] == "omp_simd") & (e1["binario"] == "pi_mc_O2"), "etiq"] = "omp_simd (-O2)"
    nn = int(e1["n"].iloc[0])
    md.append(f"## E1. Comparacion de variantes (N = {nn:,}".replace(",", ".") + ")\n")
    orden = ["serial", "serial_opt", "omp_critical", "omp_atomic", "omp_reduction_rand", "omp_reduction_randr",
             "omp_xo", "omp_fs", "omp_padded", "omp_simd (-O2)", "omp_simd (-O3 -march=native)"]
    fig, axs = plt.subplots(1, 2, figsize=(11, 5.2), sharey=True)
    for ax, alg in zip(axs, ("dart", "needle")):
        d = e1[e1["algoritmo"] == alg]
        base = media(d[d["etiq"] == "serial"])
        filas = []
        for et in orden:
            for h in sorted(d[d["etiq"] == et]["hilos"].unique()):
                x = d[(d["etiq"] == et) & (d["hilos"] == h)]
                filas.append((et, int(h), media(x), x["tiempo_s"].std(), x["ns_dardo"].mean(), base / media(x)))
        e1_tab = filas
        md.append(f"### {ALG[alg]}\n")
        md.append(tabla(["Variante", "Hilos", "Tiempo medio (s)", "Desv. est. (s)", "ns por dardo", "Speedup vs serial"],
                        [(a, b, f(c, 4), f(dd, 4), f(e, 2), f(g, 2)) for a, b, c, dd, e, g in filas]))
        etq = [f"{a} ({b})" if b > 1 else a for a, b, *_ in filas]
        vals = [r[4] for r in filas]
        cols = [NAR if "critical" in a or "atomic" in a else (ACC if "simd" in a or a in ("omp_xo", "omp_padded") else G2) for a, *_ in filas]
        ax.barh(range(len(vals)), vals, color=cols)
        ax.set_yticks(range(len(vals))); ax.set_yticklabels(etq, fontsize=8.5)
        ax.invert_yaxis(); ax.set_xscale("log"); ax.set_xlabel("ns por dardo (escala log, menor es mejor)")
        ax.set_title(ALG[alg], loc="left", fontweight="bold")
    fig.suptitle("Tiempo por dardo de cada variante", x=0.01, ha="left", fontweight="bold")
    guardar(fig, "g1_variantes.png")

# ---------------------------------------------------------------- E2 -------------
e2 = df[df["experimento"] == "E2_escalamiento"]
e3 = df[df["experimento"] == "E3_tamanos"]
if len(e2):
    md.append("## E2. Escalamiento con el numero de hilos\n")
    fig, axs = plt.subplots(1, 2, figsize=(11, 4.8))
    estilos = {"omp_xo": (ACC, "o"), "omp_simd": (NAR, "s"), "omp_reduction_randr": (G1, "^"), "omp_reduction_rand": (G3, "v")}
    for ax, alg in zip(axs, ("dart", "needle")):
        d = e2[e2["algoritmo"] == alg]
        hil = sorted(d["hilos"].unique())
        filas_t, filas_s = [], []
        for v, (c, m) in estilos.items():
            x = d[d["variante"] == v]
            if not len(x):
                continue
            nn = int(x["n"].iloc[0])
            t = {h: media(x[x["hilos"] == h]) for h in hil}
            if t.get(1) is None or math.isnan(t.get(1, float("nan"))):
                continue
            filas_t.append([v, f"{nn:,}".replace(",", ".")] + [f(t[h], 3) for h in hil])
            sp = [t[1] / t[h] for h in hil]
            filas_s.append([v] + [f(s, 2) for s in sp] + [f(sp[-1] / hil[-1], 2)])
            ax.plot(hil, sp, color=c, marker=m, label=v, lw=2 if v == "omp_xo" else 1.5)
        md.append(f"### {ALG[alg]}: tiempo medio (s)\n")
        md.append(tabla(["Variante", "N"] + [f"{h} hilos" for h in hil], filas_t))
        md.append(f"### {ALG[alg]}: speedup respecto a 1 hilo de la misma variante y eficiencia con {hil[-1]} hilos\n")
        md.append(tabla(["Variante"] + [f"{h} hilos" for h in hil] + [f"Eficiencia ({hil[-1]})"], filas_s))
        ax.plot(hil, hil, color="#bbbbbb", ls=":", label="ideal")
        ax.set_xlabel("Hilos"); ax.set_ylabel("Speedup respecto a 1 hilo"); ax.set_xticks(hil)
        ax.set_title(ALG[alg], loc="left", fontweight="bold"); ax.legend(frameon=False, fontsize=8.5)
    fig.suptitle("Escalamiento con los hilos", x=0.01, ha="left", fontweight="bold")
    guardar(fig, "g2_escalamiento.png")

# ---------------------------------------------------------------- E3 -------------
if len(e3):
    md.append("## E3. Efecto del tamano N\n")
    fig, axs = plt.subplots(1, 2, figsize=(11, 4.8))
    est = {"serial": (G3, "v"), "serial_opt": (G1, "^"), "omp_xo": (ACC, "o"), "omp_simd": (NAR, "s")}
    for ax, alg in zip(axs, ("dart", "needle")):
        d = e3[e3["algoritmo"] == alg]
        Ns = sorted(d["n"].unique())
        filas = []
        for n in Ns:
            fila = [f"{int(n):,}".replace(",", ".")]
            for v in est:
                fila.append(f(media(d[(d["variante"] == v) & (d["n"] == n)]), 4))
            filas.append(fila)
        md.append(f"### {ALG[alg]}: tiempo medio (s)\n")
        md.append(tabla(["N"] + list(est), filas))
        for v, (c, m) in est.items():
            ys = [media(d[(d["variante"] == v) & (d["n"] == n)]) for n in Ns]
            ax.plot(Ns, ys, color=c, marker=m, label=v)
        ax.set_xscale("log"); ax.set_yscale("log"); ax.set_xlabel("N (dardos o agujas)"); ax.set_ylabel("Tiempo (s)")
        ax.set_title(ALG[alg], loc="left", fontweight="bold"); ax.legend(frameon=False, fontsize=8.5)
    fig.suptitle("Tiempo contra tamano del problema", x=0.01, ha="left", fontweight="bold")
    guardar(fig, "g3_tamanos.png")

# ---------------------------------------------------------------- E4 -------------
e4 = df[df["experimento"] == "E4_falsesharing"]
if len(e4):
    md.append("## E4. False sharing (contadores contiguos contra separados 128 bytes)\n")
    fig, axs = plt.subplots(1, 2, figsize=(11, 4.6))
    for ax, alg in zip(axs, ("dart", "needle")):
        d = e4[e4["algoritmo"] == alg]
        hil = sorted(d["hilos"].unique())
        nn = int(d["n"].iloc[0])
        filas = []
        for h in hil:
            a = media(d[(d["variante"] == "omp_fs") & (d["hilos"] == h)])
            b = media(d[(d["variante"] == "omp_padded") & (d["hilos"] == h)])
            filas.append([h, f(a, 3), f(b, 3), f(a / b, 2)])
        md.append(f"### {ALG[alg]} (N = {nn:,})\n".replace(",", "."))
        md.append(tabla(["Hilos", "omp_fs (s)", "omp_padded (s)", "Razon fs / padded"], filas))
        ax.plot(hil, [media(d[(d["variante"] == "omp_fs") & (d["hilos"] == h)]) for h in hil], color=NAR, marker="o", label="contadores contiguos (omp_fs)")
        ax.plot(hil, [media(d[(d["variante"] == "omp_padded") & (d["hilos"] == h)]) for h in hil], color=ACC, marker="s", label="contadores separados (omp_padded)")
        ax.set_xticks(hil); ax.set_xlabel("Hilos"); ax.set_ylabel("Tiempo (s)")
        ax.set_title(ALG[alg], loc="left", fontweight="bold"); ax.legend(frameon=False, fontsize=8.5)
    fig.suptitle("False sharing: el mismo trabajo, distinta ubicacion de los contadores", x=0.01, ha="left", fontweight="bold")
    guardar(fig, "g4_falsesharing.png")

# ---------------------------------------------------------------- E5 -------------
e5 = df[df["experimento"] == "E5_memoria"]
if len(e5):
    md.append("## E5. Memoria: flujo en linea contra arreglos precalculados (Dartboard)\n")
    Ns = sorted(e5["n"].unique())
    hmax = int(e5["hilos"].max())
    filas = []
    for n in Ns:
        def tt(v, h, col="tiempo_s"):
            x = e5[(e5["variante"] == v) & (e5["n"] == n) & (e5["hilos"] == h)]
            return x[col].mean() if len(x) else float("nan")
        filas.append([f"{int(n):,}".replace(",", "."), f"{int(n) * 16 / 1e6:,.0f}".replace(",", "."),
                      f(tt("omp_xo", hmax), 3), f(tt("mem_aos", hmax), 3), f(tt("mem_soa", hmax), 3),
                      f(tt("mem_aos", hmax, "tiempo2_s"), 3), f(tt("mem_soa", hmax, "tiempo2_s"), 3),
                      f(tt("mem_aos", 1), 3), f(tt("mem_soa", 1), 3)])
    md.append(tabla(["N", "Datos (MB)", f"flujo en linea ({hmax} h)", f"AoS total ({hmax} h)", f"SoA total ({hmax} h)",
                     f"AoS solo conteo ({hmax} h)", f"SoA solo conteo ({hmax} h)", "AoS total (1 h)", "SoA total (1 h)"], filas))
    fig, ax = plt.subplots(figsize=(8, 4.6))
    w = 0.26
    x = np.arange(len(Ns))
    for i, (v, c, lab) in enumerate((("omp_xo", ACC, "flujo en linea"), ("mem_soa", G2, "SoA precalculado"), ("mem_aos", G3, "AoS precalculado"))):
        ys = [e5[(e5["variante"] == v) & (e5["n"] == n) & (e5["hilos"] == hmax)]["tiempo_s"].mean() for n in Ns]
        ax.bar(x + (i - 1) * w, ys, w * 0.92, color=c, label=lab)
    ax.set_xticks(x); ax.set_xticklabels([f"{int(n):.0e}" for n in Ns]); ax.set_xlabel("N (dardos)")
    ax.set_ylabel(f"Tiempo total (s), {hmax} hilos"); ax.legend(frameon=False)
    ax.set_title("Generar al vuelo contra guardar los puntos en memoria", loc="left", fontweight="bold")
    guardar(fig, "g5_memoria.png")

# ---------------------------------------------------------------- E6 -------------
e6 = df[df["experimento"] == "E6_schedule"]
if len(e6):
    md.append("## E6. Planificacion (schedule) y tamano de bloque (Dartboard)\n")
    bl = sorted(e6["bloque"].unique())
    sc = [s for s in ("static", "dynamic:1", "guided") if s in set(e6["omp_schedule"])]
    nn = int(e6["n"].iloc[0]); h = int(e6["hilos"].iloc[0])
    filas = [[s] + [f(media(e6[(e6["omp_schedule"] == s) & (e6["bloque"] == b)]), 3) for b in bl] for s in sc]
    md.append(f"N = {nn:,}, {h} hilos. Tiempo medio (s) segun los dardos por bloque.\n".replace(",", "."))
    md.append(tabla(["schedule"] + [f"bloque {b:,}".replace(",", ".") for b in bl], filas))
    fig, ax = plt.subplots(figsize=(8, 4.6))
    for s, c, m in zip(sc, (ACC, NAR, G2), ("o", "s", "^")):
        ax.plot(bl, [media(e6[(e6["omp_schedule"] == s) & (e6["bloque"] == b)]) for b in bl], color=c, marker=m, label=s.replace(":", ","))
    ax.set_xscale("log"); ax.set_xlabel("Dardos por bloque (unidad de trabajo)"); ax.set_ylabel("Tiempo (s)"); ax.legend(frameon=False)
    ax.set_title("Costo de repartir el trabajo en pedazos pequenos", loc="left", fontweight="bold")
    guardar(fig, "g6_schedule.png")

# ---------------------------------------------------------------- E7 -------------
e7 = df[df["experimento"] == "E7_convergencia"]
if len(e7):
    md.append("## E7. Convergencia del error con N\n")
    fig, ax = plt.subplots(figsize=(8, 4.8))
    filas = []
    Ns = sorted(e7["n"].unique())
    res = {}
    for alg, c, m in (("dart", ACC, "o"), ("needle", NAR, "s")):
        d = e7[e7["algoritmo"] == alg]
        rms = [math.sqrt((d[d["n"] == n]["error_abs"] ** 2).mean()) for n in Ns]
        res[alg] = rms
        ax.plot(Ns, rms, color=c, marker=m, label=f"{ALG[alg]} (medido)")
    ax.plot(Ns, [1.6424 / math.sqrt(n) for n in Ns], color=ACC, ls=":", label="Dartboard teorico 1,642/sqrt(N)")
    ax.plot(Ns, [math.pi * math.sqrt((1 - 2 / math.pi) / (2 / math.pi) / (math.pi / 4 * n)) for n in Ns], color=NAR, ls=":", label="Needles teorico")
    for i, n in enumerate(Ns):
        td = 1.6424 / math.sqrt(n)
        tn = math.pi * math.sqrt((1 - 2 / math.pi) / (2 / math.pi) / (math.pi / 4 * n))
        ns_ = len(e7[(e7["algoritmo"] == "dart") & (e7["n"] == n)])
        filas.append([f"{int(n):,}".replace(",", "."), ns_, sci(res["dart"][i]), sci(td), sci(res["needle"][i]), sci(tn)])
    md.append(tabla(["N", "Semillas", "Dartboard error RMS", "Dartboard teorico", "Needles error RMS", "Needles teorico"], filas))
    ax.set_xscale("log"); ax.set_yscale("log"); ax.set_xlabel("N"); ax.set_ylabel("Error RMS de la estimacion de pi")
    ax.legend(frameon=False, fontsize=8.5)
    ax.set_title("El error baja como 1/raiz(N): cien veces mas dardos, diez veces menos error", loc="left", fontweight="bold", fontsize=10.5)
    guardar(fig, "g7_convergencia.png")

# ---------------------------------------------------------------- E8 -------------
e8 = df[df["experimento"] == "E8_banderas"]
if len(e8):
    md.append("## E8. Banderas de compilacion\n")
    nn = int(e8["n"].iloc[0])
    bins = ["pi_mc_O0", "pi_mc_O2", "pi_mc_O3n"]
    nombres = {"pi_mc_O0": "-O0", "pi_mc_O2": "-O2", "pi_mc_O3n": "-O3 -march=native"}
    fig, axs = plt.subplots(1, 2, figsize=(11, 4.6), sharey=False)
    for ax, alg in zip(axs, ("dart", "needle")):
        d = e8[e8["algoritmo"] == alg]
        filas = []
        vs = ["serial", "serial_opt", "omp_xo", "omp_simd"]
        for v in vs:
            filas.append([v + (" (4 h)" if v.startswith("omp") else "")] + [f(media(d[(d["variante"] == v) & (d["binario"] == b)]), 3) for b in bins])
        md.append(f"### {ALG[alg]} (N = {nn:,}); tiempo medio (s)\n".replace(",", "."))
        md.append(tabla(["Variante"] + [nombres[b] for b in bins], filas))
        x = np.arange(len(vs)); w = 0.26
        for i, (b, c) in enumerate(zip(bins, (G3, G2, ACC))):
            ax.bar(x + (i - 1) * w, [media(d[(d["variante"] == v) & (d["binario"] == b)]) for v in vs], w * 0.92, color=c, label=nombres[b])
        ax.set_xticks(x); ax.set_xticklabels(vs, fontsize=8.5); ax.set_yscale("log"); ax.set_ylabel("Tiempo (s, escala log)")
        ax.set_title(ALG[alg], loc="left", fontweight="bold"); ax.legend(frameon=False, fontsize=8.5)
    fig.suptitle("Efecto de las banderas de compilacion", x=0.01, ha="left", fontweight="bold")
    guardar(fig, "g8_banderas.png")

# ------------------------------------------------------------- errores ----------
chk = df[df["variante"].isin(["serial_opt", "omp_xo", "omp_sched", "mem_aos", "mem_soa"]) & (df["algoritmo"] == "dart")]
if len(chk):
    g = chk.groupby(["n", "semilla"])["hits"].nunique()
    md.append("## Verificacion de reproducibilidad (Dartboard)\n")
    md.append("Para cada par (N, semilla), las variantes por bloques (`serial_opt`, `omp_xo`, `omp_sched`, `mem_aos`, `mem_soa`) "
              f"deben dar exactamente el mismo numero de aciertos, sin importar los hilos: {int((g == 1).sum())} de {len(g)} combinaciones lo cumplen.\n")

with open(os.path.join(sal, "tablas_reto2.md"), "w") as fh:
    fh.write("\n".join(md))
print("Listo. Tablas y graficas en", sal)
