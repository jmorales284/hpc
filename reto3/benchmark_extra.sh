#!/usr/bin/env bash
# benchmark_extra.sh -- segunda bateria del Reto 3; se lanza al terminar benchmark_reto3.sh.
#
#   E8 escalamiento debil   N crece con P (N = P x 1e9 en mpi_reduce, P x 2,5e9 en mpi_simd)
#   E9 sin el maestro       P = 3 solo con los workers, frente a P = 3 con el maestro (E2)
#   R  re-medicion          corridas de la primera bateria con steal > 2 % en el maestro o con
#                           tiempo > 10 % sobre la mediana de su configuracion: se repiten una vez
#                           y van a resultados_remedicion.csv (las originales no se borran)
#
# En esta bateria el steal se mide en los cuatro nodos (columna steal_nodos, separada por ';').
set -u
cd "$(dirname "$0")"
CSV=resultados/resultados_extra.csv
REM=resultados/resultados_remedicion.csv
HECHOS=resultados/hechos_extra.txt
LOG=resultados/progreso_reto3.log
REPS=${REPS:-5}
NODOS="MPI-Master MPI-Worker-1 MPI-Worker-2 MPI-Worker-3"
touch "$HECHOS"
grep -v MPI-Master hosts > hosts_workers
CAB="experimento,binario,semilla,repeticion,$(./pi_mpi -H | tr -d '\r'),tiempo_mpirun_s,steal_pct,steal_nodos"
[ -s "$CSV" ] || echo "$CAB" > "$CSV"
[ -s "$REM" ] || echo "$CAB,fila_original" > "$REM"

# "total steal" de /proc/stat en los 4 nodos, en paralelo
leer_steal() {
    for h in $NODOS; do
        ssh -n -o BatchMode=yes "$h" "awk '/^cpu /{t=0; for(i=2;i<=9;i++) t+=\$i; print t, \$9}' /proc/stat" > "/tmp/st_$h" &
    done
    wait
    for h in $NODOS; do cat "/tmp/st_$h"; done | tr '\n' ' '
}
pct() {   # pct "<antes>" "<despues>"  ->  steal del maestro y lista de los 4 nodos
    python3 - "$1" "$2" <<'EOF'
import sys
a = list(map(int, sys.argv[1].split())); b = list(map(int, sys.argv[2].split()))
v = []
for k in range(0, len(a), 2):
    dt, ds = b[k] - a[k], b[k + 1] - a[k + 1]
    v.append(100 * ds / dt if dt > 0 else 0.0)
print(f"{v[0]:.2f},{';'.join(f'{x:.2f}' for x in v)}")
EOF
}

# corre <archivo> <experimento> <binario> <semilla> <rep> <np> <hostfile> <extra> <args...>
corre() {
    local out=$1 exp=$2 bin=$3 sem=$4 rep=$5 np=$6 hf=$7 extra=$8; shift 8
    local id="$exp|$bin|$sem|$rep|$np|$hf|$*"
    grep -qxF "$id" "$HECHOS" && return
    local a0 a1 ta tb linea
    a0=$(leer_steal)
    ta=$(date +%s.%N)
    linea=$(mpirun --hostfile "$hf" --map-by node --bind-to none -np "$np" ./"$bin" -s "$sem" "$@" 2>/dev/null < /dev/null | tail -1 | tr -d '\r')
    tb=$(date +%s.%N)
    a1=$(leer_steal)
    if [ -z "$linea" ]; then echo "$(date '+%F %T') FALLO $id" >> "$LOG"; return; fi
    local wall st
    wall=$(python3 -c "print(f'{$tb-$ta:.4f}')")
    st=$(pct "$a0" "$a1")
    echo "$exp,$bin,$sem,$rep,$linea,$wall,$st$extra" >> "$out"
    echo "$id" >> "$HECHOS"
    echo "$(date '+%F %T') $exp rep$rep np$np $* -> $(echo "$linea" | cut -d, -f6) s (steal $st)" >> "$LOG"
}

echo "$(date '+%F %T') inicio bateria extra" >> "$LOG"
S=12345
# R: re-medicion de corridas atipicas de la primera bateria
python3 - > /tmp/remedir.txt <<'EOF'
import csv, statistics
filas = list(csv.DictReader(open("resultados/resultados_reto3.csv")))
grupos = {}
for i, f in enumerate(filas):
    k = (f["experimento"], f["binario"], f["algoritmo"], f["variante"], f["n"], f["procesos"], f["hilos"], f["paquete"])
    grupos.setdefault(k, []).append((i, f))
for k, g in grupos.items():
    med = statistics.median(float(f["tiempo_s"]) for _, f in g)
    for i, f in g:
        t = float(f["tiempo_s"])
        if float(f["steal_pct"]) > 2 or t > 1.10 * med:
            exp, binario, alg, var, n, P, hilos, paq = k
            args = f"-a {alg} -v {var} -n {n}"
            if var == "mpi_omp": args += f" -t {hilos}"
            if var == "mpi_dinamico": args += f" -c {paq}"
            hf = "hosts2" if P == "8" else ("hosts" if P != "1" or var.startswith("mpi") else "hosts")
            print(f"{i + 2}|{exp}|{binario}|{f['semilla']}|{f['repeticion']}|{P}|{hf}|{args}")
EOF
echo "$(date '+%F %T') re-medicion: $(wc -l < /tmp/remedir.txt) corridas" >> "$LOG"
while IFS='|' read -r fila exp bin sem rep np hf args; do
    # shellcheck disable=SC2086
    corre "$REM" "R$exp" "$bin" "$sem" "$rep" "$np" "$hf" ",$fila" $args
done < /tmp/remedir.txt

for rep in $(seq 1 "$REPS"); do
    for a in dart needle; do
        # E8: escalamiento debil (trabajo por proceso constante)
        for p in 1 2 3 4; do
            corre "$CSV" E8 pi_mpi     $S $rep $p hosts "" -a $a -v mpi_reduce -n "${p}e9"
            corre "$CSV" E8 pi_mpi_O3n $S $rep $p hosts "" -a $a -v mpi_simd   -n "$((p * 25))e8"
        done
        # E9: P = 3 sin el maestro (solo workers), mismas cargas que E2
        corre "$CSV" E9 pi_mpi     $S $rep 3 hosts_workers "" -a $a -v mpi_reduce -n 4e9
        corre "$CSV" E9 pi_mpi_O3n $S $rep 3 hosts_workers "" -a $a -v mpi_simd   -n 1e10
        corre "$CSV" E9 pi_mpi     $S $rep 3 hosts         "" -a $a -v mpi_reduce -n 4e9
        corre "$CSV" E9 pi_mpi_O3n $S $rep 3 hosts         "" -a $a -v mpi_simd   -n 1e10
    done
done
echo "$(date '+%F %T') fin extra" >> "$LOG"
