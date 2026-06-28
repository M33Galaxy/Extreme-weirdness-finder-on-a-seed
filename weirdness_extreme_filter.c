#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "noise.h"
#include "rng.h"

#ifdef _OPENMP
#include <omp.h>
#endif

#define DPN_DOMAIN_SCALE (337.0 / 331.0)
#define WORLD_LIMIT 30000000

#define STEP1_MIN (-65536)
#define STEP1_MAX 65536
#define STEP1_STRIDE 128
#define STEP1_THRESH 0.2

#define STEP2_RADIUS 128
#define STEP2_STRIDE 64
#define STEP2_THRESH 0.48

#define STEP3_RADIUS 64
#define STEP3_STRIDE 16
#define STEP3_THRESH 0.58
#define STEP3_DEDUP_DIST 192

#define PERIOD_STRIDE 131072
#define PERIOD_RADIUS 21626880
#define PERIOD_THRESH_0B 0.91
#define PERIOD_THRESH_1B 1.11

#define STEP6_RADIUS 128
#define STEP6_STRIDE 64
#define STEP6_THRESH 1.67

#define STEP7_RADIUS 40
#define STEP7_STRIDE 4
#define STEP7_THRESH 1.8

#define MAX_POINTS 524288
#define MAX_A_EXTREMES 16384
#define MAX_FINAL 131072
#define MIRROR_THRESH 13384832
#define MIRROR_OFFSET 43384832
#define STEP1_NX ((STEP1_MAX - STEP1_MIN) / STEP1_STRIDE)
#define STEP1_NZ STEP1_NX
#define DEFAULT_THREADS 8

typedef struct {
    DoublePerlinNoise weirdness;
    PerlinNoise oct[32];
    int used;
    Xoroshiro xr;
    int inited;
} WeirdnessContext;

typedef struct {
    int bx;
    int bz;
    int positive;
    double a01;
    double a012;
} AExtreme;

typedef struct {
    int bx;
    int bz;
    double weirdness;
} FinalPoint;

static double now_seconds(void)
{
#ifdef _OPENMP
    return omp_get_wtime();
#else
    return (double)clock() / (double)CLOCKS_PER_SEC;
#endif
}

static uint64_t parse_u64(const char *s, int *ok)
{
    char *end = NULL;
    uint64_t v = strtoull(s, &end, 10);
    *ok = (s && end && *end == '\0');
    return v;
}

static int init_dpn(
    DoublePerlinNoise *dpn,
    Xoroshiro xr,
    uint64_t md5_lo,
    uint64_t md5_hi,
    PerlinNoise *oct,
    int *used,
    int first_octave,
    const double *amps,
    int len)
{
    Xoroshiro x = {xr.lo ^ md5_lo, xr.hi ^ md5_hi};
    int n = xDoublePerlinInit(dpn, &x, oct + *used, amps, first_octave, len, -1);
    if (n <= 0) return 0;
    *used += n;
    if (*used > 32) return 0;
    return 1;
}

static void reset_weirdness_context(WeirdnessContext *ctx, uint64_t seed)
{
    Xoroshiro s;
    memset(ctx, 0, sizeof(*ctx));
    xSetSeed(&s, seed);
    ctx->xr.lo = xNextLong(&s);
    ctx->xr.hi = xNextLong(&s);
}

static int ensure_weirdness(WeirdnessContext *ctx)
{
    const double amp_weird[6] = {1.0, 2.0, 1.0, 0.0, 0.0, 0.0};
    if (ctx->inited) return 1;
    if (!init_dpn(&ctx->weirdness, ctx->xr, 0xefc8ef4d36102b34ULL, 0x1beeeb324a0f24eaULL,
            ctx->oct, &ctx->used, -7, amp_weird, 6)) {
        return 0;
    }
    ctx->inited = 1;
    return 1;
}

static inline void block_to_sample(int bx, int bz, double *x, double *z, double *bxs, double *bzs)
{
    *x = bx * 0.25;
    *z = bz * 0.25;
    *bxs = (*x) * DPN_DOMAIN_SCALE;
    *bzs = (*z) * DPN_DOMAIN_SCALE;
}

static double sample_octave_a_idx(WeirdnessContext *ctx, int idx, int bx, int bz)
{
    const OctaveNoise *oct = &ctx->weirdness.octA;
    const PerlinNoise *p;
    double x, z, bxs, bzs, lf, ax, az;
    if (idx < 0 || idx >= oct->octcnt) return 0.0;
    block_to_sample(bx, bz, &x, &z, &bxs, &bzs);
    p = oct->octaves + idx;
    lf = p->lacunarity;
    ax = maintainPrecision(x * lf);
    az = maintainPrecision(z * lf);
    return p->amplitude * samplePerlin(p, ax, 0.0, az, 0.0, 0.0);
}

static double sample_octave_b_idx(WeirdnessContext *ctx, int idx, int bx, int bz)
{
    const OctaveNoise *oct = &ctx->weirdness.octB;
    const PerlinNoise *p;
    double x, z, bxs, bzs, lf, ax, az;
    if (idx < 0 || idx >= oct->octcnt) return 0.0;
    block_to_sample(bx, bz, &x, &z, &bxs, &bzs);
    p = oct->octaves + idx;
    lf = p->lacunarity;
    ax = maintainPrecision(bxs * lf);
    az = maintainPrecision(bzs * lf);
    return p->amplitude * samplePerlin(p, ax, 0.0, az, 0.0, 0.0);
}

static double sample_full_weirdness(WeirdnessContext *ctx, int bx, int bz)
{
    const DoublePerlinNoise *w = &ctx->weirdness;
    double x, z, bxs, bzs;
    double sum = 0.0;
    int i;
    block_to_sample(bx, bz, &x, &z, &bxs, &bzs);
    for (i = 0; i < w->octA.octcnt; ++i) {
        const PerlinNoise *p = w->octA.octaves + i;
        double lf = p->lacunarity;
        sum += p->amplitude * samplePerlin(p,
            maintainPrecision(x * lf), 0.0, maintainPrecision(z * lf), 0.0, 0.0);
    }
    for (i = 0; i < w->octB.octcnt; ++i) {
        const PerlinNoise *p = w->octB.octaves + i;
        double lf = p->lacunarity;
        sum += p->amplitude * samplePerlin(p,
            maintainPrecision(bxs * lf), 0.0, maintainPrecision(bzs * lf), 0.0, 0.0);
    }
    return sum * w->amplitude;
}

static int passes_signed_threshold(double sum, double threshold, int positive)
{
    return positive ? (sum > threshold) : (sum < -threshold);
}

static double signed_score(double sum, int positive)
{
    return positive ? sum : -sum;
}

static int coord_seen(const int *xs, const int *zs, int n, int bx, int bz)
{
    int i;
    for (i = 0; i < n; ++i) {
        if (xs[i] == bx && zs[i] == bz) return 1;
    }
    return 0;
}

static int dist_within(int ax, int az, int bx, int bz, int limit)
{
    int dx = ax - bx;
    int dz = az - bz;
    if (dx < 0) dx = -dx;
    if (dz < 0) dz = -dz;
    return dx <= limit && dz <= limit;
}

static int cmp_aextreme_desc(const void *a, const void *b)
{
    const AExtreme *ea = (const AExtreme *)a;
    const AExtreme *eb = (const AExtreme *)b;
    double aa = fabs(ea->a012);
    double ab = fabs(eb->a012);
    if (aa > ab) return -1;
    if (aa < ab) return 1;
    return 0;
}

static int run_step1_scan(
    const WeirdnessContext *ctx,
    int *seed_xs, int *seed_zs, int *seed_pos,
    uint64_t *step1_pass)
{
    uint8_t *hits;
    int ix, iz, seed_n = 0;

    hits = (uint8_t *)calloc((size_t)STEP1_NX * STEP1_NZ, 1);
    if (!hits) return 0;

#ifdef _OPENMP
#pragma omp parallel for collapse(2) schedule(static)
#endif
    for (ix = 0; ix < STEP1_NX; ++ix) {
        for (iz = 0; iz < STEP1_NZ; ++iz) {
            int bx = STEP1_MIN + ix * STEP1_STRIDE;
            int bz = STEP1_MIN + iz * STEP1_STRIDE;
            double o0 = sample_octave_a_idx((WeirdnessContext *)ctx, 0, bx, bz);
            if (o0 > STEP1_THRESH) {
                hits[(size_t)ix * STEP1_NZ + (size_t)iz] = 1;
            } else if (o0 < -STEP1_THRESH) {
                hits[(size_t)ix * STEP1_NZ + (size_t)iz] = 2;
            }
        }
    }

    *step1_pass = 0;
    for (ix = 0; ix < STEP1_NX; ++ix) {
        for (iz = 0; iz < STEP1_NZ; ++iz) {
            uint8_t h = hits[(size_t)ix * STEP1_NZ + (size_t)iz];
            if (!h) continue;
            (*step1_pass)++;
            if (seed_n < MAX_POINTS) {
                seed_xs[seed_n] = STEP1_MIN + ix * STEP1_STRIDE;
                seed_zs[seed_n] = STEP1_MIN + iz * STEP1_STRIDE;
                seed_pos[seed_n] = (h == 1) ? 1 : 0;
                seed_n++;
            }
        }
    }
    free(hits);
    return seed_n;
}

static int refine_a_extremes(
    WeirdnessContext *ctx,
    const int *seed_xs, const int *seed_zs, const int *seed_pos, int seed_n,
    AExtreme *out, int out_cap,
    uint64_t *step2_pass, uint64_t *step3_pass)
{
    int n = 0;
    int i;
    int seen_x[MAX_A_EXTREMES];
    int seen_z[MAX_A_EXTREMES];
    int seen_n = 0;
    AExtreme scratch[MAX_A_EXTREMES];
    int scratch_n = 0;

    *step2_pass = 0;
    *step3_pass = 0;

    for (i = 0; i < seed_n; ++i) {
        int cx = seed_xs[i];
        int cz = seed_zs[i];
        int positive = seed_pos[i];
        int rx, rz;
        int best_x = cx;
        int best_z = cz;
        double best_score = -1e300;
        double o0, o1, o2;
        double a01 = 0.0, a012 = 0.0;

        for (rx = cx - STEP2_RADIUS; rx <= cx + STEP2_RADIUS; rx += STEP2_STRIDE) {
            for (rz = cz - STEP2_RADIUS; rz <= cz + STEP2_RADIUS; rz += STEP2_STRIDE) {
                double s01;
                double score;
                o0 = sample_octave_a_idx(ctx, 0, rx, rz);
                o1 = sample_octave_a_idx(ctx, 1, rx, rz);
                s01 = o0 + o1;
                score = signed_score(s01, positive);
                if (score > best_score) {
                    best_score = score;
                    best_x = rx;
                    best_z = rz;
                    a01 = s01;
                }
            }
        }
        if (!passes_signed_threshold(a01, STEP2_THRESH, positive)) {
            continue;
        }
        (*step2_pass)++;

        if (coord_seen(seen_x, seen_z, seen_n, best_x, best_z)) {
            continue;
        }

        best_score = -1e300;
        for (rx = best_x - STEP3_RADIUS; rx <= best_x + STEP3_RADIUS; rx += STEP3_STRIDE) {
            for (rz = best_z - STEP3_RADIUS; rz <= best_z + STEP3_RADIUS; rz += STEP3_STRIDE) {
                double s012;
                double score;
                o0 = sample_octave_a_idx(ctx, 0, rx, rz);
                o1 = sample_octave_a_idx(ctx, 1, rx, rz);
                o2 = sample_octave_a_idx(ctx, 2, rx, rz);
                s012 = o0 + o1 + o2;
                score = signed_score(s012, positive);
                if (score > best_score) {
                    best_score = score;
                    best_x = rx;
                    best_z = rz;
                    a012 = s012;
                }
            }
        }
        if (!passes_signed_threshold(a012, STEP3_THRESH, positive)) {
            continue;
        }
        (*step3_pass)++;

        if (coord_seen(seen_x, seen_z, seen_n, best_x, best_z)) {
            continue;
        }
        if (scratch_n >= MAX_A_EXTREMES) {
            continue;
        }
        scratch[scratch_n].bx = best_x;
        scratch[scratch_n].bz = best_z;
        scratch[scratch_n].positive = positive;
        scratch[scratch_n].a01 = a01;
        scratch[scratch_n].a012 = a012;
        scratch_n++;
        seen_x[seen_n] = best_x;
        seen_z[seen_n] = best_z;
        seen_n++;
    }

    qsort(scratch, (size_t)scratch_n, sizeof(AExtreme), cmp_aextreme_desc);
    for (i = 0; i < scratch_n; ++i) {
        int j;
        int dominated = 0;
        for (j = 0; j < n; ++j) {
            if (dist_within(scratch[i].bx, scratch[i].bz, out[j].bx, out[j].bz, STEP3_DEDUP_DIST)) {
                dominated = 1;
                break;
            }
        }
        if (dominated) continue;
        if (n >= out_cap) break;
        out[n++] = scratch[i];
    }
    return n;
}

static int process_one_periodic_cell(
    WeirdnessContext *ctx,
    const AExtreme *extreme,
    int px, int pz,
    FinalPoint *out_hit,
    uint64_t *step4_pass, uint64_t *step5_pass,
    uint64_t *step6_pass, uint64_t *step7_pass)
{
    double o0b, o1b;
    double sum0b, sum1b;
    int rx, rz;
    int best_x, best_z;
    double best_abs, best_w, w;
    int positive = extreme->positive;
    double a012;

    if (px < -WORLD_LIMIT || px > WORLD_LIMIT) return 0;
    if (pz < -WORLD_LIMIT || pz > WORLD_LIMIT) return 0;

    if (px == extreme->bx && pz == extreme->bz) {
        a012 = extreme->a012;
    } else {
        double o0 = sample_octave_a_idx(ctx, 0, px, pz);
        double o1 = sample_octave_a_idx(ctx, 1, px, pz);
        double o2 = sample_octave_a_idx(ctx, 2, px, pz);
        a012 = o0 + o1 + o2;
    }

    o0b = sample_octave_b_idx(ctx, 0, px, pz);
    sum0b = o0b + a012;
    if (!passes_signed_threshold(sum0b, PERIOD_THRESH_0B, positive)) {
        return 0;
    }
    (*step4_pass)++;

    o1b = sample_octave_b_idx(ctx, 1, px, pz);
    sum1b = o0b + o1b + a012;
    if (!passes_signed_threshold(sum1b, PERIOD_THRESH_1B, positive)) {
        return 0;
    }
    (*step5_pass)++;

    best_x = px;
    best_z = pz;
    best_abs = -1.0;
    best_w = 0.0;
    for (rx = px - STEP6_RADIUS; rx <= px + STEP6_RADIUS; rx += STEP6_STRIDE) {
        for (rz = pz - STEP6_RADIUS; rz <= pz + STEP6_RADIUS; rz += STEP6_STRIDE) {
            w = sample_full_weirdness(ctx, rx, rz);
            if (fabs(w) > best_abs) {
                best_abs = fabs(w);
                best_w = w;
                best_x = rx;
                best_z = rz;
            }
        }
    }
    if (best_abs < STEP6_THRESH) {
        return 0;
    }
    (*step6_pass)++;

    best_abs = -1.0;
    for (rx = best_x - STEP7_RADIUS; rx <= best_x + STEP7_RADIUS; rx += STEP7_STRIDE) {
        for (rz = best_z - STEP7_RADIUS; rz <= best_z + STEP7_RADIUS; rz += STEP7_STRIDE) {
            w = sample_full_weirdness(ctx, rx, rz);
            if (fabs(w) > best_abs) {
                best_abs = fabs(w);
                best_w = w;
                best_x = rx;
                best_z = rz;
            }
        }
    }
    if (best_abs < STEP7_THRESH) {
        return 0;
    }
    (*step7_pass)++;

    out_hit->bx = best_x;
    out_hit->bz = best_z;
    out_hit->weirdness = best_w;
    return 1;
}

typedef struct {
    FinalPoint *pts;
    int count;
    uint64_t step4;
    uint64_t step5;
    uint64_t step6;
    uint64_t step7;
} ExtremePeriodicResult;

static void process_one_extreme_periodic(
    WeirdnessContext *ctx,
    const AExtreme *extreme,
    FinalPoint *local_out, int local_cap,
    int *local_n,
    uint64_t *step4_pass, uint64_t *step5_pass,
    uint64_t *step6_pass, uint64_t *step7_pass)
{
    const int period_kmax = PERIOD_RADIUS / PERIOD_STRIDE;
    int kx, kz;

    *local_n = 0;
    *step4_pass = 0;
    *step5_pass = 0;
    *step6_pass = 0;
    *step7_pass = 0;

    for (kx = -period_kmax; kx <= period_kmax; ++kx) {
        for (kz = -period_kmax; kz <= period_kmax; ++kz) {
            int px = extreme->bx + kx * PERIOD_STRIDE;
            int pz = extreme->bz + kz * PERIOD_STRIDE;
            FinalPoint hit;
            if (process_one_periodic_cell(ctx, extreme, px, pz, &hit,
                    step4_pass, step5_pass, step6_pass, step7_pass)) {
                if (*local_n < local_cap) {
                    local_out[*local_n] = hit;
                    (*local_n)++;
                }
            }
        }
    }
}

static int periodic_and_refine(
    WeirdnessContext *ctx,
    const AExtreme *extremes, int extreme_n,
    FinalPoint *out, int out_cap,
    uint64_t *step4_pass, uint64_t *step5_pass,
    uint64_t *step6_pass, uint64_t *step7_pass)
{
    int n = 0;
    int ei, j;
    ExtremePeriodicResult *results = NULL;

    *step4_pass = 0;
    *step5_pass = 0;
    *step6_pass = 0;
    *step7_pass = 0;

    if (extreme_n <= 0) return 0;

    results = (ExtremePeriodicResult *)calloc((size_t)extreme_n, sizeof(*results));
    if (!results) return 0;

#ifdef _OPENMP
#pragma omp parallel for schedule(dynamic, 1)
    for (ei = 0; ei < extreme_n; ++ei) {
        results[ei].pts = (FinalPoint *)malloc((size_t)MAX_FINAL * sizeof(FinalPoint));
        if (!results[ei].pts) {
            results[ei].count = 0;
            results[ei].step4 = 0;
            results[ei].step5 = 0;
            results[ei].step6 = 0;
            results[ei].step7 = 0;
            continue;
        }
        process_one_extreme_periodic(ctx, &extremes[ei], results[ei].pts, MAX_FINAL,
            &results[ei].count, &results[ei].step4, &results[ei].step5,
            &results[ei].step6, &results[ei].step7);
    }
#else
    for (ei = 0; ei < extreme_n; ++ei) {
        results[ei].pts = (FinalPoint *)malloc((size_t)MAX_FINAL * sizeof(FinalPoint));
        if (!results[ei].pts) {
            results[ei].count = 0;
            results[ei].step4 = 0;
            results[ei].step5 = 0;
            results[ei].step6 = 0;
            results[ei].step7 = 0;
            continue;
        }
        process_one_extreme_periodic(ctx, &extremes[ei], results[ei].pts, MAX_FINAL,
            &results[ei].count, &results[ei].step4, &results[ei].step5,
            &results[ei].step6, &results[ei].step7);
    }
#endif

    for (ei = 0; ei < extreme_n; ++ei) {
        *step4_pass += results[ei].step4;
        *step5_pass += results[ei].step5;
        *step6_pass += results[ei].step6;
        *step7_pass += results[ei].step7;
        for (j = 0; j < results[ei].count; ++j) {
            if (n >= out_cap) {
                goto periodic_done;
            }
            out[n++] = results[ei].pts[j];
        }
        free(results[ei].pts);
        results[ei].pts = NULL;
    }
periodic_done:
    for (; ei < extreme_n; ++ei) {
        free(results[ei].pts);
    }
    free(results);
    return n;
}

static int mirror_coord(int v)
{
    if (v < 0) return v + MIRROR_OFFSET;
    if (v > 0) return v - MIRROR_OFFSET;
    return v;
}

static void output_final_coord(FILE *out, int64_t seed, int bx, int bz, double w)
{
    int abs_x = bx < 0 ? -bx : bx;
    int abs_z = bz < 0 ? -bz : bz;
    int x_hi = abs_x > MIRROR_THRESH;
    int z_hi = abs_z > MIRROR_THRESH;
    int mx = mirror_coord(bx);
    int mz = mirror_coord(bz);

    fprintf(out, "%" PRId64 " %d %d %.9f\n", seed, bx, bz, w);
    printf("%" PRId64 " %d %d %.9f\n", seed, bx, bz, w);

    if (x_hi) {
        fprintf(out, "%" PRId64 " %d %d %.9f\n", seed, mx, bz, w);
        printf("%" PRId64 " %d %d %.9f\n", seed, mx, bz, w);
    }
    if (z_hi) {
        fprintf(out, "%" PRId64 " %d %d %.9f\n", seed, bx, mz, w);
        printf("%" PRId64 " %d %d %.9f\n", seed, bx, mz, w);
    }
    if (x_hi && z_hi) {
        fprintf(out, "%" PRId64 " %d %d %.9f\n", seed, mx, mz, w);
        printf("%" PRId64 " %d %d %.9f\n", seed, mx, mz, w);
    }
}

int main(int argc, char **argv)
{
    uint64_t seed = 0;
    int ok = 0;
    int threads = DEFAULT_THREADS;
    WeirdnessContext ctx;
    int *seed_xs = NULL;
    int *seed_zs = NULL;
    int *seed_pos = NULL;
    int seed_n = 0;
    AExtreme *a_extremes = NULL;
    FinalPoint *final_pts = NULL;
    int a_n = 0;
    int final_n = 0;
    uint64_t step1_pass = 0;
    uint64_t step2_pass = 0;
    uint64_t step3_pass = 0;
    uint64_t step4_pass = 0;
    uint64_t step5_pass = 0;
    uint64_t step6_pass = 0;
    uint64_t step7_pass = 0;
    double t0 = now_seconds();
    FILE *out = NULL;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            seed = parse_u64(argv[++i], &ok);
            if (!ok) {
                fprintf(stderr, "Invalid --seed value\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--threads") == 0 && i + 1 < argc) {
            threads = atoi(argv[++i]);
            if (threads <= 0) {
                fprintf(stderr, "Invalid --threads value\n");
                return 1;
            }
        } else {
            fprintf(stderr, "Usage: %s --seed <seed> [--threads N]\n", argv[0]);
            return 1;
        }
    }
    if (!ok) {
        fprintf(stderr, "Usage: %s --seed <seed> [--threads N]\n", argv[0]);
        return 1;
    }

#ifdef _OPENMP
    omp_set_num_threads(threads);
#else
    threads = 1;
#endif

    seed_xs = (int *)malloc((size_t)MAX_POINTS * sizeof(int));
    seed_zs = (int *)malloc((size_t)MAX_POINTS * sizeof(int));
    seed_pos = (int *)malloc((size_t)MAX_POINTS * sizeof(int));
    a_extremes = (AExtreme *)malloc((size_t)MAX_A_EXTREMES * sizeof(AExtreme));
    final_pts = (FinalPoint *)malloc((size_t)MAX_FINAL * sizeof(FinalPoint));
    if (!seed_xs || !seed_zs || !seed_pos || !a_extremes || !final_pts) {
        fprintf(stderr, "Out of memory\n");
        free(seed_xs);
        free(seed_zs);
        free(seed_pos);
        free(a_extremes);
        free(final_pts);
        return 1;
    }

    reset_weirdness_context(&ctx, seed);
    if (!ensure_weirdness(&ctx)) {
        fprintf(stderr, "Failed to init weirdness noise for seed %" PRIu64 "\n", seed);
        free(seed_xs);
        free(seed_zs);
        free(seed_pos);
        free(a_extremes);
        free(final_pts);
        return 1;
    }

    printf("seed=%" PRIu64 " threads=%d weirdness A octaves=%d B octaves=%d amplitude=%.6f\n",
        seed, threads, ctx.weirdness.octA.octcnt, ctx.weirdness.octB.octcnt, ctx.weirdness.amplitude);
    fflush(stdout);

    seed_n = run_step1_scan(&ctx, seed_xs, seed_zs, seed_pos, &step1_pass);
    printf("step1: pass=%" PRIu64 "\n", step1_pass);
    fflush(stdout);

    a_n = refine_a_extremes(&ctx, seed_xs, seed_zs, seed_pos, seed_n, a_extremes, MAX_A_EXTREMES,
        &step2_pass, &step3_pass);
    printf("step2: pass=%" PRIu64 "\n", step2_pass);
    printf("step3: pass=%" PRIu64 " a_extremes=%d\n", step3_pass, a_n);
    fflush(stdout);

    final_n = periodic_and_refine(&ctx, a_extremes, a_n, final_pts, MAX_FINAL,
        &step4_pass, &step5_pass, &step6_pass, &step7_pass);
    printf("step4: pass=%" PRIu64 "\n", step4_pass);
    printf("step5: pass=%" PRIu64 "\n", step5_pass);
    printf("step6: pass=%" PRIu64 "\n", step6_pass);
    printf("step7: pass=%" PRIu64 " final=%d\n", step7_pass, final_n);
    fflush(stdout);

    out = fopen("weirdness_extreme_result.txt", "w");
    if (!out) {
        fprintf(stderr, "Failed to open weirdness_extreme_result.txt\n");
        free(seed_xs);
        free(seed_zs);
        free(seed_pos);
        free(a_extremes);
        free(final_pts);
        return 1;
    }
    fprintf(out, "# seed=%" PRId64 " final_count=%d\n", (int64_t)seed, final_n);
    for (i = 0; i < final_n; ++i) {
        output_final_coord(out, (int64_t)seed, final_pts[i].bx, final_pts[i].bz, final_pts[i].weirdness);
    }
    fclose(out);

    printf("Done. elapsed=%.1fs output=weirdness_extreme_result.txt\n", now_seconds() - t0);

    free(seed_xs);
    free(seed_zs);
    free(seed_pos);
    free(a_extremes);
    free(final_pts);
    return 0;
}