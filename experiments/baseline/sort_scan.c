/*
 * experiments/baseline/sort_scan.c —— B7 暴力基线（仅对照，不进业务！）
 *
 * 本文件只用于给 B3（手写 KMP/BM + 倒排索引全文检索）与 B4（手写最小堆
 * Top-K）当性能/结果对照组：
 *   - qsort 全排序后取前 10：O(n log n)，对比 topk_select 的 O(n log k)；
 *   - 逐篇 strstr 线性扫描：O(D * L)，对比倒排候选 + KMP 确认的 ts_query。
 * 严禁把这里的 qsort / strstr 搬进 source_code/src/core/ 业务代码。
 * 独立编译（不依赖 algo_core）：
 *   gcc -std=c11 -O2 experiments/baseline/sort_scan.c -o build/sort_scan.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ======================= 基线 1：qsort 全排序取 Top-10 ======================= */

typedef struct {
    int id;
    double score;
} BaseItem;

static int cmp_desc(const void *pa, const void *pb)
{
    const BaseItem *a = (const BaseItem *)pa;
    const BaseItem *b = (const BaseItem *)pb;
    if (a->score > b->score) return -1;
    if (a->score < b->score) return 1;
    if (a->id < b->id) return -1;
    if (a->id > b->id) return 1;
    return 0;
}

static double bench_qsort_top10(int n, int reps)
{
    double *score = (double *)malloc((size_t)n * sizeof(double));
    BaseItem *items = (BaseItem *)malloc((size_t)n * sizeof(BaseItem));
    if (score == NULL || items == NULL) {
        free(score);
        free(items);
        return -1.0;
    }
    unsigned int seed = 42u + (unsigned int)n;
    for (int i = 0; i < n; ++i) {
        seed = seed * 1103515245u + 12345u;
        score[i] = (double)((seed >> 8) & 0xFFFFFFu) / 1000.0;
    }

    clock_t t0 = clock();
    volatile int sink = 0;
    for (int r = 0; r < reps; ++r) {
        for (int i = 0; i < n; ++i) {
            items[i].id = i;
            items[i].score = score[i];
        }
        qsort(items, (size_t)n, sizeof(BaseItem), cmp_desc);
        sink += items[0].id + items[9].id;
    }
    clock_t t1 = clock();
    (void)sink;

    double ms = 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC / (double)reps;
    printf("[baseline-qsort] n=%d k=10: full sort %.4f ms/call (top1 id=%d)\n",
           n, ms, items[0].id);
    free(score);
    free(items);
    return ms;
}

/* ======================= 基线 2：逐篇 strstr 全文扫描 ======================= */

#define BASE_DOCS 53
#define BASE_DOCLEN 512

static void build_corpus(char docs[BASE_DOCS][BASE_DOCLEN])
{
    static const char *phr[10] = {
        "银杏大道", "图书馆", "食堂", "未名湖", "教学楼",
        "咖啡屋", "自行车道", "樱花小径", "体育馆", "观景台"
    };
    for (int i = 0; i < 50; ++i) {
        docs[i][0] = '\0';
        int k = (i % 4) + 2;
        for (int j = 0; j < k; ++j) {
            strcat(docs[i], phr[(i * 3 + j * 3) % 10]);
            strcat(docs[i], "，");
        }
        if (i % 4 == 0) {
            strcat(docs[i], "银杏大道的秋色正好，");
        }
        if (i % 7 == 0) {
            strcat(docs[i], "傍晚在观景台看日落，");
        }
    }
    strcpy(docs[50], "银杏，杏大，大道");
    strcpy(docs[51], "Hello World Travel Guide");
    strcpy(docs[52], "欢迎来到 Travel 世界");
}

static int naive_count(const char *text, const char *pat)
{
    int c = 0;
    const char *p = text;
    while ((p = strstr(p, pat)) != NULL) {
        ++c;
        ++p;
    }
    return c;
}

static double bench_strstr_scan(int reps)
{
    static char docs[BASE_DOCS][BASE_DOCLEN];
    build_corpus(docs);
    const char *kw = "银杏大道";
    clock_t t0 = clock();
    volatile int sink = 0;
    for (int r = 0; r < reps; ++r) {
        int matched_docs = 0;
        int total_hits = 0;
        for (int i = 0; i < BASE_DOCS; ++i) {
            int c = naive_count(docs[i], kw);
            if (c > 0) {
                ++matched_docs;
                total_hits += c;
            }
        }
        sink += matched_docs + total_hits;
    }
    clock_t t1 = clock();
    (void)sink;
    double ms = 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC / (double)reps;
    printf("[baseline-strstr] docs=%d keyword=银杏大道: %.4f ms/query\n", BASE_DOCS, ms);
    return ms;
}

int main(void)
{
    printf("=== B7 暴力基线（仅作对照组，不参与业务） ===\n");
    printf("-- Top-K 对照组：qsort 全排序后取前 10 --\n");
    bench_qsort_top10(10000, 100);
    bench_qsort_top10(100000, 10);
    printf("-- 全文检索对照组：逐篇 strstr 扫描 --\n");
    bench_strstr_scan(5000);
    return 0;
}
