#!/usr/bin/env bash
# compilar_y_lanzar.sh -- compila pi_mpi en el maestro, copia los binarios a los workers y
# lanza la bateria en segundo plano.  Uso (en el maestro, dentro de ~/reto3):
#     ./compilar_y_lanzar.sh            compila, distribuye y lanza (reanuda si hay resultados)
#     ./compilar_y_lanzar.sh --limpio   ademas borra los resultados anteriores
set -e
cd "$(dirname "$0")"
sed -i 's/\r$//' pi_mpi.c benchmark_reto3.sh
chmod +x benchmark_reto3.sh
mpicc -O2 -Wall -Wextra -fopenmp -o pi_mpi pi_mpi.c -lm
mpicc -O3 -march=native -Wall -Wextra -fopenmp -o pi_mpi_O3n pi_mpi.c -lm
[ -f hosts ] || cp ~/mpi-matrices/hosts.txt hosts
sed 's/slots=1/slots=2/' hosts > hosts2
for w in MPI-Worker-1 MPI-Worker-2 MPI-Worker-3; do
    ssh "$w" mkdir -p reto3
    scp -q pi_mpi pi_mpi_O3n "$w":reto3/
done
[ "${1:-}" = "--limpio" ] && rm -rf resultados
mkdir -p resultados
setsid nohup ./benchmark_reto3.sh > resultados/salida.txt 2>&1 < /dev/null &
echo "bateria lanzada"
