/*
 * pi_mpi.c -- Estimacion de PI con Monte Carlo (Dartboard y Needles) paralelizada con MPI
 *             sobre un cluster de 4 nodos.  Los nucleos de calculo son los del Reto 2
 *             (pi_mc.c): version del libro con rand(), version optimizada con xoshiro256+
 *             por bloques y version SIMD con xorshift128 en 8 carriles.
 *
 * Uso:
 *   mpirun -np P ./pi_mpi -a <dart|needle> -v <variante> -n <N> [-s semilla] [-b bloque]
 *                         [-c bloques_por_pedido] [-t hilos_omp]
 *   ./pi_mpi -H     imprime el encabezado del CSV
 *
 * Variantes
 *   serial        version del libro (rand, sqrt/sin), 1 proceso
 *   serial_opt    xoshiro256+ por bloques, sin raiz ni trigonometria, sin ramas, 1 proceso
 *   mpi_rand      version del libro en cada proceso (rand con semilla por proceso) + MPI_Reduce
 *   mpi_reduce    serial_opt repartido por bloques contiguos + MPI_Reduce
 *   mpi_ciclico   igual, pero los bloques se reparten en forma ciclica (b = rank, rank+P, ...)
 *   mpi_sendrecv  igual que mpi_reduce, pero el total se junta con MPI_Send/MPI_Recv al proceso 0
 *   mpi_dinamico  maestro-trabajador: el proceso 0 solo reparte paquetes de -c bloques a pedido
 *   mpi_simd      nucleo SIMD del Reto 2 repartido por bloques contiguos + MPI_Reduce
 *   mpi_omp       hibrido: bloques contiguos por proceso y OpenMP (-t hilos) dentro de cada uno
 *   latencia      sin calculo: mide Reduce, Send/Recv, Allreduce y Barrier (-n = iteraciones)
 *
 * Las variantes por bloques siembran el generador con (semilla, indice de bloque): el numero
 * de aciertos es el mismo con cualquier numero de procesos, de hilos y de forma de reparto, y
 * coincide con serial_opt.  Eso permite verificar la paralelizacion de forma exacta.
 *
 * Salida del proceso 0 (una linea CSV):
 *   algoritmo,variante,n,procesos,hilos,tiempo_s,calc_max_s,calc_min_s,comm_s,pi_est,error_abs,
 *   hits,validos,paquete,calc_por_proceso
 *   tiempo_s   = desde la barrera inicial hasta tener el total en el proceso 0 (MPI_Wtime)
 *   calc_*     = tiempo de calculo local (maximo y minimo entre procesos)
 *   comm_s     = tiempo de la comunicacion final en el proceso 0 (Reduce o Send/Recv); incluye
 *                la espera al proceso mas lento
 *   paquete    = bloques por pedido en mpi_dinamico
 *   calc_por_proceso = tiempo de calculo de cada proceso, separado por ';' (en orden de rank;
 *                con --map-by node el rank r corre en el nodo r mod 4)
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <mpi.h>
#include <omp.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define LANES 8
#define TAIL_FLUJO 0x8000000000000000ULL
#define TAG_PEDIDO 1
#define TAG_PAQUETE 2

static long g_block = 65536;   /* dardos por bloque */

/* ---------------------------------------------------------------- generadores ---- */
static inline uint64_t splitmix64(uint64_t *s)
{
    uint64_t z = (*s += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

static inline uint64_t mezcla(uint64_t semilla, uint64_t flujo)
{
    uint64_t s = semilla;
    uint64_t a = splitmix64(&s);
    return a ^ (flujo * 0xD1342543DE82EF95ULL);
}

typedef struct { uint64_t s[4]; } xo_t;   /* xoshiro256+ (Blackman y Vigna) */

static inline uint64_t rotl64(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

static inline uint64_t xo_next(xo_t *g)
{
    uint64_t *s = g->s;
    uint64_t r = s[0] + s[3];
    uint64_t t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl64(s[3], 45);
    return r;
}

static inline double xo_u01(xo_t *g) { return (double)(xo_next(g) >> 11) * 0x1.0p-53; }

static inline void xo_seed(xo_t *g, uint64_t semilla, uint64_t flujo)
{
    uint64_t sm = mezcla(semilla, flujo);
    for (int i = 0; i < 4; i++) g->s[i] = splitmix64(&sm);
}

#define XS_STEP(l, out)                                              \
    do {                                                             \
        uint32_t t_ = xa[l] ^ (xa[l] << 11);                         \
        xa[l] = xb[l]; xb[l] = xc[l]; xc[l] = xd[l];                 \
        xd[l] = xd[l] ^ (xd[l] >> 19) ^ t_ ^ (t_ >> 8);              \
        out = xd[l];                                                 \
    } while (0)

#define U24(r) ((float)(int32_t)((r) >> 8) * 0x1.0p-24f)

static inline void xs_seed(uint32_t *xa, uint32_t *xb, uint32_t *xc, uint32_t *xd,
                           uint64_t semilla, uint64_t flujo)
{
    uint64_t sm = mezcla(semilla, flujo);
    for (int l = 0; l < LANES; l++) {
        uint64_t u = splitmix64(&sm), v = splitmix64(&sm);
        xa[l] = (uint32_t)u | 1u;
        xb[l] = (uint32_t)(u >> 32);
        xc[l] = (uint32_t)v;
        xd[l] = (uint32_t)(v >> 32);
    }
}

/* ------------------------------------------------- nucleos de un bloque (Reto 2) ---- */
/* Cada nucleo suma en h los aciertos y en v los lanzamientos validos del bloque b. */
typedef void (*nucleo_t)(uint64_t semilla, long b, long len, long *h, long *v);

static void dart_xo_bloque(uint64_t semilla, long b, long len, long *hh, long *vv)
{
    xo_t g;
    xo_seed(&g, semilla, (uint64_t)b);
    long h = 0;
    for (long j = 0; j < len; j++) {
        double x = xo_u01(&g), y = xo_u01(&g);
        h += (x * x + y * y <= 1.0);
    }
    *hh += h; *vv += len;
}

#define NEEDLE_RECHAZO(gen_u01, hh, vv)                                      \
    do {                                                                     \
        double u_ = gen_u01, w_ = gen_u01, y_ = gen_u01;                     \
        double r2_ = u_ * u_ + w_ * w_;                                      \
        int valida_ = (r2_ <= 1.0);                                          \
        vv += valida_;                                                       \
        hh += (valida_ & (y_ * y_ * r2_ <= w_ * w_));                        \
    } while (0)

static void needle_xo_bloque(uint64_t semilla, long b, long len, long *hh, long *vv)
{
    xo_t g;
    xo_seed(&g, semilla, (uint64_t)b);
    long h = 0, v = 0;
    for (long j = 0; j < len; j++) NEEDLE_RECHAZO(xo_u01(&g), h, v);
    *hh += h; *vv += v;
}

static void dart_simd_bloque(uint64_t semilla, long b, long len, long *hh, long *vv)
{
    uint32_t xa[LANES], xb[LANES], xc[LANES], xd[LANES];
    int32_t acc[LANES];
    xs_seed(xa, xb, xc, xd, semilla, (uint64_t)b);
    for (int l = 0; l < LANES; l++) acc[l] = 0;
    long grupos = len / LANES;
    for (long g = 0; g < grupos; g++) {
        #pragma omp simd
        for (int l = 0; l < LANES; l++) {
            uint32_t rx, ry;
            XS_STEP(l, rx);
            XS_STEP(l, ry);
            float x = U24(rx), y = U24(ry);
            acc[l] += (x * x + y * y <= 1.0f);
        }
    }
    long h = 0;
    for (int l = 0; l < LANES; l++) h += acc[l];
    long resto = len - grupos * LANES;
    if (resto) {
        xo_t gg;
        xo_seed(&gg, semilla, (uint64_t)b ^ TAIL_FLUJO);
        for (long j = 0; j < resto; j++) {
            double x = xo_u01(&gg), y = xo_u01(&gg);
            h += (x * x + y * y <= 1.0);
        }
    }
    *hh += h; *vv += len;
}

static void needle_simd_bloque(uint64_t semilla, long b, long len, long *hh, long *vv)
{
    uint32_t xa[LANES], xb[LANES], xc[LANES], xd[LANES];
    int32_t ah[LANES], av[LANES];
    xs_seed(xa, xb, xc, xd, semilla, (uint64_t)b);
    for (int l = 0; l < LANES; l++) { ah[l] = 0; av[l] = 0; }
    long grupos = len / LANES;
    for (long g = 0; g < grupos; g++) {
        #pragma omp simd
        for (int l = 0; l < LANES; l++) {
            uint32_t r1, r2_, r3;
            XS_STEP(l, r1); XS_STEP(l, r2_); XS_STEP(l, r3);
            float u = U24(r1), v = U24(r2_), y = U24(r3);
            float r2 = u * u + v * v;
            int valida = (r2 <= 1.0f);
            av[l] += valida;
            ah[l] += (valida & (y * y * r2 <= v * v));
        }
    }
    long h = 0, v = 0;
    for (int l = 0; l < LANES; l++) { h += ah[l]; v += av[l]; }
    long resto = len - grupos * LANES;
    if (resto) {
        xo_t gg;
        xo_seed(&gg, semilla, (uint64_t)b ^ TAIL_FLUJO);
        for (long j = 0; j < resto; j++) NEEDLE_RECHAZO(xo_u01(&gg), h, v);
    }
    *hh += h; *vv += v;
}

/* ---------------------------------------------------- version del libro (rand) ---- */
static void libro(int es_dart, long n, unsigned semilla, long *hh, long *vv)
{
    srand(semilla);
    long h = 0;
    if (es_dart) {
        for (long i = 0; i < n; i++) {
            double x = (double)rand() / RAND_MAX;
            double y = (double)rand() / RAND_MAX;
            if (sqrt(x * x + y * y) <= 1.0) h++;
        }
    } else {
        for (long i = 0; i < n; i++) {
            double th = ((double)rand() / RAND_MAX) * (M_PI / 2.0);   /* usa PI para estimar PI */
            double yy = (double)rand() / RAND_MAX;
            if (yy <= sin(th)) h++;
        }
    }
    *hh += h; *vv += n;
}

/* ------------------------------------------------------------- repartos ---- */
static inline long largo_bloque(long b, long nb, long n)
{
    return (b == nb - 1) ? n - b * g_block : g_block;
}

/* bloques contiguos [nb*r/P, nb*(r+1)/P) */
static void contiguo(nucleo_t f, uint64_t semilla, long n, int rank, int P, long *h, long *v)
{
    long nb = (n + g_block - 1) / g_block;
    long lo = nb * rank / P, hi = nb * (rank + 1) / P;
    for (long b = lo; b < hi; b++) f(semilla, b, largo_bloque(b, nb, n), h, v);
}

static void ciclico(nucleo_t f, uint64_t semilla, long n, int rank, int P, long *h, long *v)
{
    long nb = (n + g_block - 1) / g_block;
    for (long b = rank; b < nb; b += P) f(semilla, b, largo_bloque(b, nb, n), h, v);
}

/* hibrido: los bloques contiguos del proceso se reparten entre hilos OpenMP */
static void contiguo_omp(nucleo_t f, uint64_t semilla, long n, int rank, int P, long *h, long *v)
{
    long nb = (n + g_block - 1) / g_block;
    long lo = nb * rank / P, hi = nb * (rank + 1) / P, hh = 0, vv = 0;
    #pragma omp parallel for reduction(+:hh,vv) schedule(static)
    for (long b = lo; b < hi; b++) f(semilla, b, largo_bloque(b, nb, n), &hh, &vv);
    *h += hh; *v += vv;
}

/* maestro-trabajador: el proceso 0 no calcula, entrega paquetes de 'paquete' bloques */
static void dinamico(nucleo_t f, uint64_t semilla, long n, int rank, int P, long paquete,
                     long *h, long *v)
{
    long nb = (n + g_block - 1) / g_block;
    if (P == 1) { contiguo(f, semilla, n, 0, 1, h, v); return; }
    if (rank == 0) {
        long siguiente = 0;
        int activos = P - 1;
        while (activos > 0) {
            int dummy;
            MPI_Status st;
            MPI_Recv(&dummy, 1, MPI_INT, MPI_ANY_SOURCE, TAG_PEDIDO, MPI_COMM_WORLD, &st);
            long ini = (siguiente < nb) ? siguiente : -1;
            if (ini >= 0) siguiente += paquete; else activos--;
            MPI_Send(&ini, 1, MPI_LONG, st.MPI_SOURCE, TAG_PAQUETE, MPI_COMM_WORLD);
        }
    } else {
        for (;;) {
            int dummy = 0;
            long ini;
            MPI_Send(&dummy, 1, MPI_INT, 0, TAG_PEDIDO, MPI_COMM_WORLD);
            MPI_Recv(&ini, 1, MPI_LONG, 0, TAG_PAQUETE, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
            if (ini < 0) break;
            long fin = ini + paquete < nb ? ini + paquete : nb;
            for (long b = ini; b < fin; b++) f(semilla, b, largo_bloque(b, nb, n), h, v);
        }
    }
}

/* Microbenchmark de comunicacion: tiempo medio (en microsegundos) de juntar 2 enteros
 * de 64 bits en el proceso 0 con MPI_Reduce y con MPI_Send/MPI_Recv, de un MPI_Allreduce
 * y de un MPI_Barrier.  Cada operacion va precedida de una barrera para que todos lleguen a
 * la vez y el tiempo sea solo de la comunicacion, sin espera por desbalance. */
static void latencia(int rank, int P, long iters)
{
    long local[2] = {rank, 1}, tot[2];
    double s_red = 0, s_sr = 0, s_all = 0, s_bar = 0, a;
    for (long it = -10; it < iters; it++) {          /* 10 iteraciones de calentamiento */
        int cuenta = it >= 0;
        MPI_Barrier(MPI_COMM_WORLD);
        a = MPI_Wtime();
        MPI_Reduce(local, tot, 2, MPI_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
        if (cuenta) s_red += MPI_Wtime() - a;

        MPI_Barrier(MPI_COMM_WORLD);
        a = MPI_Wtime();
        if (rank == 0) {
            for (int r = 1; r < P; r++)
                MPI_Recv(tot, 2, MPI_LONG, MPI_ANY_SOURCE, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        } else {
            MPI_Send(local, 2, MPI_LONG, 0, 0, MPI_COMM_WORLD);
        }
        if (cuenta) s_sr += MPI_Wtime() - a;

        MPI_Barrier(MPI_COMM_WORLD);
        a = MPI_Wtime();
        MPI_Allreduce(local, tot, 2, MPI_LONG, MPI_SUM, MPI_COMM_WORLD);
        if (cuenta) s_all += MPI_Wtime() - a;

        a = MPI_Wtime();
        MPI_Barrier(MPI_COMM_WORLD);
        if (cuenta) s_bar += MPI_Wtime() - a;
    }
    if (rank == 0)
        printf("latencia,%d,%ld,%.2f,%.2f,%.2f,%.2f\n", P, iters, 1e6 * s_red / iters,
               1e6 * s_sr / iters, 1e6 * s_all / iters, 1e6 * s_bar / iters);
}

/* ------------------------------------------------------------------------ main ---- */
int main(int argc, char *argv[])
{
    int prov;
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &prov);
    int rank, P;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &P);

    const char *alg = "dart", *var = "mpi_reduce";
    long n = 100000000, paquete = 16;
    uint64_t semilla = 12345;
    int hilos = 1, opt;
    while ((opt = getopt(argc, argv, "a:v:n:s:b:c:t:H")) != -1) {
        switch (opt) {
        case 'a': alg = optarg; break;
        case 'v': var = optarg; break;
        case 'n': n = (long)atof(optarg); break;
        case 's': semilla = strtoull(optarg, NULL, 10); break;
        case 'b': g_block = (long)atof(optarg); break;
        case 'c': paquete = atol(optarg); break;
        case 't': hilos = atoi(optarg); break;
        case 'H':
            if (rank == 0)
                puts("algoritmo,variante,n,procesos,hilos,tiempo_s,calc_max_s,calc_min_s,comm_s,"
                     "pi_est,error_abs,hits,validos,paquete,calc_por_proceso");
            MPI_Finalize();
            return 0;
        default:
            if (rank == 0) fprintf(stderr, "Uso: mpirun -np P %s -a <dart|needle> -v <variante> -n <N>\n", argv[0]);
            MPI_Finalize();
            return 1;
        }
    }
    int es_dart = !strcmp(alg, "dart");
    if ((!es_dart && strcmp(alg, "needle")) || n <= 0 || g_block < LANES || paquete < 1) {
        if (rank == 0) fprintf(stderr, "parametros invalidos\n");
        MPI_Finalize();
        return 1;
    }
    g_block = (g_block / LANES) * LANES;
    if (!strcmp(var, "latencia")) {       /* salida: latencia,P,iters,reduce_us,sendrecv_us,allreduce_us,barrier_us */
        latencia(rank, P, n);
        MPI_Finalize();
        return 0;
    }
    int es_serial = !strcmp(var, "serial") || !strcmp(var, "serial_opt");
    if (es_serial && P != 1) {
        if (rank == 0) fprintf(stderr, "las variantes seriales se corren con -np 1\n");
        MPI_Finalize();
        return 1;
    }
    omp_set_num_threads(hilos);
    nucleo_t xo = es_dart ? dart_xo_bloque : needle_xo_bloque;
    nucleo_t simd = es_dart ? dart_simd_bloque : needle_simd_bloque;

    long h = 0, v = 0, tot[2] = {0, 0};
    MPI_Barrier(MPI_COMM_WORLD);
    double t0 = MPI_Wtime();

    if (!strcmp(var, "serial"))
        libro(es_dart, n, (unsigned)semilla, &h, &v);
    else if (!strcmp(var, "serial_opt") || !strcmp(var, "mpi_reduce") || !strcmp(var, "mpi_sendrecv"))
        contiguo(xo, semilla, n, rank, P, &h, &v);
    else if (!strcmp(var, "mpi_rand")) {
        long lo = n * rank / P, hi = n * (rank + 1) / P;
        libro(es_dart, hi - lo, (unsigned)semilla + 7919u * (unsigned)rank, &h, &v);
    }
    else if (!strcmp(var, "mpi_ciclico"))  ciclico(xo, semilla, n, rank, P, &h, &v);
    else if (!strcmp(var, "mpi_dinamico")) dinamico(xo, semilla, n, rank, P, paquete, &h, &v);
    else if (!strcmp(var, "mpi_simd"))     contiguo(simd, semilla, n, rank, P, &h, &v);
    else if (!strcmp(var, "mpi_omp"))      contiguo_omp(xo, semilla, n, rank, P, &h, &v);
    else {
        if (rank == 0) fprintf(stderr, "variante desconocida: %s\n", var);
        MPI_Finalize();
        return 1;
    }
    double t1 = MPI_Wtime();

    long local[2] = {h, v};
    if (!strcmp(var, "mpi_sendrecv")) {
        if (rank == 0) {
            tot[0] = h; tot[1] = v;
            for (int r = 1; r < P; r++) {
                long par[2];
                MPI_Recv(par, 2, MPI_LONG, MPI_ANY_SOURCE, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
                tot[0] += par[0]; tot[1] += par[1];
            }
        } else {
            MPI_Send(local, 2, MPI_LONG, 0, 0, MPI_COMM_WORLD);
        }
    } else {
        MPI_Reduce(local, tot, 2, MPI_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    }
    double t2 = MPI_Wtime();

    /* estadisticas de tiempo (fuera de la medicion) */
    double calc = t1 - t0, cmax, cmin;
    MPI_Reduce(&calc, &cmax, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&calc, &cmin, 1, MPI_DOUBLE, MPI_MIN, 0, MPI_COMM_WORLD);
    double *todos = rank == 0 ? malloc((size_t)P * sizeof(double)) : NULL;
    MPI_Gather(&calc, 1, MPI_DOUBLE, todos, 1, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    if (rank == 0) {
        double pi_est = es_dart ? 4.0 * (double)tot[0] / (double)n
                                : (tot[0] ? 2.0 * (double)tot[1] / (double)tot[0] : 0.0);
        int hilos_rep = !strcmp(var, "mpi_omp") ? hilos : 1;
        printf("%s,%s,%ld,%d,%d,%.6f,%.6f,%.6f,%.6f,%.9f,%.3e,%ld,%ld,%ld,", alg, var, n, P, hilos_rep,
               t2 - t0, cmax, cmin, t2 - t1, pi_est, fabs(pi_est - M_PI), tot[0], tot[1], paquete);
        for (int r = 0; r < P; r++) printf(r ? ";%.4f" : "%.4f", todos[r]);   /* calculo por proceso */
        printf("\n");
        free(todos);
    }
    MPI_Finalize();
    return 0;
}
