#!/usr/bin/env bash
export LC_ALL=C
# perfilar_reto2.sh -- perfilamiento de CPU y memoria del reto (Dartboard y Needles).
#   1) perf stat       : ciclos, instrucciones, IPC, fallos de rama y de cache, por variante
#   2) perf record     : en que funciones se va el tiempo (rand, sqrt, sin, bloqueos...)
#   3) gprof           : perfil por funcion del serial (y su limitacion con libc)
#   4) Valgrind        : Memcheck (errores/fugas), Massif (pico de memoria), Cachegrind (instrucciones y fallos de cache)
# Salida: carpeta perfilado_reto2/   (perfilado_reto2.csv, cachegrind_reto2.csv y archivos de texto)
# Instalacion:  sudo apt install linux-tools-common linux-tools-generic valgrind binutils
#
#   PRUEBA=1 bash ./perfilar_reto2.sh    version corta (N pequenos) para comprobar que todo corre
set -u
export LC_ALL=C
OUT=perfilado_reto2
mkdir -p "$OUT"
N_PERF="${N_PERF:-5e7}"      # perf stat
N_REC="${N_REC:-2e7}"        # perf record, gprof
N_VG="${N_VG:-2e6}"          # Valgrind (hace el programa 20-50 veces mas lento)
HIL="${HIL:-4}"
if [ "${PRUEBA:-0}" = "1" ]; then N_PERF=2e6; N_REC=1e6; N_VG=2e5; fi
for b in pi_mc_O2 pi_mc_O3n pi_mc_g pi_mc_pg; do [ -x "./$b" ] || { echo "Falta ./$b: corre primero 'bash ./compilar.sh'" >&2; exit 1; }; done

bin_de() { [ "$1" = "omp_simd" ] && echo pi_mc_O3n || echo pi_mc_O2; }
hilos_de() { case "$1" in serial|serial_opt) echo 1;; *) echo "$HIL";; esac; }

# ---------------------------------------------------------------- 1) perf stat ----
if command -v perf >/dev/null 2>&1; then
  CSV="$OUT/perfilado_reto2.csv"
  echo "algoritmo,variante,hilos,n,tiempo_s,ciclos,instrucciones,ipc,instr_por_dardo,ramas,fallos_rama,fallos_rama_pct,cache_refs,cache_misses,cache_miss_pct,ctx_involuntarios" > "$CSV"
  echo "[perf stat] N=$N_PERF"
  for alg in dart needle; do
    VARS="serial serial_opt omp_reduction_rand omp_reduction_randr omp_xo omp_simd omp_fs omp_padded"
    [ "$alg" = dart ] && VARS="$VARS mem_aos mem_soa"
    for v in $VARS; do
      b=$(bin_de "$v"); t=$(hilos_de "$v")
      tmp=$(mktemp)
      salida=$(perf stat -x, -e cycles,instructions,branches,branch-misses,cache-references,cache-misses \
               -o "$tmp" "./$b" -a "$alg" -v "$v" -n "$N_PERF" -t "$t" -s 1 2>"$OUT/perf_stat_err.txt")
      [ -z "$salida" ] && { echo "  (perf no pudo medir $alg $v: $(head -c 200 "$OUT/perf_stat_err.txt"))"; rm -f "$tmp"; continue; }
      tiempo=$(echo "$salida" | cut -d, -f5); n=$(echo "$salida" | cut -d, -f3)
      ev() { awk -F, -v e="$1" '$3 ~ e {gsub(/[^0-9]/,"",$1); print $1; exit}' "$tmp"; }
      cyc=$(ev '^cycles'); ins=$(ev '^instructions'); br=$(ev '^branches'); bm=$(ev '^branch-misses')
      cr=$(ev '^cache-references'); cm=$(ev '^cache-misses')
      rm -f "$tmp"
      awk -v a="$alg" -v v="$v" -v t="$t" -v n="$n" -v ti="$tiempo" -v c="${cyc:-0}" -v i="${ins:-0}" \
          -v br="${br:-0}" -v bm="${bm:-0}" -v cr="${cr:-0}" -v cm="${cm:-0}" 'BEGIN{
            printf "%s,%s,%s,%s,%s,%d,%d,%.3f,%.2f,%d,%d,%.2f,%d,%d,%.2f,0\n", a,v,t,n,ti,c,i,(c>0?i/c:0),(n>0?i/n:0),br,bm,(br>0?100*bm/br:0),cr,cm,(cr>0?100*cm/cr:0)}' >> "$CSV"
      echo "  $alg $v: ok"
    done
  done
  echo "  -> $CSV"

# --------------------------------------------------------------- 2) perf record ----
  echo "[perf record] N=$N_REC"
  for cfg in "dart serial 1" "needle serial 1" "dart omp_reduction_rand $HIL" "dart omp_critical $HIL"; do
    set -- $cfg; alg=$1; v=$2; t=$3
    d="$OUT/perf_${alg}_${v}.data"
    perf record -q -F 999 -g -o "$d" "./pi_mc_g" -a "$alg" -v "$v" -n "$N_REC" -t "$t" -s 1 >/dev/null 2>&1 \
      && perf report --stdio --no-children -i "$d" 2>/dev/null | grep -v '^#' | grep -v '^$' | head -45 > "$OUT/perf_report_${alg}_${v}.txt" \
      && echo "  $alg $v: $OUT/perf_report_${alg}_${v}.txt" || echo "  (perf record fallo para $alg $v; revisa /proc/sys/kernel/perf_event_paranoid)"
    rm -f "$d"
  done
else
  echo "AVISO: perf no esta instalado; se omiten perf stat y perf record." >&2
fi

# ------------------------------------------------------------------- 3) gprof ----
if command -v gprof >/dev/null 2>&1; then
  echo "[gprof] N=$N_REC"
  for alg in dart needle; do
    ( cd "$OUT" && rm -f gmon.out && ../pi_mc_pg -a "$alg" -v serial -n "$N_REC" -s 1 >/dev/null && \
      gprof -b ../pi_mc_pg gmon.out > "gprof_${alg}_serial.txt" 2>/dev/null && rm -f gmon.out )
    echo "  -> $OUT/gprof_${alg}_serial.txt"
  done
else
  echo "AVISO: gprof no esta instalado (sudo apt install binutils)." >&2
fi

# ---------------------------------------------------------------- 4) Valgrind ----
if command -v valgrind >/dev/null 2>&1; then
  echo "[valgrind] N=$N_VG"
  # Memcheck
  for v in mem_aos mem_soa omp_xo; do
    valgrind --tool=memcheck --leak-check=full -q ./pi_mc_g -a dart -v $v -n "$N_VG" -t 2 -s 1 > /dev/null 2> "$OUT/memcheck_dart_${v}.txt"
    valgrind --tool=memcheck --leak-check=full ./pi_mc_g -a dart -v $v -n "$N_VG" -t 2 -s 1 2>&1 >/dev/null | grep -E "total heap usage|ERROR SUMMARY|in use at exit|All heap blocks" > "$OUT/memcheck_resumen_dart_${v}.txt"
  done
  echo "  -> memcheck_*"
  # Massif: pico del heap
  for v in mem_aos mem_soa omp_xo; do
    valgrind --tool=massif --massif-out-file="$OUT/massif_dart_${v}.out" ./pi_mc_g -a dart -v $v -n "$N_VG" -t 1 -s 1 >/dev/null 2>&1
    ms_print "$OUT/massif_dart_${v}.out" > "$OUT/massif_dart_${v}.txt" 2>/dev/null
  done
  echo "  -> massif_*"
  # Cachegrind: instrucciones y fallos de cache simulados
  CG="$OUT/cachegrind_reto2.csv"
  echo "algoritmo,variante,n,instrucciones,instr_por_dardo,lecturas_dato,d1_miss,d1_miss_pct,ll_miss,ll_miss_pct" > "$CG"
  for alg in dart needle; do
    VARS="serial serial_opt omp_xo"; [ "$alg" = dart ] && VARS="$VARS mem_aos mem_soa"
    for v in $VARS; do
      t=1
      salida=$(valgrind --tool=cachegrind --cache-sim=yes --cachegrind-out-file=/dev/null ./pi_mc_g -a $alg -v $v -n "$N_VG" -t $t -s 1 2>&1 >/dev/null)
      n=$(printf "%.0f" "$N_VG")
      num() { echo "$salida" | grep -E "$1" | head -1 | sed -E "s/^==[0-9]+== *//" | awk -F: '{gsub(/[ ,]/,"",$2); print $2}' | awk '{print $1}'; }
      ir=$(num '^==[0-9]+== *I *refs')
      dr=$(num '^==[0-9]+== *D *refs' )
      d1=$(num '^==[0-9]+== *D1 *misses')
      ll=$(num '^==[0-9]+== *LLd *misses')
      d1p=$(echo "$salida" | grep -E "D1 *miss rate" | head -1 | sed -E 's/.*: *([0-9.]+)%.*/\1/')
      llp=$(echo "$salida" | grep -E "LLd *miss rate" | head -1 | sed -E 's/.*: *([0-9.]+)%.*/\1/')
      awk -v a=$alg -v v=$v -v n=$n -v ir="${ir:-0}" -v dr="${dr:-0}" -v d1="${d1:-0}" -v d1p="${d1p:-0}" -v ll="${ll:-0}" -v llp="${llp:-0}" \
        'BEGIN{printf "%s,%s,%d,%d,%.1f,%d,%d,%s,%d,%s\n",a,v,n,ir,(n>0?ir/n:0),dr,d1,d1p,ll,llp}' >> "$CG"
      echo "  cachegrind $alg $v: ok"
    done
  done
  echo "  -> $CG"
else
  echo "AVISO: valgrind no esta instalado (sudo apt install valgrind)." >&2
fi
echo "Listo. Revisa la carpeta $OUT/"