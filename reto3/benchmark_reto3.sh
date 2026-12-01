#!/usr/bin/env bash
# benchmark_reto3.sh -- experimentos del Reto 3 (Monte Carlo para PI con MPI) en el cluster.
#
# Se corre en el maestro, desde la carpeta que tiene pi_mpi, pi_mpi_O3n, hosts y hosts2:
#     nohup ./benchmark_reto3.sh > resultados/salida.txt 2>&1 &
# Es reanudable: cada medicion terminada se anota en resultados/hechos.txt y se salta si el
# laboratorio corta la sesion y se vuelve a lanzar el script.
#
#   E1 variantes        todas las variantes, P = 4 (seriales con P = 1)
#   E2 escalamiento     P = 1, 2, 3, 4 para mpi_reduce, mpi_simd y mpi_rand
#   E3 tamano           N = 1e5 ... 1e10, serial_opt (P = 1) contra mpi_reduce (P = 4)
#   E4 reparto          bloques contiguos, ciclicos y maestro-trabajador con paquetes de 1, 16 y 256
#   E5 latencia         Reduce, Send/Recv, Allreduce y Barrier con P = 2, 3, 4
#   E6 procesos x nodo  2 procesos por nodo (P = 8) y 1 proceso con 2 hilos OpenMP (hibrido)
#   E7 N grande         mpi_simd con N = 1e11 y tres semillas
set -u
cd "$(dirname "$0")"
mkdir -p resultados
CSV=resultados/resultados_reto3.csv
LAT=resultados/latencia_reto3.csv
HECHOS=resultados/hechos.txt
LOG=resultados/progreso_reto3.log
REPS=${REPS:-5}
H1="--hostfile hosts --map-by node --bind-to none"
H2="--hostfile hosts2 --map-by node --bind-to none"
touch "$HECHOS"
[ -s "$CSV" ] || echo "experimento,binario,semilla,repeticion,$(./pi_mpi -H | tr -d '\r'),tiempo_mpirun_s,steal_pct" > "$CSV"
[ -s "$LAT" ] || echo "repeticion,etiqueta,procesos,iteraciones,reduce_us,sendrecv_us,allreduce_us,barrier_us" > "$LAT"

steal() { awk '/^cpu /{t=0; for(i=2;i<=9;i++) t+=$i; print t, $9}' /proc/stat; }

# corre <experimento> <binario> <semilla> <rep> <np> <hostfile:1|2> <argumentos de pi_mpi...>
corre() {
    local exp=$1 bin=$2 sem=$3 rep=$4 np=$5 hf=$6; shift 6
    local id="$exp|$bin|$sem|$rep|$np|$hf|$*"
    grep -qxF "$id" "$HECHOS" && return
    local opts=$H1; [ "$hf" = 2 ] && opts=$H2
    read -r t0 s0 < <(steal)
    local a b linea
    a=$(date +%s.%N)
    linea=$(mpirun $opts -np "$np" ./"$bin" -s "$sem" "$@" 2>/dev/null | tail -1 | tr -d '\r')
    b=$(date +%s.%N)
    read -r t1 s1 < <(steal)
    if [ -z "$linea" ]; then echo "$(date '+%F %T') FALLO $id" >> "$LOG"; return; fi
    local wall stp
    wall=$(awk -v a="$a" -v b="$b" 'BEGIN{printf "%.4f", b-a}')
    stp=$(awk -v d="$((t1 - t0))" -v s="$((s1 - s0))" 'BEGIN{printf "%.2f", (d>0 ? 100*s/d : 0)}')
    echo "$exp,$bin,$sem,$rep,$linea,$wall,$stp" >> "$CSV"
    echo "$id" >> "$HECHOS"
    echo "$(date '+%F %T') $exp rep$rep np$np $* -> $(echo "$linea" | cut -d, -f6) s (steal $stp %)" >> "$LOG"
}

latencia() {   # latencia <rep> <np> <hostfile> <etiqueta>
    local id="E5|$1|$2|$3|$4"
    grep -qxF "$id" "$HECHOS" && return
    local opts=$H1; [ "$3" = 2 ] && opts=$H2
    local linea
    linea=$(mpirun $opts -np "$2" ./pi_mpi -v latencia -n 2000 2>/dev/null | tail -1 | tr -d '\r')
    [ -z "$linea" ] && return
    echo "$1,$4,$(echo "$linea" | cut -d, -f2-)" >> "$LAT"
    echo "$id" >> "$HECHOS"
}

echo "$(date '+%F %T') inicio (REPS=$REPS)" >> "$LOG"
S=12345
for rep in $(seq 1 "$REPS"); do
    for a in dart needle; do
        # E1: comparacion de variantes
        corre E1 pi_mpi     $S $rep 1 1 -a $a -v serial     -n 1e8
        corre E1 pi_mpi     $S $rep 1 1 -a $a -v serial_opt -n 1e9
        corre E1 pi_mpi     $S $rep 4 1 -a $a -v mpi_rand   -n 1e8
        for v in mpi_reduce mpi_ciclico mpi_sendrecv mpi_dinamico; do
            corre E1 pi_mpi $S $rep 4 1 -a $a -v $v -n 1e9
        done
        corre E1 pi_mpi     $S $rep 4 1 -a $a -v mpi_omp  -t 2 -n 1e9
        corre E1 pi_mpi     $S $rep 4 1 -a $a -v mpi_simd -n 1e9
        corre E1 pi_mpi_O3n $S $rep 4 1 -a $a -v mpi_simd -n 1e9
        corre E1 pi_mpi_O3n $S $rep 4 1 -a $a -v mpi_reduce -n 1e9
        corre E1 pi_mpi_O3n $S $rep 1 1 -a $a -v serial_opt -n 1e9

        # E2: escalamiento
        for p in 1 2 3 4; do
            corre E2 pi_mpi     $S $rep $p 1 -a $a -v mpi_reduce -n 4e9
            corre E2 pi_mpi_O3n $S $rep $p 1 -a $a -v mpi_simd   -n 1e10
            corre E2 pi_mpi     $S $rep $p 1 -a $a -v mpi_rand   -n 4e8
        done

        # E4: forma de repartir el trabajo
        corre E4 pi_mpi $S $rep 4 1 -a $a -v mpi_reduce  -n 1e9
        corre E4 pi_mpi $S $rep 4 1 -a $a -v mpi_ciclico -n 1e9
        for c in 1 16 256; do
            corre E4 pi_mpi $S $rep 4 1 -a $a -v mpi_dinamico -c $c -n 1e9
        done

        # E6: dos procesos por nodo e hibrido MPI + OpenMP
        corre E6 pi_mpi     $S $rep 8 2 -a $a -v mpi_reduce -n 4e9
        corre E6 pi_mpi     $S $rep 4 1 -a $a -v mpi_omp -t 2 -n 4e9
        corre E6 pi_mpi_O3n $S $rep 8 2 -a $a -v mpi_simd -n 1e10
        corre E6 pi_mpi     $S $rep 8 2 -a $a -v mpi_rand -n 4e8
    done

    # E5: latencia de la comunicacion
    for p in 2 3 4; do latencia $rep $p 1 "1_por_nodo"; done
    latencia $rep 8 2 "2_por_nodo"
done

# E3: tamano del problema (N = 1e10 con 3 repeticiones)
for rep in $(seq 1 "$REPS"); do
    for a in dart needle; do
        for n in 1e5 1e6 1e7 1e8 1e9 1e10; do
            [ "$n" = 1e10 ] && [ "$rep" -gt 3 ] && continue
            corre E3 pi_mpi $S $rep 1 1 -a $a -v serial_opt -n $n
            corre E3 pi_mpi $S $rep 4 1 -a $a -v mpi_reduce -n $n
        done
    done
done

# E7: N grande con la mejor variante (una corrida por semilla)
for sem in 1 2 3; do
    for a in dart needle; do
        corre E7 pi_mpi_O3n $sem 1 4 1 -a $a -v mpi_simd -n 1e11
    done
done
echo "$(date '+%F %T') fin" >> "$LOG"
