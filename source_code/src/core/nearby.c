/* W1 存根：签名冻结，W5 实现按路径距离的附近设施查询（C 本人手写）。 */
#include "nearby.h"

int nearby_query(const Graph *g, int src, int hour, int use_time,
                 const int *cand_vids, int n_cand, double radius, int k, NearbyItem *out)
{
    (void)g; (void)src; (void)hour; (void)use_time;
    (void)cand_vids; (void)n_cand; (void)radius; (void)k; (void)out;
    return -1; /* TODO(W5): Dijkstra + 类别过滤 + sort_items(SORT_DIST_ASC) */
}
