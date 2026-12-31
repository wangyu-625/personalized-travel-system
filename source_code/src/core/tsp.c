/* W1 存根：签名冻结，W4 实现距离矩阵与路线展开，W5 实现最近邻 + 2-opt（C 本人手写）。 */
#include "tsp.h"

int build_distance_matrix(const Graph *g, const int *targets, int n, int hour,
                          int use_time, double *mat)
{
    (void)g; (void)targets; (void)n; (void)hour; (void)use_time; (void)mat;
    return -1; /* TODO(W4): n 次 Dijkstra */
}

double tour_length(const double *mat, int n, const int *order)
{
    (void)mat; (void)n; (void)order;
    return -1.0; /* TODO(W4): 闭合回路长度 */
}

int tsp_nearest_neighbor(const double *mat, int n, int start, int *order)
{
    (void)mat; (void)n; (void)start; (void)order;
    return -1; /* TODO(W5): 最近邻点法 */
}

int tsp_2opt(const double *mat, int n, int *order, double *out_len)
{
    (void)mat; (void)n; (void)order; (void)out_len;
    return -1; /* TODO(W5): 2-opt 途程改善 */
}

int tsp_expand_route(const Graph *g, const int *order, int n, int hour,
                     int use_time, Path *out)
{
    (void)g; (void)order; (void)n; (void)hour; (void)use_time; (void)out;
    return -1; /* TODO(W4): 逐段 Dijkstra + path_reconstruct 合并 Path */
}
