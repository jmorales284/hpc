# Computación de Alto Rendimiento (HPC) — C, Pthreads, OpenMP y MPI

Trabajos de la materia **Computación de Alto Rendimiento** (Ingeniería de Sistemas y Computación, Universidad Tecnológica de Pereira). Cada carpeta toma un problema clásico, lo paraleliza con una técnica distinta y **mide** el resultado: speedup, eficiencia, perfilado de CPU y memoria, y comparación entre variantes.

| Carpeta | Problema | Técnica | Entorno |
|---|---|---|---|
| [`caso1/`](caso1) | Multiplicación de matrices cuadradas | Secuencial, **Pthreads** y **procesos (fork + memoria compartida)** | Portátil Linux, Intel i5-10300H (4 núcleos / 8 hilos) |
| [`caso2/`](caso2) | Multiplicación de matrices | **OpenMP** (4 estrategias de paralelización) + perfilado con **gprof** y **Valgrind (massif)** | Igual |
| [`reto2/`](reto2) | Estimación de π por Monte Carlo (Dartboard y agujas de Buffon) | **OpenMP**: critical, atomic, reduction, generadores por hilo, SIMD | Igual |
| [`reto3/`](reto3) | Estimación de π por Monte Carlo | **MPI** (Open MPI 4.1) sobre un **clúster de 4 nodos en AWS** | 1 maestro + 3 workers EC2, Ubuntu 24.04 |

## Resultados destacados

- **Multiplicación de matrices (caso 1 y 2):** speedup de hasta **~4,4×** con OpenMP (`collapse`, 4 hilos), que es el máximo esperable en 4 núcleos físicos. Con 8 o más hilos el rendimiento se estanca o cae porque el *hyper-threading* no aporta en un código limitado por memoria. Las tablas están en [`caso2/tabla_speedup.csv`](caso2/tabla_speedup.csv).
- **Monte Carlo con OpenMP (reto 2):** la versión "del libro" con `rand()` y `#pragma omp critical` es *más lenta* que la serial por la contención. Con un generador por hilo (xoshiro256+), sin raíces ni trigonometría y con `reduction`, el tiempo para 20 M de dardos baja de **0,60 s a 0,016 s (~37×)**.
- **Monte Carlo con MPI en AWS (reto 3):** escalamiento fuerte casi lineal, de **3,98× con 4 procesos (eficiencia ≈ 99,6 %)**. Se comparó `MPI_Reduce` contra `MPI_Send/Recv`, reparto estático contra dinámico (*work stealing*), latencia de red, procesos por nodo y escalamiento débil.

<p align="center">
  <img src="reto3/graficas/g2_escalamiento.png" width="48%" alt="Escalamiento MPI" />
  <img src="caso2/grafica_tecnicas.png" width="48%" alt="Comparación de técnicas OpenMP" />
</p>

## Cómo ejecutar

Requisitos: `gcc`, OpenMP (incluido en gcc), Open MPI (`mpicc`, `mpirun`) para el reto 3 y Python 3 con `pandas` y `matplotlib` para los scripts de análisis.

```bash
# Caso 1 — matrices secuencial / hilos / procesos
cd caso1
gcc -O2 -Wall -Wextra -o matmul_secuencial matmul_secuencial.c
gcc -O2 -Wall -Wextra -pthread -o matmul_hilos matmul_hilos.c
gcc -O2 -Wall -Wextra -o matmul_procesos matmul_procesos.c
./script.sh                 # batería de pruebas -> resultados.csv

# Caso 2 — OpenMP + perfilado
cd ../caso2
./compilar.sh && ./benchmark.sh && python3 analizar_entrega2.py

# Reto 2 — Monte Carlo con OpenMP
cd ../reto2
./compilar.sh && ./benchmark_reto2.sh && python3 analizar_reto2.py

# Reto 3 — Monte Carlo con MPI (en el nodo maestro, con un archivo hosts)
cd ../reto3
./compilar_y_lanzar.sh      # compila, copia binarios a los workers y lanza la batería
python3 analizar_reto3.py   # genera tablas y gráficas
```

Los ejecutables no se versionan, así que se generan con los scripts de compilación.

## Qué muestra este repositorio

- Programación concurrente en C: hilos POSIX, procesos con memoria compartida, OpenMP y MPI.
- Montaje y uso de un **clúster MPI en la nube (AWS EC2)**: SSH sin contraseña entre nodos, distribución de binarios y archivo de hosts.
- Metodología de medición: repeticiones, media, desviación y coeficiente de variación, speedup, eficiencia y desbalance.
- Perfilado: `gprof`, `valgrind --tool=massif`, `cachegrind`.
- Automatización con Bash y análisis de datos con Python.

## Autores

- Juan Manuel Morales Santacruz
- Juan David Gañán (retos 2 y 3)
