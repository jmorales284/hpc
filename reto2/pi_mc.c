/*
 * pi_mc.c -- Estimacion de PI con Monte Carlo: Dartboard y Needles (aguja de Buffon),
 *            version serial y versiones paralelas con OpenMP.
 *
 * Uso:
 *   ./pi_mc -a <dart|needle> -v <variante> -n <N> [-t hilos] [-s semilla] [-b bloque]
 *   ./pi_mc -H            imprime el encabezado del CSV
 *   ./pi_mc -l            lista las variantes
 *
 * Salida (una linea CSV):
 *   algoritmo,variante,n,hilos,tiempo_s,pi_est,error_abs,hits,validos,tiempo2_s
 *
 * Algoritmos
 *   Dartboard: se lanzan N dardos uniformes en el cuadrado unitario [0,1)^2; los que caen
 *              dentro del cuarto de circulo x^2+y^2<=1 son "hits".  PI ~ 4*hits/N.
 *   Needles:   agujas de largo l=1 sobre lineas separadas d=1.  P(cruce)=2l/(pi*d)=2/pi.
 *              PI ~ 2*validos/hits  (validos = agujas efectivamente lanzadas).
 *              El angulo se sortea de dos formas:
 *                - "libro":   theta = U*(pi/2), cruce si y<=sin(theta)  (usa PI para estimar PI)
 *                - "sin pi":  muestreo por rechazo de (u,v) en el cuarto de circulo, con
 *                             sin(theta)=v/sqrt(u^2+v^2); el cruce se decide sin raiz ni
 *                             trigonometria:  y^2 (u^2+v^2) <= v^2.
 *
 * Variantes (ambos algoritmos, salvo las mem_*, que son solo de Dartboard)
 *   serial              version del libro: rand() de libc, doble, sqrt/sin
 *   serial_opt          generador xoshiro256+, sin sqrt ni trigonometria, sin ramas
 *   omp_critical        version del libro + "#pragma omp critical" en cada acierto
 *   omp_atomic          version del libro + "#pragma omp atomic" en cada acierto
 *   omp_reduction_rand  version del libro + reduction (rand() compartido)
 *   omp_reduction_randr version del libro + reduction + rand_r con semilla por hilo
 *   omp_xo              serial_opt paralelizado por bloques con reduction (semilla por bloque)
 *   omp_sched           igual que omp_xo pero con schedule(runtime) (OMP_SCHEDULE)
 *   omp_simd            float + xorshift128 en 8 carriles + "omp simd" (por bloques)
 *   omp_fs              contadores por hilo contiguos (false sharing deliberado)
 *   omp_padded          contadores por hilo separados 128 bytes (sin false sharing)
 *   mem_aos             arreglo de estructuras {x,y} precalculado y luego contado
 *   mem_soa             dos arreglos x[] e y[] precalculados y luego contados
 *
 * Las variantes por bloques (serial_opt, omp_xo, omp_sched, omp_simd, mem_*) siembran el
 * generador con (semilla, indice de bloque): el resultado NO depende del numero de hilos
 * ni del schedule, lo que permite verificar la correccion de la paralelizacion.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <omp.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define LANES 8
#define STRIDE_FS 2     /* contadores adyacentes: comparten linea de cache            */
#define STRIDE_PAD 16   /* 16 long = 128 bytes: una linea (y su vecina del prefetch)  */

static long g_block = 65536;   /* dardos por bloque */

static double ahora(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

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

/* xorshift128 de Marsaglia, LANES generadores independientes (solo xor y desplazamientos:
 * se vectoriza con AVX2 sin multiplicaciones de 64 bits). */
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

/* ------------------------------------------------------------------ resultado ---- */
typedef struct { long hits; long validos; double t2; } res_t;

#define TAIL_FLUJO 0x8000000000000000ULL

/* =====================================================================
 *  DARTBOARD
 * ===================================================================== */
static res_t dart_serial(long n, uint64_t semilla)
{
    srand((unsigned)semilla);
    long hits = 0;
    for (long i = 0; i < n; i++) {
        double x = (double)rand() / RAND_MAX;
        double y = (double)rand() / RAND_MAX;
        if (sqrt(x * x + y * y) <= 1.0) hits++;
    }
    return (res_t){hits, n, 0};
}

static res_t dart_critical(long n, uint64_t semilla)
{
    srand((unsigned)semilla);
    long hits = 0;
    #pragma omp parallel for
    for (long i = 0; i < n; i++) {
        double x = (double)rand() / RAND_MAX;
        double y = (double)rand() / RAND_MAX;
        if (sqrt(x * x + y * y) <= 1.0) {
            #pragma omp critical
            hits++;
        }
    }
    return (res_t){hits, n, 0};
}

static res_t dart_atomic(long n, uint64_t semilla)
{
    srand((unsigned)semilla);
    long hits = 0;
    #pragma omp parallel for
    for (long i = 0; i < n; i++) {
        double x = (double)rand() / RAND_MAX;
        double y = (double)rand() / RAND_MAX;
        if (sqrt(x * x + y * y) <= 1.0) {
            #pragma omp atomic
            hits++;
        }
    }
    return (res_t){hits, n, 0};
}

static res_t dart_reduction_rand(long n, uint64_t semilla)
{
    srand((unsigned)semilla);
    long hits = 0;
    #pragma omp parallel for reduction(+:hits)
    for (long i = 0; i < n; i++) {
        double x = (double)rand() / RAND_MAX;
        double y = (double)rand() / RAND_MAX;
        if (sqrt(x * x + y * y) <= 1.0) hits++;
    }
    return (res_t){hits, n, 0};
}

static res_t dart_reduction_randr(long n, uint64_t semilla)
{
    long hits = 0;
    #pragma omp parallel reduction(+:hits)
    {
        unsigned int s = (unsigned)semilla + 7919u * (unsigned)omp_get_thread_num() + 1u;
        #pragma omp for
        for (long i = 0; i < n; i++) {
            double x = (double)rand_r(&s) / RAND_MAX;
            double y = (double)rand_r(&s) / RAND_MAX;
            if (sqrt(x * x + y * y) <= 1.0) hits++;
        }
    }
    return (res_t){hits, n, 0};
}

/* nucleo escalar optimizado de un bloque */
static inline long dart_xo_bloque(uint64_t semilla, long b, long len)
{
    xo_t g;
    xo_seed(&g, semilla, (uint64_t)b);
    long h = 0;
    for (long j = 0; j < len; j++) {
        double x = xo_u01(&g), y = xo_u01(&g);
        h += (x * x + y * y <= 1.0);
    }
    return h;
}

static res_t dart_serial_opt(long n, uint64_t semilla)
{
    long nb = (n + g_block - 1) / g_block, hits = 0;
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        hits += dart_xo_bloque(semilla, b, len);
    }
    return (res_t){hits, n, 0};
}

static res_t dart_xo(long n, uint64_t semilla)
{
    long nb = (n + g_block - 1) / g_block, hits = 0;
    #pragma omp parallel for reduction(+:hits) schedule(static)
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        hits += dart_xo_bloque(semilla, b, len);
    }
    return (res_t){hits, n, 0};
}

static res_t dart_sched(long n, uint64_t semilla)
{
    long nb = (n + g_block - 1) / g_block, hits = 0;
    #pragma omp parallel for reduction(+:hits) schedule(runtime)
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        hits += dart_xo_bloque(semilla, b, len);
    }
    return (res_t){hits, n, 0};
}

static inline long dart_simd_bloque(uint64_t semilla, long b, long len)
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
    return h;
}

static res_t dart_simd(long n, uint64_t semilla)
{
    long nb = (n + g_block - 1) / g_block, hits = 0;
    #pragma omp parallel for reduction(+:hits) schedule(static)
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        hits += dart_simd_bloque(semilla, b, len);
    }
    return (res_t){hits, n, 0};
}

static res_t dart_contadores(long n, uint64_t semilla, int hilos, int stride)
{
    volatile long *cnt = aligned_alloc(128, (size_t)hilos * STRIDE_PAD * sizeof(long) + 128);
    memset((void *)cnt, 0, (size_t)hilos * STRIDE_PAD * sizeof(long));
    #pragma omp parallel num_threads(hilos)
    {
        int t = omp_get_thread_num();
        long lo = n * t / hilos, hi = n * (t + 1) / hilos;
        xo_t g;
        xo_seed(&g, semilla, (uint64_t)t);
        volatile long *c = &cnt[(size_t)t * stride];
        for (long i = lo; i < hi; i++) {
            double x = xo_u01(&g), y = xo_u01(&g);
            if (x * x + y * y <= 1.0) (*c)++;
        }
    }
    long hits = 0;
    for (int t = 0; t < hilos; t++) hits += cnt[(size_t)t * stride];
    free((void *)cnt);
    return (res_t){hits, n, 0};
}

typedef struct { double x, y; } punto_t;

static res_t dart_mem_aos(long n, uint64_t semilla)
{
    punto_t *p = malloc((size_t)n * sizeof(punto_t));
    if (!p) { fprintf(stderr, "sin memoria\n"); exit(2); }
    long nb = (n + g_block - 1) / g_block, hits = 0;
    double t0 = ahora();
    #pragma omp parallel for schedule(static)
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        xo_t g; xo_seed(&g, semilla, (uint64_t)b);
        punto_t *q = p + b * g_block;
        for (long j = 0; j < len; j++) { q[j].x = xo_u01(&g); q[j].y = xo_u01(&g); }
    }
    double t1 = ahora();
    #pragma omp parallel for reduction(+:hits) schedule(static)
    for (long i = 0; i < n; i++) hits += (p[i].x * p[i].x + p[i].y * p[i].y <= 1.0);
    double t2 = ahora();
    (void)t0;
    free(p);
    return (res_t){hits, n, t2 - t1};
}

static res_t dart_mem_soa(long n, uint64_t semilla)
{
    double *x = malloc((size_t)n * sizeof(double));
    double *y = malloc((size_t)n * sizeof(double));
    if (!x || !y) { fprintf(stderr, "sin memoria\n"); exit(2); }
    long nb = (n + g_block - 1) / g_block, hits = 0;
    #pragma omp parallel for schedule(static)
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        xo_t g; xo_seed(&g, semilla, (uint64_t)b);
        double *qx = x + b * g_block, *qy = y + b * g_block;
        for (long j = 0; j < len; j++) { qx[j] = xo_u01(&g); qy[j] = xo_u01(&g); }
    }
    double t1 = ahora();
    #pragma omp parallel for reduction(+:hits) schedule(static)
    for (long i = 0; i < n; i++) hits += (x[i] * x[i] + y[i] * y[i] <= 1.0);
    double t2 = ahora();
    free(x); free(y);
    return (res_t){hits, n, t2 - t1};
}

/* =====================================================================
 *  NEEDLES
 * ===================================================================== */
/* version del libro: usa PI para sortear el angulo (PI para estimar PI) */
#define NEEDLE_LIBRO()                                                       \
    double th = ((double)rand() / RAND_MAX) * (M_PI / 2.0);                  \
    double yy = (double)rand() / RAND_MAX;                                   \
    int cruce = (yy <= sin(th))

static res_t needle_serial(long n, uint64_t semilla)
{
    srand((unsigned)semilla);
    long hits = 0;
    for (long i = 0; i < n; i++) { NEEDLE_LIBRO(); if (cruce) hits++; }
    return (res_t){hits, n, 0};
}

static res_t needle_critical(long n, uint64_t semilla)
{
    srand((unsigned)semilla);
    long hits = 0;
    #pragma omp parallel for
    for (long i = 0; i < n; i++) {
        NEEDLE_LIBRO();
        if (cruce) {
            #pragma omp critical
            hits++;
        }
    }
    return (res_t){hits, n, 0};
}

static res_t needle_atomic(long n, uint64_t semilla)
{
    srand((unsigned)semilla);
    long hits = 0;
    #pragma omp parallel for
    for (long i = 0; i < n; i++) {
        NEEDLE_LIBRO();
        if (cruce) {
            #pragma omp atomic
            hits++;
        }
    }
    return (res_t){hits, n, 0};
}

static res_t needle_reduction_rand(long n, uint64_t semilla)
{
    srand((unsigned)semilla);
    long hits = 0;
    #pragma omp parallel for reduction(+:hits)
    for (long i = 0; i < n; i++) { NEEDLE_LIBRO(); if (cruce) hits++; }
    return (res_t){hits, n, 0};
}

static res_t needle_reduction_randr(long n, uint64_t semilla)
{
    long hits = 0;
    #pragma omp parallel reduction(+:hits)
    {
        unsigned int s = (unsigned)semilla + 7919u * (unsigned)omp_get_thread_num() + 1u;
        #pragma omp for
        for (long i = 0; i < n; i++) {
            double th = ((double)rand_r(&s) / RAND_MAX) * (M_PI / 2.0);
            double yy = (double)rand_r(&s) / RAND_MAX;
            if (yy <= sin(th)) hits++;
        }
    }
    return (res_t){hits, n, 0};
}

/* una aguja sin PI: rechazo en el cuarto de circulo, decision sin raiz ni trigonometria */
#define NEEDLE_RECHAZO(gen_u01, hh, vv)                                      \
    do {                                                                     \
        double u_ = gen_u01, w_ = gen_u01, y_ = gen_u01;                     \
        double r2_ = u_ * u_ + w_ * w_;                                      \
        int valida_ = (r2_ <= 1.0);                                          \
        vv += valida_;                                                       \
        hh += (valida_ & (y_ * y_ * r2_ <= w_ * w_));                        \
    } while (0)

static inline void needle_xo_bloque(uint64_t semilla, long b, long len, long *hh, long *vv)
{
    xo_t g;
    xo_seed(&g, semilla, (uint64_t)b);
    long h = 0, v = 0;
    for (long j = 0; j < len; j++) NEEDLE_RECHAZO(xo_u01(&g), h, v);
    *hh += h; *vv += v;
}

static res_t needle_serial_opt(long n, uint64_t semilla)
{
    long nb = (n + g_block - 1) / g_block, h = 0, v = 0;
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        needle_xo_bloque(semilla, b, len, &h, &v);
    }
    return (res_t){h, v, 0};
}

static res_t needle_xo(long n, uint64_t semilla)
{
    long nb = (n + g_block - 1) / g_block, h = 0, v = 0;
    #pragma omp parallel for reduction(+:h,v) schedule(static)
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        needle_xo_bloque(semilla, b, len, &h, &v);
    }
    return (res_t){h, v, 0};
}

static res_t needle_sched(long n, uint64_t semilla)
{
    long nb = (n + g_block - 1) / g_block, h = 0, v = 0;
    #pragma omp parallel for reduction(+:h,v) schedule(runtime)
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        needle_xo_bloque(semilla, b, len, &h, &v);
    }
    return (res_t){h, v, 0};
}

static inline void needle_simd_bloque(uint64_t semilla, long b, long len, long *hh, long *vv)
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

static res_t needle_simd(long n, uint64_t semilla)
{
    long nb = (n + g_block - 1) / g_block, h = 0, v = 0;
    #pragma omp parallel for reduction(+:h,v) schedule(static)
    for (long b = 0; b < nb; b++) {
        long len = (b == nb - 1) ? n - b * g_block : g_block;
        needle_simd_bloque(semilla, b, len, &h, &v);
    }
    return (res_t){h, v, 0};
}

static res_t needle_contadores(long n, uint64_t semilla, int hilos, int stride)
{
    volatile long *cnt = aligned_alloc(128, (size_t)hilos * STRIDE_PAD * sizeof(long) + 128);
    memset((void *)cnt, 0, (size_t)hilos * STRIDE_PAD * sizeof(long));
    #pragma omp parallel num_threads(hilos)
    {
        int t = omp_get_thread_num();
        long lo = n * t / hilos, hi = n * (t + 1) / hilos;
        xo_t g;
        xo_seed(&g, semilla, (uint64_t)t);
        volatile long *c = &cnt[(size_t)t * stride];   /* c[0]=hits, c[1]=validos */
        for (long i = lo; i < hi; i++) {
            double u = xo_u01(&g), v = xo_u01(&g), y = xo_u01(&g);
            double r2 = u * u + v * v;
            if (r2 <= 1.0) {
                c[1]++;
                if (y * y * r2 <= v * v) c[0]++;
            }
        }
    }
    long h = 0, v = 0;
    for (int t = 0; t < hilos; t++) { h += cnt[(size_t)t * stride]; v += cnt[(size_t)t * stride + 1]; }
    free((void *)cnt);
    return (res_t){h, v, 0};
}

/* ------------------------------------------------------------------------ main ---- */
static const char *VARIANTES[] = {
    "serial", "serial_opt", "omp_critical", "omp_atomic", "omp_reduction_rand",
    "omp_reduction_randr", "omp_xo", "omp_sched", "omp_simd", "omp_fs", "omp_padded",
    "mem_aos", "mem_soa", NULL
};

int main(int argc, char *argv[])
{
    const char *alg = "dart", *var = "serial";
    long n = 10000000;
    int hilos = 1;
    uint64_t semilla = 12345;
    int opt;

    while ((opt = getopt(argc, argv, "a:v:n:t:s:b:Hl")) != -1) {
        switch (opt) {
        case 'a': alg = optarg; break;
        case 'v': var = optarg; break;
        case 'n': n = (long)atof(optarg); break;
        case 't': hilos = atoi(optarg); break;
        case 's': semilla = strtoull(optarg, NULL, 10); break;
        case 'b': g_block = (long)atof(optarg); break;
        case 'H':
            puts("algoritmo,variante,n,hilos,tiempo_s,pi_est,error_abs,hits,validos,tiempo2_s");
            return 0;
        case 'l':
            for (int i = 0; VARIANTES[i]; i++) puts(VARIANTES[i]);
            return 0;
        default:
            fprintf(stderr, "Uso: %s -a <dart|needle> -v <variante> -n <N> [-t hilos] [-s semilla] [-b bloque]\n", argv[0]);
            return 1;
        }
    }
    if (n <= 0 || hilos <= 0 || g_block < LANES) { fprintf(stderr, "parametros invalidos\n"); return 1; }
    g_block = (g_block / LANES) * LANES;

    int es_dart = !strcmp(alg, "dart");
    if (!es_dart && strcmp(alg, "needle")) { fprintf(stderr, "algoritmo desconocido: %s\n", alg); return 1; }

    omp_set_num_threads(hilos);
    int serial = !strcmp(var, "serial") || !strcmp(var, "serial_opt");
    int usados = serial ? 1 : hilos;

    res_t r = {0, 0, 0};
    double t0 = ahora();
    if (!strcmp(var, "serial"))                   r = es_dart ? dart_serial(n, semilla)           : needle_serial(n, semilla);
    else if (!strcmp(var, "serial_opt"))          r = es_dart ? dart_serial_opt(n, semilla)       : needle_serial_opt(n, semilla);
    else if (!strcmp(var, "omp_critical"))        r = es_dart ? dart_critical(n, semilla)         : needle_critical(n, semilla);
    else if (!strcmp(var, "omp_atomic"))          r = es_dart ? dart_atomic(n, semilla)           : needle_atomic(n, semilla);
    else if (!strcmp(var, "omp_reduction_rand"))  r = es_dart ? dart_reduction_rand(n, semilla)   : needle_reduction_rand(n, semilla);
    else if (!strcmp(var, "omp_reduction_randr")) r = es_dart ? dart_reduction_randr(n, semilla)  : needle_reduction_randr(n, semilla);
    else if (!strcmp(var, "omp_xo"))              r = es_dart ? dart_xo(n, semilla)               : needle_xo(n, semilla);
    else if (!strcmp(var, "omp_sched"))           r = es_dart ? dart_sched(n, semilla)            : needle_sched(n, semilla);
    else if (!strcmp(var, "omp_simd"))            r = es_dart ? dart_simd(n, semilla)             : needle_simd(n, semilla);
    else if (!strcmp(var, "omp_fs"))              r = es_dart ? dart_contadores(n, semilla, hilos, STRIDE_FS)  : needle_contadores(n, semilla, hilos, STRIDE_FS);
    else if (!strcmp(var, "omp_padded"))          r = es_dart ? dart_contadores(n, semilla, hilos, STRIDE_PAD) : needle_contadores(n, semilla, hilos, STRIDE_PAD);
    else if (!strcmp(var, "mem_aos") && es_dart)  r = dart_mem_aos(n, semilla);
    else if (!strcmp(var, "mem_soa") && es_dart)  r = dart_mem_soa(n, semilla);
    else { fprintf(stderr, "variante desconocida o no aplicable: %s (%s)\n", var, alg); return 1; }
    double t = ahora() - t0;

    double pi_est;
    if (es_dart) pi_est = 4.0 * (double)r.hits / (double)n;
    else         pi_est = r.hits ? 2.0 * (double)r.validos / (double)r.hits : 0.0;

    printf("%s,%s,%ld,%d,%.6f,%.9f,%.3e,%ld,%ld,%.6f\n", alg, var, n, usados, t, pi_est,
           fabs(pi_est - M_PI), r.hits, r.validos, r.t2);
    return 0;
}
