/* B5 分支限界测试：与全排列暴力基线逐组对拍 + n=8 性能 + 精确 ≤ 2-opt ≤ 最近邻。 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "tsp_exact.h"

#ifdef _WIN32
#include <windows.h>
#endif

/* 高精度计时（微秒）：Windows 下 clock() 只有毫秒级/偶发 1ms 跳变，不适合小规模 TSP 计时 */
static double now_us(void)
{
#ifdef _WIN32
    LARGE_INTEGER freq, cnt;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return 1e6 * (double)cnt.QuadPart / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec / 1e3;
#endif
}

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
} while (0)

static double tour_len(const double *mat, int n, const int *ord)
{
    double s = 0.0;
    for (int i = 0; i < n; ++i) {
        s += mat[(size_t)ord[i] * n + ord[(i + 1) % n]];
    }
    return s;
}

/* 测试专用：全排列基线（等价于 A 的 tsp_perm.c，起点固定 0，枚举 1..n-1） */
static double brute_tsp(const double *mat, int n, int *best_order)
{
    int perm[8];
    for (int i = 0; i < n; ++i) {
        perm[i] = i;
    }
    if (n == 1) {
        if (best_order != NULL) {
            best_order[0] = 0;
        }
        return 0.0;
    }

    double best = INFINITY;
    int bestp[8] = {0};
    int more = 1;
    while (more) {
        double s = tour_len(mat, n, perm);
        if (s < best) {
            best = s;
            memcpy(bestp, perm, (size_t)n * sizeof(int));
        }
        int k = n - 2;
        while (k >= 1 && perm[k] >= perm[k + 1]) {
            --k;
        }
        if (k < 1) {
            more = 0;
        } else {
            int j = n - 1;
            while (perm[j] <= perm[k]) {
                --j;
            }
            int t = perm[k];
            perm[k] = perm[j];
            perm[j] = t;
            for (int l = k + 1, r = n - 1; l < r; ++l, --r) {
                t = perm[l];
                perm[l] = perm[r];
                perm[r] = t;
            }
            more = 1;
        }
    }
    if (best_order != NULL) {
        memcpy(best_order, bestp, (size_t)n * sizeof(int));
    }
    return best;
}

static int is_valid_tour(const int *ord, int n)
{
    if (ord[0] != 0) {
        return 0;
    }
    int seen[8] = {0};
    for (int i = 0; i < n; ++i) {
        if (ord[i] < 0 || ord[i] >= n || seen[ord[i]]) {
            return 0;
        }
        seen[ord[i]] = 1;
    }
    return 1;
}

static unsigned int g_seed = 20270102u;
static double rnd01(void)
{
    g_seed = g_seed * 1103515245u + 12345u;
    return (double)((g_seed >> 8) & 0xFFFFFFu) / (double)0x1000000u;
}

static void make_random_matrix(double *mat, int n, int symmetric, int euclid)
{
    if (euclid) {
        double px[8], py[8];
        for (int i = 0; i < n; ++i) {
            px[i] = rnd01() * 100.0;
            py[i] = rnd01() * 100.0;
        }
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < n; ++j) {
                if (i == j) {
                    mat[i * n + j] = 0.0;
                } else {
                    double dx = px[i] - px[j];
                    double dy = py[i] - py[j];
                    mat[i * n + j] = sqrt(dx * dx + dy * dy);
                }
            }
        }
        return;
    }
    for (int i = 0; i < n; ++i) {
        mat[i * n + i] = 0.0;
        for (int j = i + 1; j < n; ++j) {
            double w = 1.0 + floor(rnd01() * 100.0);
            mat[i * n + j] = w;
            mat[j * n + i] = symmetric ? w : (1.0 + floor(rnd01() * 100.0));
        }
    }
}

static double nn_tour(const double *mat, int n, int *order)
{
    int vis[8] = {0};
    order[0] = 0;
    vis[0] = 1;
    int cur = 0;
    for (int step = 1; step < n; ++step) {
        int bv = -1;
        double bw = INFINITY;
        for (int v = 1; v < n; ++v) {
            if (!vis[v] && mat[cur * n + v] < bw) {
                bw = mat[cur * n + v];
                bv = v;
            }
        }
        order[step] = bv;
        vis[bv] = 1;
        cur = bv;
    }
    return tour_len(mat, n, order);
}

static void two_opt(const double *mat, int n, int *order)
{
    int improved = 1;
    while (improved) {
        improved = 0;
        for (int i = 1; i < n - 1; ++i) {
            for (int j = i + 1; j < n; ++j) {
                int a = order[i - 1];
                int b = order[i];
                int c = order[j];
                int d = order[(j + 1) % n];
                double delta = (mat[a * n + c] + mat[b * n + d]) -
                               (mat[a * n + b] + mat[c * n + d]);
                if (delta < -1e-12) {
                    for (int l = i, r = j; l < r; ++l, --r) {
                        int t = order[l];
                        order[l] = order[r];
                        order[r] = t;
                    }
                    improved = 1;
                }
            }
        }
    }
}

static int test_basic_and_edges(void)
{
    /* n>8 / 非法参数直接拒绝 */
    CHECK(tsp_branch_bound(NULL, 9, NULL, NULL, NULL) < 0, "NULL mat rejected");
    double big[9 * 9];
    for (int i = 0; i < 81; ++i) {
        big[i] = (i % 10 == 0) ? 0.0 : 1.0;
    }
    int ord[9];
    double len = -1;
    long nodes = -1;
    CHECK(tsp_branch_bound(big, 9, ord, &len, &nodes) < 0, "n=9 rejected");
    CHECK(tsp_branch_bound(big, 0, ord, &len, &nodes) < 0, "n=0 rejected");
    CHECK(tsp_branch_bound(big, -3, ord, &len, &nodes) < 0, "n<0 rejected");
    CHECK(tsp_branch_bound(NULL, 4, ord, &len, &nodes) < 0, "NULL mat n=4 rejected");

    double bad[4] = {0, 1, 1, -5};
    CHECK(tsp_branch_bound(bad, 2, ord, &len, &nodes) < 0, "negative edge rejected");

    /* n=1 */
    double m1[1] = {0.0};
    CHECK(tsp_branch_bound(m1, 1, ord, &len, &nodes) == 0, "n=1 ok");
    CHECK(ord[0] == 0 && len == 0.0, "n=1 tour");

    /* n=2 往返 */
    double m2[4] = {0, 3.5, 4.5, 0};
    CHECK(tsp_branch_bound(m2, 2, ord, &len, &nodes) == 0, "n=2 ok");
    CHECK(ord[0] == 0 && ord[1] == 1 && fabs(len - 8.0) < 1e-12, "n=2 tour 0->1->0");

    /* 4 点单位正方形，最优回路长 4 */
    double m4[16] = {
        0, 1, 2, 1,
        1, 0, 1, 2,
        2, 1, 0, 1,
        1, 2, 1, 0
    };
    CHECK(tsp_branch_bound(m4, 4, ord, &len, &nodes) == 0, "square ok");
    CHECK(is_valid_tour(ord, 4), "square tour valid");
    CHECK(fabs(len - 4.0) < 1e-12, "square optimal length 4");
    CHECK(nodes > 0, "nodes counted");
    double verify = tour_len(m4, 4, ord);
    CHECK(fabs(verify - len) < 1e-12, "returned order realizes out_len");

    /* order/out 指针可空，不崩 */
    CHECK(tsp_branch_bound(m4, 4, NULL, NULL, NULL) == 0, "optional outputs NULL");
    return 0;
}

static int test_random_vs_bruteforce(void)
{
    for (int n = 5; n <= 7; ++n) {
        for (int tc = 0; tc < 40; ++tc) {
            double mat[64];
            /* 一半对称一半非对称（有向图最短路矩阵可能不对称） */
            make_random_matrix(mat, n, tc % 2 == 0, 0);

            int ref_ord[8];
            double ref_len = brute_tsp(mat, n, ref_ord);

            int ord[8];
            double len = -1;
            long nodes = 0;
            int rc = tsp_branch_bound(mat, n, ord, &len, &nodes);
            CHECK(rc == 0, "random bb returns 0");
            CHECK(is_valid_tour(ord, n), "random tour valid");
            CHECK(fabs(len - ref_len) < 1e-9, "exact == full permutation");
            CHECK(fabs(tour_len(mat, n, ord) - len) < 1e-9, "order len consistent");
            CHECK(nodes > 0, "nodes positive");
        }
    }
    return 0;
}

static int test_exact_le_2opt_le_nn(void)
{
    int cases = 0;
    for (int tc = 0; tc < 20; ++tc) {
        int n = 8;
        double mat[64];
        make_random_matrix(mat, n, 1, 1);

        int nn_ord[8], opt_ord[8], ex_ord[8];
        double nn_len = nn_tour(mat, n, nn_ord);
        memcpy(opt_ord, nn_ord, sizeof(opt_ord));
        two_opt(mat, n, opt_ord);
        double opt_len = tour_len(mat, n, opt_ord);

        double ex_len = -1;
        long nodes = 0;
        double t0 = now_us();
        CHECK(tsp_branch_bound(mat, n, ex_ord, &ex_len, &nodes) == 0, "n=8 returns 0");
        double t1 = now_us();
        double ms = (t1 - t0) / 1000.0;
        CHECK(is_valid_tour(ex_ord, n), "n=8 order valid");
        CHECK(ex_len <= opt_len + 1e-9, "exact <= 2-opt");
        CHECK(opt_len <= nn_len + 1e-9, "2-opt <= nearest neighbor");
        CHECK(ms < 2000.0, "n=8 single solve < 2s");
        cases++;
    }
    printf("[tsp] %d random n=8 cases: exact <= 2-opt <= NN and each < 2s\n", cases);
    return 0;
}

static int test_growth_and_timing(void)
{
    printf("[tsp] node expansion & timing (20 random asymmetric matrices each n):\n");
    for (int n = 4; n <= 8; ++n) {
        long sum_nodes = 0;
        long max_nodes = 0;
        double sum_us = 0.0;
        double max_us = 0.0;
        for (int tc = 0; tc < 20; ++tc) {
            double mat[64];
            make_random_matrix(mat, n, 0, 0);
            int ord[8];
            double len = 0;
            long nodes = 0;
            double t0 = now_us();
            CHECK(tsp_branch_bound(mat, n, ord, &len, &nodes) == 0, "growth solve");
            double t1 = now_us();
            double us = t1 - t0;
            /* 与全排列校验值一致，防止“剪枝剪错” */
            if (n <= 7) {
                double ref = brute_tsp(mat, n, NULL);
                CHECK(fabs(len - ref) < 1e-9, "growth matches brute");
            }
            sum_nodes += nodes;
            if (nodes > max_nodes) max_nodes = nodes;
            sum_us += us;
            if (us > max_us) max_us = us;
        }
        printf("  n=%d: avg_nodes=%.1f max_nodes=%ld avg_time=%.2f us max_time=%.2f us\n",
               n, (double)sum_nodes / 20.0, max_nodes, sum_us / 20.0, max_us);
        CHECK(max_nodes > 0, "nodes recorded");
        CHECK(max_nodes < 5000000L, "nodes well under guard");
    }
    return 0;
}

/* B5/B6 对比表数据：全排列基线 / 分支限界精确解 / 最近邻+2-opt 三方对照 */
static int test_three_way_table(void)
{
    const int cases = 30;
    printf("[tsp] three-way comparison (symmetric Euclidean, %d random instances each n):\n", cases);
    printf("  n | brute_us | bb_us  | bb_nodes | nn_us  | nn_gap%% | 2opt_us | 2opt_gap%%\n");
    for (int n = 5; n <= 8; ++n) {
        double brute_us = 0.0, bb_us = 0.0, nn_us = 0.0, opt_us = 0.0;
        double nodes_sum = 0.0;
        double gap_nn = 0.0, gap_opt = 0.0;
        for (int tc = 0; tc < cases; ++tc) {
            double mat[64];
            make_random_matrix(mat, n, 1, 1);

            int ord[8];
            double t0 = now_us();
            double blen = brute_tsp(mat, n, NULL);
            double t1 = now_us();
            brute_us += t1 - t0;

            double bb_len = 0.0;
            long nodes = 0;
            t0 = now_us();
            CHECK(tsp_branch_bound(mat, n, ord, &bb_len, &nodes) == 0, "bb in table");
            t1 = now_us();
            bb_us += t1 - t0;
            CHECK(fabs(bb_len - blen) < 1e-9, "bb equals brute in table");
            nodes_sum += (double)nodes;

            int nn_ord[8];
            t0 = now_us();
            double nn_len = nn_tour(mat, n, nn_ord);
            t1 = now_us();
            nn_us += t1 - t0;

            int opt_ord[8];
            memcpy(opt_ord, nn_ord, sizeof(opt_ord));
            t0 = now_us();
            two_opt(mat, n, opt_ord);
            t1 = now_us();
            opt_us += t1 - t0;
            double opt_len = tour_len(mat, n, opt_ord);
            CHECK(bb_len <= opt_len + 1e-9 && opt_len <= nn_len + 1e-9, "table ordering holds");

            gap_nn += (nn_len - blen) / (blen > 0 ? blen : 1.0) * 100.0;
            gap_opt += (opt_len - blen) / (blen > 0 ? blen : 1.0) * 100.0;
        }
        printf("  %d | %8.2f | %6.2f | %8.1f | %6.2f | %7.2f | %7.2f | %9.2f\n",
               n, brute_us / cases, bb_us / cases, nodes_sum / cases,
               nn_us / cases, gap_nn / cases, opt_us / cases,
               gap_opt / cases);
    }
    return 0;
}

int main(void)
{
    int (*tests[])(void) = {
        test_basic_and_edges,
        test_random_vs_bruteforce,
        test_exact_le_2opt_le_nn,
        test_growth_and_timing,
        test_three_way_table
    };
    const char *names[] = {
        "B5 basic & boundaries",
        "B5 n=5/6/7 vs full permutation",
        "B5 exact <= 2-opt <= NN (20 x n=8)",
        "B5 node growth & timing",
        "B6 three-way TSP table"
    };
    for (int i = 0; i < 5; ++i) {
        if (tests[i]() != 0) {
            printf("[test_tsp_exact] FAILED at: %s\n", names[i]);
            return 1;
        }
        printf("[test_tsp_exact] PASS: %s\n", names[i]);
    }
    printf("[test_tsp_exact] all B5 cases passed.\n");
    return 0;
}
