/* B4 Top-K 测试：与 qsort 全排序对拍 + 动态增量更新 + 耗时对比。 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "topk.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
} while (0)

/* 测试专用：降序 score、同分 id 升序（与 topk 约定一致） */
static int cmp_rank_desc(const void *pa, const void *pb)
{
    const RankItem *a = (const RankItem *)pa;
    const RankItem *b = (const RankItem *)pb;
    if (a->score > b->score) return -1;
    if (a->score < b->score) return 1;
    if (a->id < b->id) return -1;
    if (a->id > b->id) return 1;
    return 0;
}

/* 用 qsort 全排序得到前 k 名（仅测试参考） */
static int ref_topk(const double *score, const int *ids, int n, int k, RankItem *out)
{
    if (n <= 0 || k <= 0) {
        return 0;
    }
    RankItem *all = (RankItem *)malloc((size_t)n * sizeof(RankItem));
    if (all == NULL) {
        return -1;
    }
    for (int i = 0; i < n; ++i) {
        all[i].id = ids ? ids[i] : i;
        all[i].score = score[i];
    }
    qsort(all, (size_t)n, sizeof(RankItem), cmp_rank_desc);
    int cnt = (k < n) ? k : n;
    for (int i = 0; i < cnt; ++i) {
        out[i] = all[i];
    }
    free(all);
    return cnt;
}

static int same_items(const RankItem *a, const RankItem *b, int n)
{
    for (int i = 0; i < n; ++i) {
        if (a[i].id != b[i].id || a[i].score != b[i].score) {
            return 0;
        }
    }
    return 1;
}

static int test_basic(void)
{
    double score[5] = {1, 5, 3, 4, 2};
    int ids[5] = {0, 1, 2, 3, 4};
    RankItem out[3];
    CHECK(topk_select(score, ids, 5, 3, out) == 3, "k=3 count");
    CHECK(out[0].id == 1 && out[1].id == 3 && out[2].id == 2, "k=3 desc order");
    CHECK(out[0].score == 5 && out[1].score == 4 && out[2].score == 3, "k=3 scores");

    /* 边界：k<=0 / k>n / n<=0 */
    CHECK(topk_select(score, ids, 5, 0, out) == 0, "k=0 -> 0");
    CHECK(topk_select(score, ids, 5, -3, out) == 0, "k<0 -> 0");
    CHECK(topk_select(score, ids, 0, 3, out) == 0, "n=0 -> 0");
    RankItem all[8];
    CHECK(topk_select(score, ids, 5, 99, all) == 5, "k>n -> n");
    CHECK(all[0].id == 1 && all[4].id == 0, "k>n still sorted");

    /* 同分按 id 小者优先 */
    double tie[4] = {2.5, 2.5, 2.5, 9.0};
    int tids[4] = {30, 10, 20, 99};
    CHECK(topk_select(tie, tids, 4, 3, out) == 3, "tie k=3");
    CHECK(out[0].id == 99, "tie best");
    CHECK(out[1].id == 10 && out[2].id == 20, "tie by smaller id");

    /* 全同分：取 id 最小的 3 个，升序排列 */
    double flat[5] = {7, 7, 7, 7, 7};
    int fids[5] = {5, 1, 4, 2, 3};
    CHECK(topk_select(flat, fids, 5, 3, out) == 3, "flat k=3");
    CHECK(out[0].id == 1 && out[1].id == 2 && out[2].id == 3, "flat smallest ids");

    /* 负数与小数 */
    double neg[5] = {-1.5, -0.5, -3.0, 0.0, -2.0};
    int nids[5] = {1, 2, 3, 4, 5};
    CHECK(topk_select(neg, nids, 5, 2, out) == 2, "neg k=2");
    CHECK(out[0].id == 4 && out[1].id == 2, "neg order");

    /* ids == NULL 时以原始下标作为 id */
    CHECK(topk_select(score, NULL, 5, 1, out) == 1 && out[0].id == 1, "ids NULL uses index");
    return 0;
}

static int test_random_vs_qsort(void)
{
    enum { N = 10000 };
    double *score = (double *)malloc((size_t)N * sizeof(double));
    int *ids = (int *)malloc((size_t)N * sizeof(int));
    RankItem *got = (RankItem *)malloc((size_t)N * sizeof(RankItem));
    RankItem *ref = (RankItem *)malloc((size_t)N * sizeof(RankItem));
    if (score == NULL || ids == NULL || got == NULL || ref == NULL) {
        free(score); free(ids); free(got); free(ref);
        return 1;
    }

    unsigned int seed = 20260102u;
    for (int i = 0; i < N; ++i) {
        seed = seed * 1103515245u + 12345u;
        /* 故意制造大量同分（100 个分数档） */
        score[i] = (double)((seed >> 16) % 1000u) / 10.0;
        ids[i] = (i * 7919) % N;   /* 打乱 id 顺序 */
    }

    int ks[] = {1, 10, 100, 500};
    for (int t = 0; t < 4; ++t) {
        int k = ks[t];
        int ng = topk_select(score, ids, N, k, got);
        int nr = ref_topk(score, ids, N, k, ref);
        CHECK(ng == nr && ng == k, "random count");
        CHECK(same_items(got, ref, nr), "random topk == qsort topk");
    }

    /* 同分很多时稳定按 id 升序 */
    for (int i = 0; i < N; ++i) {
        score[i] = 5.0;
    }
    int ng = topk_select(score, ids, N, 10, got);
    int nr = ref_topk(score, ids, N, 10, ref);
    CHECK(ng == nr && same_items(got, ref, nr), "all equal scores vs qsort");

    free(score); free(ids); free(got); free(ref);
    return 0;
}

static int test_incremental(void)
{
    /* 先用 10 条填满容量 10 的堆，再连续 500 次动态更新 */
    enum { K = 10, UPDATES = 500, TOTAL = 10 + UPDATES };
    RankItem *heap = (RankItem *)malloc((size_t)K * sizeof(RankItem));
    RankItem *allseen = (RankItem *)malloc((size_t)TOTAL * sizeof(RankItem));
    RankItem *ref = (RankItem *)malloc((size_t)TOTAL * sizeof(RankItem));
    RankItem *sorted = (RankItem *)malloc((size_t)K * sizeof(RankItem));
    if (heap == NULL || allseen == NULL || ref == NULL || sorted == NULL) {
        free(heap); free(allseen); free(ref); free(sorted);
        return 1;
    }
    int filled = 0;

    unsigned int seed = 777u;
    int seen = 0;
    for (int i = 0; i < K; ++i) {
        seed = seed * 1103515245u + 12345u;
        double sc = (double)((seed >> 16) % 100u);
        int r = topk_update(heap, K, &filled, i, sc);
        CHECK(r == 1, "fill phase always changes heap");
        allseen[seen].id = i;
        allseen[seen].score = sc;
        ++seen;
    }
    CHECK(filled == K, "filled == k");

    /* 未满/已满期间：比堆顶差的分数必须返回 0 且不改堆 */
    {
        RankItem snap[K];
        memcpy(snap, heap, sizeof(snap));
        RankItem root = heap[0];
        /* 构造一个确定不优于堆顶的项：score 比根小 */
        double worst = root.score - 1.0;
        int ch = topk_update(heap, K, &filled, 999999, worst);
        CHECK(ch == 0, "worse than root returns 0");
        CHECK(memcmp(snap, heap, sizeof(snap)) == 0, "worse leaves heap untouched");
    }

    for (int u = 0; u < UPDATES; ++u) {
        seed = seed * 1103515245u + 12345u;
        double sc = (double)((seed >> 16) % 200u);
        /* 一半时间给更好的分数，保证堆确实反复发生替换 */
        if ((u & 1) == 0) {
            sc += 100.0;
        }
        int id = 1000 + u;
        int ch = topk_update(heap, K, &filled, id, sc);
        allseen[seen].id = id;
        allseen[seen].score = sc;
        ++seen;
        CHECK(filled == K, "filled stays k");
        CHECK(ch == 0 || ch == 1, "update return flag");

        if ((u % 50) == 49) {
            /* 每 50 步：把堆内容排好与全量 qsort 前 K 对照 */
            memcpy(sorted, heap, (size_t)K * sizeof(RankItem));
            qsort(sorted, (size_t)K, sizeof(RankItem), cmp_rank_desc);
            /* 构造 score/ids 视图 */
            double *sc_arr = (double *)malloc((size_t)seen * sizeof(double));
            int *id_arr = (int *)malloc((size_t)seen * sizeof(int));
            for (int j = 0; j < seen; ++j) {
                sc_arr[j] = allseen[j].score;
                id_arr[j] = allseen[j].id;
            }
            int nr = ref_topk(sc_arr, id_arr, seen, K, ref);
            CHECK(nr == K && same_items(sorted, ref, K), "incremental equals qsort topk");
            free(sc_arr);
            free(id_arr);
        }
    }

    /* 动态数据：heap 已满后加入更大的 score 一定替换堆顶 */
    RankItem before = heap[0];
    int ch = topk_update(heap, K, &filled, 424242, before.score + 10000.0);
    CHECK(ch == 1, "better replaces root");
    /* 直接验证同分比较规则：构造一个与堆顶同分且 id 更小的项 */
    {
        RankItem h2[1];
        int f2 = 0;
        CHECK(topk_update(h2, 1, &f2, 5, 3.0) == 1 && f2 == 1, "single fill");
        CHECK(topk_update(h2, 1, &f2, 7, 3.0) == 0, "same score larger id rejected");
        CHECK(topk_update(h2, 1, &f2, 4, 3.0) == 1 && h2[0].id == 4, "same score smaller id accepted");
        CHECK(topk_update(h2, 1, &f2, 4, 2.0) == 0, "lower score rejected");
        CHECK(topk_update(h2, 1, &f2, 4, 4.0) == 1 && h2[0].score == 4.0, "higher score accepted");
    }

    /* 非法参数安全 */
    CHECK(topk_update(NULL, K, &filled, 1, 1.0) == 0, "null heap");
    CHECK(topk_update(heap, 0, &filled, 1, 1.0) == 0, "k=0 update");

    free(heap); free(allseen); free(ref); free(sorted);
    return 0;
}

static int test_timing(void)
{
    int ns[] = {10000, 100000};
    for (int t = 0; t < 2; ++t) {
        int n = ns[t];
        int k = 10;
        double *score = (double *)malloc((size_t)n * sizeof(double));
        int *ids = (int *)malloc((size_t)n * sizeof(int));
        RankItem *out = (RankItem *)malloc((size_t)k * sizeof(RankItem));
        RankItem *all = (RankItem *)malloc((size_t)n * sizeof(RankItem));
        if (score == NULL || ids == NULL || out == NULL || all == NULL) {
            free(score); free(ids); free(out); free(all);
            return 1;
        }
        unsigned int seed = 42u + (unsigned)n;
        for (int i = 0; i < n; ++i) {
            seed = seed * 1103515245u + 12345u;
            score[i] = (double)((seed >> 8) & 0xFFFFFFu) / 1000.0;
            ids[i] = i;
        }

        int reps_topk = (n <= 10000) ? 300 : 30;
        int reps_sort = (n <= 10000) ? 100 : 10;

        clock_t a = clock();
        volatile int sink = 0;
        for (int r = 0; r < reps_topk; ++r) {
            sink += topk_select(score, ids, n, k, out);
        }
        clock_t b = clock();

        clock_t c = clock();
        for (int r = 0; r < reps_sort; ++r) {
            for (int i = 0; i < n; ++i) {
                all[i].id = ids[i];
                all[i].score = score[i];
            }
            qsort(all, (size_t)n, sizeof(RankItem), cmp_rank_desc);
        }
        clock_t d = clock();
        (void)sink;

        double ms_topk = 1000.0 * (double)(b - a) / CLOCKS_PER_SEC;
        double ms_sort = 1000.0 * (double)(d - c) / CLOCKS_PER_SEC;
        printf("[bench] n=%d k=10: topk_select %.3f ms/call, qsort full %.3f ms/call, speedup %.2fx\n",
               n, ms_topk / reps_topk, ms_sort / reps_sort,
               (ms_sort / reps_sort) / (ms_topk / reps_topk));
        free(score); free(ids); free(out); free(all);
    }
    return 0;
}

int main(void)
{
    int (*tests[])(void) = {
        test_basic,
        test_random_vs_qsort,
        test_incremental,
        test_timing
    };
    const char *names[] = {
        "B4 basic & boundaries",
        "B4 10000 random vs qsort",
        "B4 incremental 500 updates",
        "B4 timing table"
    };
    for (int i = 0; i < 4; ++i) {
        if (tests[i]() != 0) {
            printf("[test_topk] FAILED at: %s\n", names[i]);
            return 1;
        }
        printf("[test_topk] PASS: %s\n", names[i]);
    }
    printf("[test_topk] all B4 cases passed.\n");
    return 0;
}
