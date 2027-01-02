#ifndef TOPK_H
#define TOPK_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int id;
    double score;
} RankItem;

/* ============ B4 Top-K 部分排序（最小堆，O(n log k)） ============ */

/* 不全排序；结果按 score 降序写入 out（<= k 条），返回实际条数。
   约定：分数相等时 id 小者优先；k>n 返回 n 条，k<=0 返回 0。 */
int topk_select(const double *score, const int *ids, int n, int k, RankItem *out);

/* 增量更新：heap 是容量 k 的最小堆（heap[0] 为堆顶/门槛），
   *filled 为已用条数；返回 1=堆发生了变化，0=未变化。 */
int topk_update(RankItem *heap, int k, int *filled, int id, double score);

#ifdef __cplusplus
}
#endif

#endif /* TOPK_H */
