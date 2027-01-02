/* K9 配套与近似（W1 存根，W4/W5 由 C 本人实现） */
#ifndef TSP_H
#define TSP_H
#include "types.h"

/* 对 targets[0..n-1] 各跑一次 dijkstra（use_time 决定权重，hour 为出发时刻），
   填 mat[i*n+j]；mat 由调用方分配（n*n）；不可达填 INF(1e18) */
int    build_distance_matrix(const Graph *g, const int *targets, int n, int hour,
                             int use_time, double *mat);

/* 闭合回路长度（order 长度 n，按 (i+1)%n 闭合） */
double tour_length(const double *mat, int n, const int *order);
/* 最近邻点法：order 长度 n，order[0]==start */
int    tsp_nearest_neighbor(const double *mat, int n, int start, int *order);
/* 2-opt 途程改善：就地修改 order，*out_len 输出改进后回路长度 */
int    tsp_2opt(const double *mat, int n, int *order, double *out_len);
/* 把访问序列展开成一条合并 Path（相邻段重复顶点去重，边数 = 顶点数-1） */
int    tsp_expand_route(const Graph *g, const int *order, int n, int hour,
                        int use_time, Path *out);
#endif
