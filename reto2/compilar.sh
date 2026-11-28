#!/usr/bin/env bash
# compilar.sh -- compila pi_mc.c con las configuraciones que usa el reto.
#   pi_mc_O0    -O0                       (efecto de no optimizar)
#   pi_mc_O2    -O2                       (configuracion base de todas las comparaciones)
#   pi_mc_O3n   -O3 -march=native         (vectorizacion con las instrucciones de esta CPU)
#   pi_mc_pg    -O1 -g -pg -fno-inline    (para gprof)
#   pi_mc_g     -O2 -g -fno-omit-frame-pointer  (para perf record y Valgrind)
set -e
CF="-Wall -Wextra -fopenmp"
echo "Compilando..."
gcc -O0           $CF -o pi_mc_O0  pi_mc.c -lm
gcc -O2           $CF -o pi_mc_O2  pi_mc.c -lm
gcc -O3 -march=native $CF -o pi_mc_O3n pi_mc.c -lm
gcc -O1 -g -pg -fno-inline $CF -o pi_mc_pg pi_mc.c -lm
gcc -O2 -g -fno-omit-frame-pointer $CF -o pi_mc_g pi_mc.c -lm
echo "Listo. Vectorizacion de los bucles 'omp simd' con -O3 -march=native:"
gcc -O3 -march=native $CF -fopt-info-vec-optimized -o /dev/null pi_mc.c -lm 2>&1 | grep "loop vectorized" | sed 's/^/  /' || true
