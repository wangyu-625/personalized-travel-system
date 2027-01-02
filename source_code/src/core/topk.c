/*
 * topk.c —— B4 Top-K 部分排序 + 增量更新
 * 任务书：B-哈希-检索-TopK.md §B4
 * commit: feat(topk): 最小堆 Top-K 与增量更新
 *
 * 依赖：A 的 include/heap.h（W2 交付）。
 *   在 heap.h 到位前，本文件先不 #include "heap.h"，保证工程可编译；
 *   B4（W5）实现时必须复用 A 的手写堆，不得自己另写一套堆、
 *   不得先 qsort 全排再取前 k。
 */
#include "topk.h"

int topk_select(const double *score, const int *ids, int n, int k, RankItem *out)
{
    (void)score; (void)ids; (void)n; (void)k; (void)out;
    /* TODO(B4): 维护容量 k 的最小堆：
     *   堆满后仅当 score > 堆顶才 replace_root；最后反序输出为降序。
     *   k>n 返回 n 条；k<=0 返回 0；同分 id 小者优先。
     *   复杂度 O(n log k)、空间 O(k)。 */
    return 0;
}

int topk_update(RankItem *heap, int k, int *filled, int id, double score)
{
    (void)heap; (void)k; (void)filled; (void)id; (void)score;
    /* TODO(B4): 堆未满则插入并上浮；已满且 score>heap[0].score 才替换堆顶下沉。
     *           返回 1=堆变化，0=未变化。 */
    return 0;
}
