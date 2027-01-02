/* K2 自写排序（W1 存根，W3 由 C 本人实现；禁用 qsort/std::sort） */
#ifndef SORT_H
#define SORT_H

typedef enum {
    SORT_HEAT_DESC,     /* 热度（浏览量）降序 */
    SORT_RATING_DESC,   /* 评分降序 */
    SORT_DIST_ASC,      /* 路径距离升序（场所查询用） */
    SORT_SCORE_DESC,    /* 综合分/相关度降序（推荐、全文检索用） */
    SORT_NAME_ASC       /* 名称字典序升序 */
} SortKey;

typedef struct {
    int    id;
    double heat, rating, dist, score;
    const char *name;   /* 可为 NULL */
} SortItem;

/* 按 key 排序（手写堆排序）；同键按 id 升序保证稳定；n<=1 直接返回 */
void sort_items(SortItem *a, int n, SortKey key);
/* 纯整数升序（手写快排），供 rank/索引/候选集排序复用 */
void sort_ints_asc(int *a, int n);
#endif
