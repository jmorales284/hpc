#!/usr/bin/env bash
export LC_ALL=C
# benchmark_reto2.sh -- corre todos los experimentos del reto y guarda resultados_reto2.csv
#
#   bash ./benchmark_reto2.sh            corrida completa (unos 40-60 min en un portatil de 4 nucleos)
#   PRUEBA=1 bash ./benchmark_reto2.sh   prueba rapida del flujo (N/100, 2 repeticiones) -> prueba_run/
#
# Variables opcionales:  REPS (5)  HILOS_LIST ("1 2 4 8")  E1_HILOS ("4 8")  ETAPAS ("1 2 3 4 5 6 7 8")
# Es REANUDABLE: si se interrumpe, vuelve a correrlo y salta lo ya medido.
set -u
REPS="${REPS:-5}"
HILOS_LIST="${HILOS_LIST:-1 2 4 8}"
E1_HILOS="${E1_HILOS:-4 8}"
ETAPAS="${ETAPAS:-1 2 3 4 5 6 7 8}"
ESCALA=1
DIR="."
if [ "${PRUEBA:-0}" = "1" ]; then ESCALA=0.01; REPS=2; DIR="prueba_run"; mkdir -p "$DIR"; fi
SALIDA="$DIR/resultados_reto2.csv"
LOG="$DIR/log_reto2.txt"
HDR="experimento,binario,semilla,repeticion,omp_schedule,bloque,algoritmo,variante,n,hilos,tiempo_s,pi_est,error_abs,hits,validos,tiempo2_s"
[ -f "$SALIDA" ] || echo "$HDR" > "$SALIDA"
for b in pi_mc_O0 pi_mc_O2 pi_mc_O3n; do [ -x "./$b" ] || { echo "Falta ./$b: corre primero 'bash ./compilar.sh'" >&2; exit 1; }; done

esc() { awk -v a="$1" -v e="$ESCALA" 'BEGIN{v=a*e; if (v<1000) v=1000; printf "%.0f", v}'; }

# corre EXP BIN ALG VAR N HILOS REP [SCHED] [BLOQUE] [SEMILLA]
corre() {
    local exp="$1" bin="$2" alg="$3" var="$4" n; n=$(printf "%.0f" "$5")
    local t="$6" rep="$7" sched="${8:-}" bloque="${9:-65536}" semilla="${10:-$7}"
    local label="${sched//,/:}"
    local usados="$t"; case "$var" in serial|serial_opt) usados=1;; esac
    local clave="$exp,$bin,$semilla,$rep,$label,$bloque,$alg,$var,$n,$usados,"
    grep -qF -- "$clave" "$SALIDA" 2>/dev/null && return 0
    local linea
    if [ -n "$sched" ]; then
        linea=$(OMP_SCHEDULE="$sched" "./$bin" -a "$alg" -v "$var" -n "$n" -t "$t" -s "$semilla" -b "$bloque")
    else
        linea=$("./$bin" -a "$alg" -v "$var" -n "$n" -t "$t" -s "$semilla" -b "$bloque")
    fi
    [ -z "$linea" ] && { echo "AVISO: sin salida: $bin $alg $var $n $t" >> "$LOG"; return 0; }
    echo "$exp,$bin,$semilla,$rep,$label,$bloque,$linea" >> "$SALIDA"
}
etapa() { echo "[$(date '+%H:%M:%S')] $*" | tee -a "$LOG"; }
quiero() { for e in $ETAPAS; do [ "$e" = "$1" ] && return 0; done; return 1; }
INI=$(date +%s)

# ---- E1: comparacion de todas las variantes (N fijo) ----
if quiero 1; then
  N1=$(esc 2e7); etapa "E1: variantes, N=$N1"
  for alg in dart needle; do
    for rep in $(seq 1 "$REPS"); do
      corre E1_variantes pi_mc_O2 $alg serial     $N1 1 $rep
      corre E1_variantes pi_mc_O2 $alg serial_opt $N1 1 $rep
      for t in $E1_HILOS; do
        for v in omp_critical omp_atomic omp_reduction_rand omp_reduction_randr omp_xo omp_fs omp_padded; do
          corre E1_variantes pi_mc_O2 $alg $v $N1 $t $rep
        done
        corre E1_variantes pi_mc_O3n $alg omp_simd $N1 $t $rep
        corre E1_variantes pi_mc_O2  $alg omp_simd $N1 $t $rep
      done
    done
  done
fi

# ---- E2: escalamiento con el numero de hilos (N grande) ----
if quiero 2; then
  N2=$(esc 1e9); N2b=$(esc 2e7); etapa "E2: escalamiento, N=$N2"
  for alg in dart needle; do
    for rep in $(seq 1 "$REPS"); do
      for t in $HILOS_LIST; do
        corre E2_escalamiento pi_mc_O2  $alg omp_xo            $N2 $t $rep
        corre E2_escalamiento pi_mc_O3n $alg omp_simd          $N2 $t $rep
        corre E2_escalamiento pi_mc_O2  $alg omp_reduction_randr $N2 $t $rep
        corre E2_escalamiento pi_mc_O2  $alg omp_reduction_rand  $N2b $t $rep
      done
    done
  done
fi

# ---- E3: efecto del tamano N (serial contra paralelo) ----
if quiero 3; then
  etapa "E3: tamanos de N"
  T3="${E3_HILOS:-4}"
  for alg in dart needle; do
    for rep in $(seq 1 "$REPS"); do
      for n in 1e5 1e6 1e7 1e8 1e9; do
        N=$(esc $n)
        corre E3_tamanos pi_mc_O2  $alg serial     $N 1 $rep
        corre E3_tamanos pi_mc_O2  $alg serial_opt $N 1 $rep
        corre E3_tamanos pi_mc_O2  $alg omp_xo     $N $T3 $rep
        corre E3_tamanos pi_mc_O3n $alg omp_simd   $N $T3 $rep
      done
    done
  done
fi

# ---- E4: false sharing (contadores contiguos contra contadores separados) ----
if quiero 4; then
  N4=$(esc 2e8); etapa "E4: false sharing, N=$N4"
  for alg in dart needle; do
    for rep in $(seq 1 "$REPS"); do
      for t in $HILOS_LIST; do
        corre E4_falsesharing pi_mc_O2 $alg omp_fs     $N4 $t $rep
        corre E4_falsesharing pi_mc_O2 $alg omp_padded $N4 $t $rep
      done
    done
  done
fi

# ---- E5: memoria (flujo en linea contra arreglos precalculados AoS y SoA) ----
if quiero 5; then
  etapa "E5: memoria"
  T5="${E5_HILOS:-4}"
  for rep in $(seq 1 "$REPS"); do
    for n in 1e7 5e7 1e8; do
      N=$(esc $n)
      corre E5_memoria pi_mc_O2 dart omp_xo   $N $T5 $rep
      corre E5_memoria pi_mc_O2 dart mem_aos  $N $T5 $rep
      corre E5_memoria pi_mc_O2 dart mem_soa  $N $T5 $rep
      corre E5_memoria pi_mc_O2 dart mem_aos  $N 1 $rep
      corre E5_memoria pi_mc_O2 dart mem_soa  $N 1 $rep
    done
  done
fi

# ---- E6: planificacion (schedule) y tamano de bloque ----
if quiero 6; then
  N6=$(esc 1e8); etapa "E6: schedule y bloque, N=$N6"
  T6="${E6_HILOS:-4}"
  for rep in $(seq 1 "$REPS"); do
    for bl in 256 4096 65536 1048576; do
      for sc in "static" "dynamic,1" "guided"; do
        corre E6_schedule pi_mc_O2 dart omp_sched $N6 $T6 $rep "$sc" $bl
      done
    done
  done
fi

# ---- E7: convergencia del error (muchas semillas) ----
if quiero 7; then
  etapa "E7: convergencia del error"
  for alg in dart needle; do
    for n in 1e3 1e4 1e5 1e6 1e7 1e8 1e9; do
      N=$(esc $n)
      if [ "$ESCALA" = "1" ] && [ "$n" = "1e9" ]; then SEM=10; elif [ "$n" = "1e8" ]; then SEM=20; else SEM=40; fi
      [ "$ESCALA" != "1" ] && SEM=5
      for s in $(seq 1 $SEM); do
        corre E7_convergencia pi_mc_O3n $alg omp_simd $N "${E7_HILOS:-4}" 1 "" 65536 $((1000 + s))
      done
    done
  done
fi

# ---- E8: banderas de compilacion ----
if quiero 8; then
  N8=$(esc 1e8); etapa "E8: banderas, N=$N8"
  for alg in dart needle; do
    for rep in $(seq 1 "$REPS"); do
      for b in pi_mc_O0 pi_mc_O2 pi_mc_O3n; do
        corre E8_banderas $b $alg serial     $N8 1 $rep
        corre E8_banderas $b $alg serial_opt $N8 1 $rep
        corre E8_banderas $b $alg omp_xo     $N8 4 $rep
        corre E8_banderas $b $alg omp_simd   $N8 4 $rep
      done
    done
  done
fi

etapa "TERMINADO. Filas: $(($(wc -l < "$SALIDA") - 1)). Tiempo total: $(( ($(date +%s) - INI) / 60 )) minutos."
