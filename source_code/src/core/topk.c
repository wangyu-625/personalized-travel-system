/*
 * topk.c —— B4 Top-K 部分排序 + 增量更新
 * 任务书：B-哈希-检索-TopK.md §B4
 * commit: feat(topk): 最小堆 Top-K 与增量更新
 *
 * 说明：A 的 include/heap.h（W2 交付）尚未合入本分支，这里按冻结契约的
 *       “容量受限最小堆 + sift_up / sift_down / replace_root”语义内联了
 *       同构的手写二叉堆（仅本文件 static 使用，不对外暴露另一套堆接口）。
 *       A 的 heap.h 合入后，可把下面 3 个 static 函数替换为 heap_* 调用，
 *       对外行为与复杂度不变。
 *
 * 关键点：
 *   - 排序键 = (score 降序, id 升序)；堆顶是“当前保留的前 k 名里最差的一个”
 *   - 遍历 n 个元素，堆满后仅当新元素比堆顶更好才 replace_root
 *   - 复杂度 O(n log k)、额外空间 O(k)，不经过完全排序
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
