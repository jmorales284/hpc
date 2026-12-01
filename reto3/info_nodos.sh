#!/usr/bin/env bash
# info_nodos.sh -- resumen del hardware de los 4 nodos (se corre en el maestro).
for h in MPI-Master MPI-Worker-1 MPI-Worker-2 MPI-Worker-3; do
    ssh -o BatchMode=yes "$h" '
        echo "== $(hostname)"
        lscpu | grep -E "^Model name|^CPU\(s\)|^Thread|^Core|^L1d|^L2|^L3"
        grep -o -w -E "avx2|avx512f" /proc/cpuinfo | sort -u | tr "\n" " "; echo
        free -m | awk "/Mem/{print \"RAM: \" \$2 \" MiB\"}"
        gcc --version | head -1
        mpirun --version | head -1
        grep PRETTY /etc/os-release'
done
