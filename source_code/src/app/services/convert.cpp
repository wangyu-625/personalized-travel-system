/* S6 · 类型转换实现。见 convert.h 的铁律注释。 */
#include "convert.h"

#include <cstdlib>
#include <cstring>

const VertexMeta *find_meta(const QVector<VertexMeta> &meta, int local_vid)
{
    for (const VertexMeta &m : meta) {
        if (m.local_vid == local_vid) return &m;
    }
    return nullptr;
}

QVector<PathPoint> path_to_points(const Path &path, const Graph &g,
                                  const QVector<VertexMeta> &meta)
{
    QVector<PathPoint> out;
    if (path.len <= 0 || path.vids == nullptr) return out;
    out.reserve(path.len);

    for (int i = 0; i < path.len; ++i) {
        const int vid = path.vids[i];
        if (vid < 0 || vid >= g.n) continue;  /* 越界防御 */

        PathPoint p;
        p.vid = vid;
        p.eid = (path.eids && i < path.len) ? path.eids[i] : -1;
        p.x = g.vx ? g.vx[vid] : 0.0;
        p.y = g.vy ? g.vy[vid] : 0.0;

        /* 名称/类别来自 meta（Graph 不带名字）；路口无名则留空 */
        if (const VertexMeta *m = find_meta(meta, vid)) {
            p.name = m->name;
        }
        /* mode 需要 eid -> 局部边下标 的映射才能从 g.modes 取，
         * 该映射由 A 的 graph_io 提供（W3 后补）；当前默认步行。 */
        p.mode = MODE_WALK;
        /* cum_dist/cum_time 需逐边累加，Path 目前只带总量；先置 0，
         * 待 A4 path_reconstruct 或 C3 距离矩阵补齐后填充。 */
        p.cum_dist = 0.0;
        p.cum_time = 0.0;
        out.push_back(p);
    }
    return out;
}

Path points_to_path(const QVector<PathPoint> &pts)
{
    Path p{};
    const int n = pts.size();
    p.len = n;
    p.total_dist = 0.0;
    p.total_time = 0.0;
    if (n <= 0) {
        p.vids = nullptr;
        p.eids = nullptr;
        return p;
    }
    p.vids = (int *)malloc(sizeof(int) * (size_t)n);
    p.eids = (int *)malloc(sizeof(int) * (size_t)n);
    if (!p.vids || !p.eids) {
        free(p.vids); free(p.eids);
        p.vids = nullptr; p.eids = nullptr; p.len = 0;
        return p;
    }
    for (int i = 0; i < n; ++i) {
        p.vids[i] = pts[i].vid;
        p.eids[i] = pts[i].eid;
    }
    return p;
}

void path_free(Path &p)
{
    free(p.vids); p.vids = nullptr;
    free(p.eids); p.eids = nullptr;
    p.len = 0;
}

QVector<PlaceItem> nearby_to_places(const NearbyItem *items, int n,
                                    const QVector<VertexMeta> &meta)
{
    QVector<PlaceItem> out;
    if (items == nullptr || n <= 0) return out;
    out.reserve(n);

    for (int i = 0; i < n; ++i) {
        PlaceItem it;
        it.vid = items[i].vid;
        it.path_dist = items[i].dist;
        it.path_time = items[i].time;
        it.score = 0.0;  /* 场所查询不用 score；推荐路径另行填充 */
        if (const VertexMeta *m = find_meta(meta, items[i].vid)) {
            it.name = m->name;
            it.category = m->category;
        }
        out.push_back(it);
    }
    return out;
}
