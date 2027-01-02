/* K10 场所查询（W1 存根，W5 由 C 本人实现；严禁直线距离） */
#ifndef NEARBY_H
#define NEARBY_H
#include "types.h"

typedef struct { int vid; double dist; double time; } NearbyItem;

/* 按路径距离升序取 k 个；cand_vids 为候选（来自类别索引，NULL 时退化为全图扫描）；
   radius<=0 表示不限；排序走 sort_items(..., SORT_DIST_ASC) */
int nearby_query(const Graph *g, int src, int hour, int use_time,
                 const int *cand_vids, int n_cand, double radius, int k, NearbyItem *out);
#endif
