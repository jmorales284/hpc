#!/usr/bin/env bash
# esperar_y_extra.sh -- espera a que termine benchmark_reto3.sh y lanza benchmark_extra.sh
cd "$(dirname "$0")"
until grep -q " fin$" resultados/progreso_reto3.log; do sleep 30; done
./benchmark_extra.sh > resultados/salida_extra.txt 2>&1
