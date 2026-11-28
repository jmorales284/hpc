## E1. Comparacion de variantes (N = 20.000.000)

### Dartboard

| Variante | Hilos | Tiempo medio (s) | Desv. est. (s) | ns por dardo | Speedup vs serial |
| --- | --- | --- | --- | --- | --- |
| serial | 1 | 0,5352 | 0,0354 | 26,76 | 1,00 |
| serial_opt | 1 | 0,0461 | 0,0008 | 2,31 | 11,60 |
| omp_critical | 4 | 3,7235 | 0,6638 | 186,18 | 0,14 |
| omp_critical | 8 | 5,4162 | 0,3672 | 270,81 | 0,10 |
| omp_atomic | 4 | 3,2834 | 0,5107 | 164,17 | 0,16 |
| omp_atomic | 8 | 5,0331 | 0,3961 | 251,66 | 0,11 |
| omp_reduction_rand | 4 | 3,0112 | 0,5099 | 150,56 | 0,18 |
| omp_reduction_rand | 8 | 4,8640 | 0,3469 | 243,20 | 0,11 |
| omp_reduction_randr | 4 | 0,0412 | 0,0054 | 2,06 | 12,98 |
| omp_reduction_randr | 8 | 0,0347 | 0,0018 | 1,74 | 15,41 |
| omp_xo | 4 | 0,0134 | 0,0016 | 0,67 | 39,88 |
| omp_xo | 8 | 0,0144 | 0,0007 | 0,72 | 37,11 |
| omp_fs | 4 | 0,0636 | 0,0131 | 3,18 | 8,42 |
| omp_fs | 8 | 0,0462 | 0,0052 | 2,31 | 11,59 |
| omp_padded | 4 | 0,0284 | 0,0041 | 1,42 | 18,82 |
| omp_padded | 8 | 0,0229 | 0,0004 | 1,15 | 23,35 |
| omp_simd (-O2) | 4 | 0,0041 | 0,0006 | 0,20 | 131,17 |
| omp_simd (-O2) | 8 | 0,0040 | 0,0002 | 0,20 | 135,13 |
| omp_simd (-O3 -march=native) | 4 | 0,0018 | 0,0003 | 0,09 | 300,86 |
| omp_simd (-O3 -march=native) | 8 | 0,0017 | 0,0001 | 0,08 | 315,92 |

### Needles

| Variante | Hilos | Tiempo medio (s) | Desv. est. (s) | ns por dardo | Speedup vs serial |
| --- | --- | --- | --- | --- | --- |
| serial | 1 | 0,6265 | 0,0089 | 31,33 | 1,00 |
| serial_opt | 1 | 0,0766 | 0,0008 | 3,83 | 8,17 |
| omp_critical | 4 | 3,8768 | 0,0924 | 193,84 | 0,16 |
| omp_critical | 8 | 6,3480 | 0,0358 | 317,40 | 0,10 |
| omp_atomic | 4 | 3,5519 | 0,0311 | 177,59 | 0,18 |
| omp_atomic | 8 | 6,1422 | 0,0585 | 307,11 | 0,10 |
| omp_reduction_rand | 4 | 3,4794 | 0,1341 | 173,97 | 0,18 |
| omp_reduction_rand | 8 | 5,8217 | 0,0181 | 291,08 | 0,11 |
| omp_reduction_randr | 4 | 0,0978 | 0,0031 | 4,89 | 6,41 |
| omp_reduction_randr | 8 | 0,0792 | 0,0005 | 3,96 | 7,91 |
| omp_xo | 4 | 0,0272 | 0,0086 | 1,36 | 23,04 |
| omp_xo | 8 | 0,0267 | 0,0003 | 1,33 | 23,51 |
| omp_fs | 4 | 0,1705 | 0,0099 | 8,52 | 3,68 |
| omp_fs | 8 | 0,1202 | 0,0011 | 6,01 | 5,21 |
| omp_padded | 4 | 0,0492 | 0,0001 | 2,46 | 12,74 |
| omp_padded | 8 | 0,0374 | 0,0002 | 1,87 | 16,76 |
| omp_simd (-O2) | 4 | 0,0063 | 0,0001 | 0,32 | 98,79 |
| omp_simd (-O2) | 8 | 0,0058 | 0,0000 | 0,29 | 107,43 |
| omp_simd (-O3 -march=native) | 4 | 0,0028 | 0,0000 | 0,14 | 225,66 |
| omp_simd (-O3 -march=native) | 8 | 0,0027 | 0,0000 | 0,13 | 236,34 |

## E2. Escalamiento con el numero de hilos

### Dartboard: tiempo medio (s)

| Variante | N | 1 hilos | 2 hilos | 4 hilos | 8 hilos |
| --- | --- | --- | --- | --- | --- |
| omp_xo | 1.000.000.000 | 2,412 | 1,209 | 0,654 | 0,677 |
| omp_simd | 1.000.000.000 | 0,298 | 0,154 | 0,085 | 0,080 |
| omp_reduction_randr | 1.000.000.000 | 7,430 | 3,883 | 2,079 | 1,687 |
| omp_reduction_rand | 20.000.000 | 0,500 | 7,796 | 2,823 | 4,889 |

### Dartboard: speedup respecto a 1 hilo de la misma variante y eficiencia con 8 hilos

| Variante | 1 hilos | 2 hilos | 4 hilos | 8 hilos | Eficiencia (8) |
| --- | --- | --- | --- | --- | --- |
| omp_xo | 1,00 | 2,00 | 3,69 | 3,56 | 0,45 |
| omp_simd | 1,00 | 1,94 | 3,52 | 3,70 | 0,46 |
| omp_reduction_randr | 1,00 | 1,91 | 3,57 | 4,40 | 0,55 |
| omp_reduction_rand | 1,00 | 0,06 | 0,18 | 0,10 | 0,01 |

### Needles: tiempo medio (s)

| Variante | N | 1 hilos | 2 hilos | 4 hilos | 8 hilos |
| --- | --- | --- | --- | --- | --- |
| omp_xo | 1.000.000.000 | 4,076 | 2,062 | 1,115 | 1,150 |
| omp_simd | 1.000.000.000 | 0,497 | 0,255 | 0,141 | 0,136 |
| omp_reduction_randr | 1.000.000.000 | 18,499 | 9,543 | 5,157 | 3,939 |
| omp_reduction_rand | 20.000.000 | 0,630 | 7,621 | 3,364 | 5,548 |

### Needles: speedup respecto a 1 hilo de la misma variante y eficiencia con 8 hilos

| Variante | 1 hilos | 2 hilos | 4 hilos | 8 hilos | Eficiencia (8) |
| --- | --- | --- | --- | --- | --- |
| omp_xo | 1,00 | 1,98 | 3,66 | 3,54 | 0,44 |
| omp_simd | 1,00 | 1,95 | 3,52 | 3,67 | 0,46 |
| omp_reduction_randr | 1,00 | 1,94 | 3,59 | 4,70 | 0,59 |
| omp_reduction_rand | 1,00 | 0,08 | 0,19 | 0,11 | 0,01 |

## E3. Efecto del tamano N

### Dartboard: tiempo medio (s)

| N | serial | serial_opt | omp_xo | omp_simd |
| --- | --- | --- | --- | --- |
| 100.000 | 0,0028 | 0,0002 | 0,0003 | 0,0001 |
| 1.000.000 | 0,0275 | 0,0024 | 0,0008 | 0,0002 |
| 10.000.000 | 0,2685 | 0,0239 | 0,0062 | 0,0008 |
| 100.000.000 | 2,6419 | 0,2373 | 0,0614 | 0,0076 |
| 1.000.000.000 | 25,7818 | 2,3547 | 0,6432 | 0,0834 |

### Needles: tiempo medio (s)

| N | serial | serial_opt | omp_xo | omp_simd |
| --- | --- | --- | --- | --- |
| 100.000 | 0,0034 | 0,0004 | 0,0004 | 0,0001 |
| 1.000.000 | 0,0324 | 0,0040 | 0,0012 | 0,0002 |
| 10.000.000 | 0,3159 | 0,0393 | 0,0103 | 0,0013 |
| 100.000.000 | 3,1363 | 0,3990 | 0,1039 | 0,0122 |
| 1.000.000.000 | 31,6034 | 3,9246 | 1,0775 | 0,1385 |

## E4. False sharing (contadores contiguos contra separados 128 bytes)

### Dartboard (N = 200.000.000)

| Hilos | omp_fs (s) | omp_padded (s) | Razon fs / padded |
| --- | --- | --- | --- |
| 1 | 1,000 | 0,975 | 1,02 |
| 2 | 0,771 | 0,539 | 1,43 |
| 4 | 0,676 | 0,281 | 2,40 |
| 8 | 0,424 | 0,226 | 1,88 |

### Needles (N = 200.000.000)

| Hilos | omp_fs (s) | omp_padded (s) | Razon fs / padded |
| --- | --- | --- | --- |
| 1 | 1,793 | 1,791 | 1,00 |
| 2 | 1,341 | 0,943 | 1,42 |
| 4 | 1,524 | 0,500 | 3,05 |
| 8 | 1,050 | 0,386 | 2,72 |

## E5. Memoria: flujo en linea contra arreglos precalculados (Dartboard)

| N | Datos (MB) | flujo en linea (4 h) | AoS total (4 h) | SoA total (4 h) | AoS solo conteo (4 h) | SoA solo conteo (4 h) | AoS total (1 h) | SoA total (1 h) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 10.000.000 | 160 | 0,006 | 0,032 | 0,036 | 0,009 | 0,009 | 0,078 | 0,077 |
| 50.000.000 | 800 | 0,032 | 0,166 | 0,171 | 0,042 | 0,043 | 0,388 | 0,381 |
| 100.000.000 | 1.600 | 0,063 | 0,344 | 0,353 | 0,085 | 0,083 | 0,802 | 0,806 |

## E6. Planificacion (schedule) y tamano de bloque (Dartboard)

N = 100.000.000. 4 hilos. Tiempo medio (s) segun los dardos por bloque.

| schedule | bloque 256 | bloque 4.096 | bloque 65.536 | bloque 1.048.576 |
| --- | --- | --- | --- | --- |
| static | 0,068 | 0,071 | 0,072 | 0,068 |
| dynamic:1 | 0,072 | 0,068 | 0,069 | 0,067 |
| guided | 0,068 | 0,068 | 0,068 | 0,068 |

## E7. Convergencia del error con N

| N | Semillas | Dartboard error RMS | Dartboard teorico | Needles error RMS | Needles teorico |
| --- | --- | --- | --- | --- | --- |
| 1.000 | 40 | 4,07e-02 | 5,19e-02 | 8,49e-02 | 8,47e-02 |
| 10.000 | 40 | 1,37e-02 | 1,64e-02 | 2,45e-02 | 2,68e-02 |
| 100.000 | 40 | 5,45e-03 | 5,19e-03 | 7,25e-03 | 8,47e-03 |
| 1.000.000 | 40 | 1,43e-03 | 1,64e-03 | 2,87e-03 | 2,68e-03 |
| 10.000.000 | 40 | 4,52e-04 | 5,19e-04 | 6,87e-04 | 8,47e-04 |
| 100.000.000 | 20 | 2,05e-04 | 1,64e-04 | 2,48e-04 | 2,68e-04 |
| 1.000.000.000 | 10 | 2,60e-05 | 5,19e-05 | 8,08e-05 | 8,47e-05 |

## E8. Banderas de compilacion

### Dartboard (N = 100.000.000); tiempo medio (s)

| Variante | -O0 | -O2 | -O3 -march=native |
| --- | --- | --- | --- |
| serial | 2,970 | 2,842 | 2,805 |
| serial_opt | 2,740 | 0,247 | 0,250 |
| omp_xo (4 h) | 0,801 | 0,065 | 0,066 |
| omp_simd (4 h) | 0,350 | 0,027 | 0,009 |

### Needles (N = 100.000.000); tiempo medio (s)

| Variante | -O0 | -O2 | -O3 -march=native |
| --- | --- | --- | --- |
| serial | 3,488 | 3,177 | 3,142 |
| serial_opt | 3,838 | 0,393 | 0,376 |
| omp_xo (4 h) | 1,074 | 0,118 | 0,103 |
| omp_simd (4 h) | 0,445 | 0,034 | 0,017 |

## Verificacion de reproducibilidad (Dartboard)

Para cada par (N, semilla), las variantes por bloques (`serial_opt`, `omp_xo`, `omp_sched`, `mem_aos`, `mem_soa`) deben dar exactamente el mismo numero de aciertos, sin importar los hilos: 30 de 35 combinaciones lo cumplen.
