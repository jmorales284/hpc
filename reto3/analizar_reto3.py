#!/usr/bin/env python3
"""
analizar_reto3.py -- tablas y graficas del Reto 3 (Monte Carlo para PI con MPI).

Entrada:  resultados/resultados_reto3.csv y resultados/latencia_reto3.csv
Salida:   graficas/*.png  y  resultados/tabla_*.csv

Uso:  python analizar_reto3.py
"""
import os
import pandas as pd
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter

AQUI = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(AQUI, "resultados")
OUT = os.path.join(AQUI, "graficas")
os.makedirs(OUT, exist_ok=True)


def coma(s):
    return s.replace(".", ",")


COMA = FuncFormatter(lambda v, _: coma(f"{v:g}"))
SERIE = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100", "#8a5cd1"]
MARCA = ["o", "s", "^", "D", "v"]
SUP, TX, TX2, REJ = "#fcfcfb", "#0b0b0b", "#52514e", "#e4e3df"
plt.rcParams.update({
    "figure.facecolor": SUP, "axes.facecolor": SUP, "savefig.facecolor": SUP, "font.size": 10.5,
    "axes.edgecolor": REJ, "axes.labelcolor": TX2, "xtick.color": TX2, "ytick.color": TX2,
    "axes.titlesize": 12.5, "axes.titleweight": "bold", "axes.titlecolor": TX,
    "axes.titlelocation": "left", "axes.spines.top": False, "axes.spines.right": False,
    "axes.grid": True, "grid.color": REJ, "grid.linewidth": 0.8,
    "legend.frameon": False, "legend.labelcolor": TX2,
})
ALG = {"dart": "Dartboard", "needle": "Needles"}

df = pd.read_csv(os.path.join(RES, "resultados_reto3.csv"))
df["remedida"] = False
# Corridas atipicas (steal > 2 % en el maestro o tiempo > 10 % sobre la mediana de su grupo):
# benchmark_extra.sh las repite una vez.  Si la repeticion salio limpia (steal <= 2 %), reemplaza
# a la original; las originales quedan en resultados_reto3.csv y en resultados/descartadas.csv.
REMF = os.path.join(RES, "resultados_remedicion.csv")
if os.path.exists(REMF):
    rem = pd.read_csv(REMF)
    descartadas = []
    for r in rem.itertuples():
        k = int(r.fila_original) - 2
        if r.steal_pct <= 2:
            descartadas.append(df.loc[k].copy())
            for c in ["tiempo_s", "calc_max_s", "calc_min_s", "comm_s", "calc_por_proceso",
                      "tiempo_mpirun_s", "steal_pct", "hits", "validos", "pi_est", "error_abs"]:
                df.loc[k, c] = getattr(r, c)
            df.loc[k, "remedida"] = True
    pd.DataFrame(descartadas).to_csv(os.path.join(RES, "descartadas.csv"), index=False)
    print(f"Re-medidas: {len(rem)} corridas, {int(df.remedida.sum())} reemplazadas")
df.to_csv(os.path.join(RES, "resultados_limpios.csv"), index=False)
df["ns"] = 1e9 * df.tiempo_s / df.n
df["etiqueta"] = df.variante + df.binario.map({"pi_mpi": "", "pi_mpi_O3n": " (-O3 native)"})
df.loc[df.variante != "mpi_dinamico", "paquete"] = 0     # el paquete solo aplica al reparto dinamico
claves = ["experimento", "algoritmo", "etiqueta", "variante", "binario", "n", "procesos", "hilos", "paquete"]
g = df.groupby(claves)
res = g.agg(media=("tiempo_s", "mean"), desv=("tiempo_s", "std"), mediana=("tiempo_s", "median"), reps=("tiempo_s", "size"),
            calc_max=("calc_max_s", "mean"), calc_min=("calc_min_s", "mean"), comm=("comm_s", "mean"),
            mpirun=("tiempo_mpirun_s", "mean"), steal=("steal_pct", "max"),
            hits_unicos=("hits", "nunique")).reset_index()
# Valor principal = mediana de las repeticiones (robusta frente a una corrida con steal alto
# que no se pudo re-medir limpia); la media aritmetica queda en "media_aritmetica".
res["media_aritmetica"] = res.media
res["media"] = res.mediana
res["ns"] = 1e9 * res.media / res.n
res["cv_pct"] = 100 * res.desv / res.media


def guardar(fig, nombre):
    fig.tight_layout()
    fig.savefig(os.path.join(OUT, nombre), dpi=200)
    plt.close(fig)
    print("  graficas/" + nombre)


def media(exp, alg, var, n, p, binario="pi_mpi", hilos=1):
    d = res[(res.experimento == exp) & (res.algoritmo == alg) & (res.variante == var) & (res.n == n)
            & (res.procesos == p) & (res.binario == binario) & (res.hilos == hilos)]
    return float(d.media.iloc[0]) if len(d) else float("nan")


print("Generando:")
# ---------------- E1: variantes ----------------
e1 = res[res.experimento == "E1"].copy()
for alg in ALG:
    base_libro = e1[(e1.algoritmo == alg) & (e1.variante == "serial")].ns.iloc[0]
    e1.loc[e1.algoritmo == alg, "speedup_libro"] = base_libro / e1.ns
    base_opt = e1[(e1.algoritmo == alg) & (e1.variante == "serial_opt") & (e1.binario == "pi_mpi")].ns.iloc[0]
    e1.loc[e1.algoritmo == alg, "speedup_opt"] = base_opt / e1.ns
e1.round(6).to_csv(os.path.join(RES, "tabla_E1_variantes.csv"), index=False)

orden = ["serial", "serial_opt", "mpi_rand", "mpi_reduce", "mpi_ciclico", "mpi_sendrecv",
         "mpi_dinamico", "mpi_omp", "mpi_simd", "mpi_simd (-O3 native)"]
fig, axs = plt.subplots(1, 2, figsize=(10, 4.8), sharey=True)
for ax, alg in zip(axs, ALG):
    d = e1[e1.algoritmo == alg].set_index("etiqueta").reindex(orden).dropna(subset=["ns"])
    col = [TX2 if e.startswith("serial") else (SERIE[1] if "rand" in e else (SERIE[2] if "simd" in e else SERIE[0]))
           for e in d.index]
    ax.barh(range(len(d)), d.ns, color=col, zorder=3)
    for i, v in enumerate(d.ns):
        ax.text(v * 1.08, i, coma(f"{v:.2f}"), va="center", fontsize=8.5, color=TX)
    ax.set_yticks(range(len(d)))
    ax.set_yticklabels(d.index, fontsize=9)
    ax.invert_yaxis()
    ax.set_xscale("log")
    ax.xaxis.set_major_formatter(COMA)
    ax.set_xlim(0.05, 200)
    ax.set_title(ALG[alg])
    ax.set_xlabel("ns por lanzamiento (escala log)")
    ax.grid(axis="y", visible=False)
fig.suptitle("Costo por lanzamiento: seriales con 1 proceso, MPI con 4 nodos", x=0.01, ha="left",
             fontweight="bold", fontsize=12.5)
guardar(fig, "g1_variantes.png")

# ---------------- E2: escalamiento ----------------
e2 = res[res.experimento == "E2"].copy()
for (alg, et), d in e2.groupby(["algoritmo", "etiqueta"]):
    t1 = d[d.procesos == 1].media.iloc[0]
    e2.loc[d.index, "speedup"] = t1 / d.media
e2["eficiencia_pct"] = 100 * e2.speedup / e2.procesos
e2["desbalance_pct"] = 100 * (e2.calc_max - e2.calc_min) / e2.calc_max
e2.round(6).to_csv(os.path.join(RES, "tabla_E2_escalamiento.csv"), index=False)
fig, axs = plt.subplots(1, 2, figsize=(10, 4.4), sharey=True)
P = [1, 2, 3, 4]
for ax, alg in zip(axs, ALG):
    ax.plot(P, P, ls="--", color=TX2, lw=1.2, zorder=2)
    ax.text(3.0, 3.35, "ideal", ha="right", color=TX2, fontsize=9)
    finales = []
    for i, et in enumerate(["mpi_reduce", "mpi_simd (-O3 native)", "mpi_rand"]):
        d = e2[(e2.algoritmo == alg) & (e2.etiqueta == et)].sort_values("procesos")
        ax.plot(d.procesos, d.speedup, color=SERIE[i], marker=MARCA[i], lw=2, ms=7, mec=SUP,
                label=et, zorder=3)
        finales.append([d.speedup.iloc[-1], i])
    # etiquetas al final de cada linea, separadas al menos 0,14 en el eje y
    finales.sort()
    ys = [f[0] for f in finales]
    for k in range(1, len(ys)):
        ys[k] = max(ys[k], ys[k - 1] + 0.14)
    for (v, i), y in zip(finales, ys):
        ax.annotate(coma(f"{v:.2f}"), (4, v), xytext=(4.12, y), textcoords="data", va="center",
                    fontsize=9, color=SERIE[i])
    ax.set_xticks(P)
    ax.set_xlim(0.8, 4.6)
    ax.set_ylim(0.5, 4.5)
    ax.set_title(ALG[alg])
    ax.set_xlabel("Procesos MPI (1 por nodo)")
    ax.yaxis.set_major_formatter(COMA)
axs[0].set_ylabel("Speedup = T(1) / T(P)")
axs[0].legend(loc="upper left", fontsize=9)
guardar(fig, "g2_escalamiento.png")

# ---------------- E3: tamano ----------------
e3 = res[res.experimento == "E3"].copy()
fig, axs = plt.subplots(1, 2, figsize=(10, 4.4))
filas = []
for alg in ALG:
    s = e3[(e3.algoritmo == alg) & (e3.variante == "serial_opt")].set_index("n")
    m = e3[(e3.algoritmo == alg) & (e3.variante == "mpi_reduce")].set_index("n")
    for n in s.index:
        filas.append({"algoritmo": alg, "n": n, "serial_opt_s": s.media[n], "mpi4_s": m.media[n],
                      "speedup_interno": s.media[n] / m.media[n],
                      "serial_mpirun_s": s.mpirun[n], "mpi4_mpirun_s": m.mpirun[n],
                      "speedup_mpirun": s.mpirun[n] / m.mpirun[n]})
t3 = pd.DataFrame(filas)
t3.round(6).to_csv(os.path.join(RES, "tabla_E3_tamano.csv"), index=False)
ax = axs[0]
for i, alg in enumerate(ALG):
    d = t3[t3.algoritmo == alg]
    ax.plot(d.n, d.speedup_interno, color=SERIE[i], marker=MARCA[i], lw=2, ms=7, mec=SUP,
            label=f"{ALG[alg]}: medido dentro del programa")
    ax.plot(d.n, d.speedup_mpirun, color=SERIE[i], marker=MARCA[i], lw=1.4, ls=":", ms=6, mec=SUP,
            label=f"{ALG[alg]}: contando el arranque de mpirun")
ax.axhline(4, ls="--", color=TX2, lw=1.2)
ax.axhline(1, ls="-", color=TX2, lw=0.8)
ax.set_xscale("log")
ax.set_ylim(0, 4.5)
ax.set_xlabel("N (lanzamientos)")
ax.set_ylabel("Speedup con 4 nodos")
ax.set_title("Speedup según el tamaño")
ax.yaxis.set_major_formatter(COMA)
ax.legend(fontsize=7.5, loc="lower right")
ax = axs[1]
d = t3[t3.algoritmo == "dart"]
ax.plot(d.n, d.serial_opt_s, color=TX2, marker="o", lw=2, label="serial_opt: cálculo")
ax.plot(d.n, d.mpi4_s, color=SERIE[0], marker="s", lw=2, label="mpi_reduce, 4 nodos: cálculo")
ax.plot(d.n, d.mpi4_mpirun_s, color=SERIE[1], marker="^", lw=1.6, ls=":", label="mpi_reduce: total con mpirun")
ax.set_xscale("log")
ax.set_yscale("log")
ax.set_xlabel("N (lanzamientos)")
ax.set_ylabel("Tiempo (s, escala log)")
ax.set_title("Dartboard: tiempo frente a N")
ax.yaxis.set_major_formatter(COMA)
ax.legend(fontsize=8)
guardar(fig, "g3_tamano.png")

# ---------------- E4: reparto ----------------
t4 = res[res.experimento == "E4"].copy()
t4["bloques_por_proceso"] = (t4.n / 65536 / 4).round(0)
fig, ax = plt.subplots(figsize=(8, 4.4))
confs = [("mpi_reduce", 0, "contiguo"), ("mpi_ciclico", 0, "cíclico"),
         ("mpi_dinamico", 1, "dinámico, 1 bloque"), ("mpi_dinamico", 16, "dinámico, 16"),
         ("mpi_dinamico", 256, "dinámico, 256")]
for i, alg in enumerate(ALG):
    ys, es = [], []
    for v, c, _ in confs:
        d = t4[(t4.algoritmo == alg) & (t4.variante == v) & (t4.paquete == c)]
        ys.append(float(d.media.iloc[0]) if len(d) else float("nan"))
        es.append(float(d.desv.iloc[0]) if len(d) else 0)
    xs = [j + (i - 0.5) * 0.4 for j in range(len(confs))]
    ax.bar(xs, ys, width=0.38, yerr=es, color=SERIE[i], label=ALG[alg], zorder=3, capsize=3,
           error_kw={"ecolor": TX2, "lw": 1})
    for x, y in zip(xs, ys):
        ax.text(x, y + 0.04, coma(f"{y:.2f}"), ha="center", fontsize=8.5)
ax.set_xticks(range(len(confs)))
ax.set_xticklabels([c[2] for c in confs], fontsize=9)
ax.set_ylabel("Tiempo (s), N = 10⁹, P = 4")
ax.set_title("Forma de repartir los bloques entre los 4 nodos")
ax.yaxis.set_major_formatter(COMA)
ax.grid(axis="x", visible=False)
ax.legend(fontsize=9)
guardar(fig, "g4_reparto.png")
t4.round(6).to_csv(os.path.join(RES, "tabla_E4_reparto.csv"), index=False)

# ---------------- E5: latencia ----------------
lat = pd.read_csv(os.path.join(RES, "latencia_reto3.csv"))
t5 = lat.groupby(["etiqueta", "procesos"])[["reduce_us", "sendrecv_us", "allreduce_us", "barrier_us"]] \
        .agg(["mean", "std"]).round(2)
t5.to_csv(os.path.join(RES, "tabla_E5_latencia.csv"))
m5 = lat.groupby(["etiqueta", "procesos"])[["reduce_us", "sendrecv_us", "allreduce_us", "barrier_us"]].mean()
fig, ax = plt.subplots(figsize=(8, 4.4))
cats = [f"P = {p}" + (" (2 por nodo)" if e == "2_por_nodo" else "") for e, p in m5.index]
ancho = 0.2
for i, (c, nom) in enumerate([("reduce_us", "MPI_Reduce"), ("sendrecv_us", "Send/Recv al proceso 0"),
                              ("allreduce_us", "MPI_Allreduce"), ("barrier_us", "MPI_Barrier")]):
    xs = [j + (i - 1.5) * (ancho + 0.01) for j in range(len(m5))]
    ax.bar(xs, m5[c], width=ancho, color=SERIE[i], label=nom, zorder=3)
    for x, y in zip(xs, m5[c]):
        ax.text(x, y + 4, f"{y:.0f}", ha="center", fontsize=7.5, color=TX)
ax.set_xticks(range(len(m5)))
ax.set_xticklabels(cats)
ax.set_ylabel("Microsegundos por operación")
ax.set_title("Latencia de juntar el resultado (2 enteros de 64 bits)")
ax.grid(axis="x", visible=False)
ax.legend(fontsize=9, ncol=2)
guardar(fig, "g5_latencia.png")

# ---------------- E6: procesos por nodo ----------------
filas = []
for alg in ALG:
    for nombre, var, binario, n in [("xoshiro (mpi_reduce)", "mpi_reduce", "pi_mpi", 4e9),
                                    ("SIMD (mpi_simd -O3)", "mpi_simd", "pi_mpi_O3n", 1e10),
                                    ("libro (mpi_rand)", "mpi_rand", "pi_mpi", 4e8)]:
        n = int(n)
        t4p = media("E2", alg, var, n, 4, binario)
        t8 = media("E6", alg, var, n, 8, binario)
        th = media("E6", alg, "mpi_omp", n, 4, binario, 2) if var == "mpi_reduce" else float("nan")
        filas.append({"algoritmo": alg, "nucleo": nombre, "P4_1xnodo_s": t4p, "P8_2xnodo_s": t8,
                      "hibrido_4x2_s": th, "ganancia_P8_pct": 100 * (t4p / t8 - 1),
                      "ganancia_hibrido_pct": 100 * (t4p / th - 1)})
t6 = pd.DataFrame(filas)
t6.round(4).to_csv(os.path.join(RES, "tabla_E6_procesos_por_nodo.csv"), index=False)
fig, ax = plt.subplots(figsize=(8.5, 4.4))
etq = [f"{ALG[r.algoritmo]}\n{r.nucleo}" for r in t6.itertuples()]
ax.bar([i - 0.2 for i in range(len(t6))], t6.ganancia_P8_pct, width=0.38, color=SERIE[0],
       label="2 procesos por nodo (P = 8)", zorder=3)
ax.bar([i + 0.2 for i in range(len(t6))], t6.ganancia_hibrido_pct.fillna(0), width=0.38, color=SERIE[2],
       label="1 proceso con 2 hilos OpenMP por nodo", zorder=3)
for i, r in enumerate(t6.itertuples()):
    ax.text(i - 0.2, r.ganancia_P8_pct + (1 if r.ganancia_P8_pct >= 0 else -3),
            coma(f"{r.ganancia_P8_pct:+.0f} %"), ha="center", fontsize=8.5)
    if r.ganancia_hibrido_pct == r.ganancia_hibrido_pct:
        ax.text(i + 0.2, r.ganancia_hibrido_pct + (1 if r.ganancia_hibrido_pct >= 0 else -3),
                coma(f"{r.ganancia_hibrido_pct:+.0f} %"), ha="center", fontsize=8.5)
ax.axhline(0, color=TX2, lw=0.8)
ax.set_xticks(range(len(t6)))
ax.set_xticklabels(etq, fontsize=8)
ax.set_ylabel("Ganancia frente a 1 proceso por nodo (%)")
ax.set_title("Usar los 2 vCPU de cada t3.micro (1 núcleo físico con 2 hilos)")
ax.grid(axis="x", visible=False)
ax.legend(fontsize=9)
guardar(fig, "g6_procesos_por_nodo.png")

# ---------------- E7: N grande ----------------
e7 = df[df.experimento == "E7"][["algoritmo", "semilla", "n", "tiempo_s", "pi_est", "error_abs", "hits", "validos"]]
e7.to_csv(os.path.join(RES, "tabla_E7_n_grande.csv"), index=False)

# ---------------- comparacion con el Reto 2 (OpenMP, i5-10300H) ----------------
# ns por lanzamiento del informe HPCG1-Reto2, tabla 7.1 (N = 2e7, 4 hilos en las paralelas).
# Equipo distinto: se compara la mejora relativa de cada tecnica, no los tiempos absolutos.
reto2 = {"dart": {"serial (libro)": 26.76, "serial_opt": 2.31, "rand(), 4 en paralelo": 150.56,
                  "xoshiro, 4": 0.67, "SIMD -O3, 4": 0.09},
         "needle": {"serial (libro)": 31.33, "serial_opt": 3.83, "rand(), 4 en paralelo": 173.97,
                    "xoshiro, 4": 1.36, "SIMD -O3, 4": 0.14}}
filas = []
for alg in ALG:
    r3 = {"serial (libro)": media("E1", alg, "serial", int(1e8), 1),
          "serial_opt": media("E1", alg, "serial_opt", int(1e9), 1),
          "rand(), 4 en paralelo": media("E1", alg, "mpi_rand", int(1e8), 4),
          "xoshiro, 4": media("E1", alg, "mpi_reduce", int(1e9), 4),
          "SIMD -O3, 4": media("E1", alg, "mpi_simd", int(1e9), 4, "pi_mpi_O3n")}
    ns3 = {k: 1e9 * v / (1e8 if k in ("serial (libro)", "rand(), 4 en paralelo") else 1e9) for k, v in r3.items()}
    for k in reto2[alg]:
        filas.append({"algoritmo": alg, "tecnica": k, "reto2_omp_ns": reto2[alg][k], "reto3_mpi_ns": ns3[k],
                      "reto2_speedup_vs_libro": reto2[alg]["serial (libro)"] / reto2[alg][k],
                      "reto3_speedup_vs_libro": ns3["serial (libro)"] / ns3[k]})
t7 = pd.DataFrame(filas)
t7.round(4).to_csv(os.path.join(RES, "tabla_comparacion_reto2.csv"), index=False)
fig, axs = plt.subplots(1, 2, figsize=(10, 4.4), sharey=True)
for ax, alg in zip(axs, ALG):
    d = t7[t7.algoritmo == alg]
    xs = range(len(d))
    ax.bar([x - 0.2 for x in xs], d.reto2_speedup_vs_libro, width=0.38, color=SERIE[1],
           label="Reto 2: OpenMP, 4 hilos (i5-10300H)", zorder=3)
    ax.bar([x + 0.2 for x in xs], d.reto3_speedup_vs_libro, width=0.38, color=SERIE[0],
           label="Reto 3: MPI, 4 nodos (t3.micro)", zorder=3)
    for x, a, b in zip(xs, d.reto2_speedup_vs_libro, d.reto3_speedup_vs_libro):
        ax.text(x - 0.2, a * 1.1, coma(f"{a:.2g}" if a < 10 else f"{a:.0f}"), ha="center", fontsize=7.5)
        ax.text(x + 0.2, b * 1.1, coma(f"{b:.2g}" if b < 10 else f"{b:.0f}"), ha="center", fontsize=7.5)
    ax.set_yscale("log")
    ax.axhline(1, color=TX2, lw=0.8)
    ax.set_xticks(list(xs))
    ax.set_xticklabels(d.tecnica, fontsize=8.5, rotation=15)
    ax.set_title(ALG[alg])
    ax.yaxis.set_major_formatter(COMA)
    ax.grid(axis="x", visible=False)
axs[0].set_ylabel("Speedup frente al serial del libro (log)")
axs[0].legend(fontsize=8, loc="upper left")
guardar(fig, "g7_reto2_vs_reto3.png")

# ---------------- E8 y E9 (segunda bateria) ----------------
EXF = os.path.join(RES, "resultados_extra.csv")
if os.path.exists(EXF):
    ex = pd.read_csv(EXF)
    # E8: escalamiento debil.  Eficiencia debil = T(1) / T(P) (ideal: 100 %, tiempo constante)
    e8 = ex[ex.experimento == "E8"].groupby(["algoritmo", "variante", "binario", "procesos", "n"]) \
        .agg(media=("tiempo_s", "mean"), desv=("tiempo_s", "std"), mediana=("tiempo_s", "median"),
             reps=("tiempo_s", "size"), calc_max=("calc_max_s", "mean"), calc_min=("calc_min_s", "mean"),
             steal_max=("steal_pct", "max")).reset_index()
    for (alg, var), d in e8.groupby(["algoritmo", "variante"]):
        e8.loc[d.index, "eficiencia_debil_pct"] = 100 * d[d.procesos == 1].mediana.iloc[0] / d.mediana
    e8.round(5).to_csv(os.path.join(RES, "tabla_E8_escalamiento_debil.csv"), index=False)
    fig, ax = plt.subplots(figsize=(7.5, 4.4))
    for i, ((alg, var), d) in enumerate(e8.groupby(["algoritmo", "variante"])):
        d = d.sort_values("procesos")
        ax.plot(d.procesos, d.eficiencia_debil_pct, color=SERIE[i], marker=MARCA[i], lw=2, ms=7, mec=SUP,
                label=f"{ALG[alg]}, {var}")
    ax.axhline(100, ls="--", color=TX2, lw=1.2)
    ax.set_xticks([1, 2, 3, 4])
    ax.set_ylim(80, 110)
    ax.set_xlabel("Procesos MPI (N crece con P: 10⁹ por proceso en mpi_reduce, 2,5·10⁹ en mpi_simd)")
    ax.set_ylabel("Eficiencia débil = T(1) / T(P) (%)")
    ax.set_title("Escalamiento débil: trabajo constante por nodo")
    ax.yaxis.set_major_formatter(COMA)
    ax.legend(fontsize=8.5, loc="lower left")
    guardar(fig, "g8_escalamiento_debil.png")
    # E9: P = 3 con y sin el maestro.  El hostfile no queda en el CSV; en benchmark_extra.sh las
    # corridas de E9 van, por (repeticion, algoritmo, variante), primero sin maestro y luego con el.
    e9 = ex[ex.experimento == "E9"].copy()
    e9["con_maestro"] = e9.groupby(["repeticion", "algoritmo", "variante"]).cumcount().map({0: False, 1: True})
    t9 = e9.groupby(["algoritmo", "variante", "con_maestro"]).agg(
        media=("tiempo_s", "mean"), mediana=("tiempo_s", "median"), desv=("tiempo_s", "std"),
        reps=("tiempo_s", "size"), calc_max=("calc_max_s", "mean"), calc_min=("calc_min_s", "mean"),
        steal_max=("steal_pct", "max")).reset_index()
    t9.round(5).to_csv(os.path.join(RES, "tabla_E9_con_y_sin_maestro.csv"), index=False)
    st = ex.steal_nodos.str.split(";", expand=True).astype(float)
    st.columns = ["MPI-Master", "MPI-Worker-1", "MPI-Worker-2", "MPI-Worker-3"]
    st.describe().round(3).to_csv(os.path.join(RES, "tabla_steal_por_nodo.csv"))
    print("\nE8:\n", e8.round(4).to_string(index=False))
    print("\nE9:\n", t9.round(4).to_string(index=False))
    print("\nSteal en los 4 nodos (E8/E9):\n", st.describe().round(2).to_string())

# ---------------- velocidad de cada nodo ----------------
# Corridas con 1 proceso por nodo y reparto contiguo: todos reciben el mismo trabajo, asi que
# la diferencia de tiempo de calculo entre procesos es diferencia de velocidad entre nodos.
NODOS = ["MPI-Master", "MPI-Worker-1", "MPI-Worker-2", "MPI-Worker-3"]
filas = []
sel = df[df.variante.isin(["mpi_reduce", "mpi_simd", "mpi_rand", "mpi_sendrecv"]) & (df.procesos >= 2)
         & (df.procesos <= 4) & (df.calc_min_s > 0.5)]   # corridas cortas: el redondeo a 0,1 ms domina
for r in sel.itertuples():
    ts = [float(x) for x in str(r.calc_por_proceso).split(";")]
    mn = min(ts)
    for rank, t in enumerate(ts):
        filas.append({"experimento": r.experimento, "algoritmo": r.algoritmo, "variante": r.variante,
                      "procesos": r.procesos, "repeticion": r.repeticion, "nodo": NODOS[rank],
                      "calc_s": t, "relativo_al_mas_rapido": t / mn})
nod = pd.DataFrame(filas)
tn = nod.groupby(["variante", "procesos", "nodo"]).relativo_al_mas_rapido.agg(["mean", "max", "size"]).round(3)
tn.to_csv(os.path.join(RES, "tabla_velocidad_nodos.csv"))
nod["desbalance_pct"] = 100 * (nod.relativo_al_mas_rapido - 1)
peor = nod.groupby(["experimento", "algoritmo", "variante", "procesos", "repeticion"]).desbalance_pct.max()

# ---------------- verificacion ----------------
bloques = df[df.variante.isin(["serial_opt", "mpi_reduce", "mpi_ciclico", "mpi_sendrecv", "mpi_dinamico", "mpi_omp"])
             & (df.binario == "pi_mpi")]
ver = bloques.groupby(["algoritmo", "n", "semilla"]).agg(hits_distintos=("hits", "nunique"),
                                                          corridas=("hits", "size")).reset_index()
ver.to_csv(os.path.join(RES, "tabla_verificacion.csv"), index=False)
print("\nVerificación (deben ser 1 hit distinto por N):")
print(ver.to_string(index=False))
print("\nSteal máximo:", df.steal_pct.max(), "%  | filas:", len(df))
print("\nE1:\n", e1[["algoritmo", "etiqueta", "procesos", "reps", "media", "cv_pct", "ns", "speedup_libro",
                     "speedup_opt"]].round(3).to_string(index=False))
print("\nE2:\n", e2[["algoritmo", "etiqueta", "procesos", "media", "speedup", "eficiencia_pct", "desbalance_pct",
                     "comm"]].round(4).to_string(index=False))
print("\nE3:\n", t3.round(4).to_string(index=False))
print("\nE4:\n", t4[["algoritmo", "variante", "paquete", "media", "desv", "calc_max", "calc_min"]].round(4).to_string(index=False))
print("\nE5:\n", t5.to_string())
print("\nE6:\n", t6.round(2).to_string(index=False))
print("\nE7:\n", e7.to_string(index=False))
print("\nVelocidad relativa de cada nodo (1,00 = el más rápido de la corrida):\n", tn.to_string())
print("\nDesbalance por corrida (máx. %% sobre el más rápido): mediana %.1f %%, p90 %.1f %%, máx %.1f %%"
      % (peor.median(), peor.quantile(0.9), peor.max()))
