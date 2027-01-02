/*
 * topk.c - Top-K 选择 + 增量更新
 *
 * 排序键是 (score 降序, id 升序)。堆容量 k，堆顶放当前留下的最差的那个，
 * 新元素比堆顶好就换掉堆顶再下沉。O(n log k)，额外空间 O(k)。
 *
 * 注意：堆操作没有调 heap.h，因为 A 那边还没合过来，先在本文件里 static
 * 写了一份，等 heap 合入以后把这几个函数换成 heap_* 的调用就行。
 */
#include "topk.h"

#include <stddef.h>
#include <stdlib.h>

/* a 排在 b 前面（更好）：score 大者优先；同分 id 小者优先 */
static int rank_better(RankItem a, RankItem b)
{
    if (a.score != b.score) {
        return a.score > b.score;
    }
    return a.id < b.id;
}

/* 在最小堆语义下 a 比 b 更“靠堆顶”（更差） */
static int rank_before(RankItem a, RankItem b)
{
    if (a.score != b.score) {
        return a.score < b.score;
    }
    return a.id > b.id;
}

static void minheap_sift_up(RankItem *h, int i)
{
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (!rank_before(h[i], h[parent])) {
            break;
        }
        RankItem tmp = h[i];
        h[i] = h[parent];
        h[parent] = tmp;
        i = parent;
    }
}

static void minheap_sift_down(RankItem *h, int n, int i)
{
    for (;;) {
        int l = i * 2 + 1;
        int r = l + 1;
        int smallest = i;
        if (l < n && rank_before(h[l], h[smallest])) {
            smallest = l;
        }
        if (r < n && rank_before(h[r], h[smallest])) {
            smallest = r;
        }
        if (smallest == i) {
            break;
        }
        RankItem tmp = h[i];
        h[i] = h[smallest];
        h[smallest] = tmp;
        i = smallest;
    }
}

int topk_select(const double *score, const int *ids, int n, int k, RankItem *out)
{
    if (score == NULL || out == NULL || n <= 0 || k <= 0) {
        return 0;
    }
    if (k > n) {
        k = n;
    }

    RankItem *heap = (RankItem *)malloc((size_t)k * sizeof(RankItem));
    if (heap == NULL) {
        return 0;
    }
    int hn = 0;

    for (int i = 0; i < n; ++i) {
        RankItem cur;
        cur.id = (ids != NULL) ? ids[i] : i;
        cur.score = score[i];
        if (hn < k) {
            heap[hn] = cur;
            minheap_sift_up(heap, hn);
            ++hn;
        } else if (rank_better(cur, heap[0])) {
            heap[0] = cur;                 /* replace_root */
            minheap_sift_down(heap, hn, 0);
        }
    }

    int cnt = hn;
    for (int i = cnt - 1; i >= 0; --i) {
        out[i] = heap[0];                  /* 当前最差者放到最靠后的位置 */
        --hn;
        if (hn > 0) {
            heap[0] = heap[hn];
            minheap_sift_down(heap, hn, 0);
        }
    }
    free(heap);
    return cnt;
}

int topk_update(RankItem *heap, int k, int *filled, int id, double score)
{
    if (heap == NULL || filled == NULL || k <= 0) {
        return 0;
    }
    if (*filled < 0) {
        *filled = 0;
    }

    RankItem cur;
    cur.id = id;
    cur.score = score;

    if (*filled < k) {
        heap[*filled] = cur;
        minheap_sift_up(heap, *filled);
        ++(*filled);
        return 1;
    }
    if (rank_better(cur, heap[0])) {
        heap[0] = cur;
        minheap_sift_down(heap, k, 0);
        return 1;
    }
    return 0;
}
