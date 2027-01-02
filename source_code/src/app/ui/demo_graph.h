/* 占位 stub 图构造器：生成 rows×cols 的网格路图，供 U2 画布在真实图数据
 * （A9 graph_io / B9 导入）就绪前演示与离屏测试。
 *
 * 顶点按行主序编号 vid = r*cols + c，坐标间隔 spacing 米；
 * 相邻网格点间建双向边（每条无向边拆两条有向边，前向星存储）。
 * 内存由 malloc 分配，调用方用 free_demo_graph 释放。 */
#ifndef UI_DEMO_GRAPH_H
#define UI_DEMO_GRAPH_H

#include "types.h"
#include <cstdlib>
#include <cstring>

/* 释放 build_demo_graph 分配的内存（需先于 build 定义，供其失败路径调用）。 */
inline void free_demo_graph(Graph *g)
{
    if (!g) return;
    std::free(g->head);  g->head  = nullptr;
    std::free(g->vx);    g->vx    = nullptr;
    std::free(g->vy);    g->vy    = nullptr;
    std::free(g->vtype); g->vtype = nullptr;
    std::free(g->to);    g->to    = nullptr;
    std::free(g->next);  g->next  = nullptr;
    std::free(g->wlen);  g->wlen  = nullptr;
    std::free(g->wtime); g->wtime = nullptr;
    std::free(g->modes); g->modes = nullptr;
    std::free(g->eid);   g->eid   = nullptr;
    g->n = g->m = g->cap_m = 0;
}

/* 构造网格图。失败（分配不足/参数非法）返回 false，*out 内容未定义。 */
inline bool build_demo_graph(int rows, int cols, double spacing, Graph *out)
{
    if (!out || rows < 1 || cols < 1 || spacing <= 0) return false;
    std::memset(out, 0, sizeof(*out));

    const int n = rows * cols;
    /* 有向边数：横向 2*rows*(cols-1) + 纵向 2*(rows-1)*cols */
    const int m = (cols > 1 ? rows * (cols - 1) : 0) * 2
                + (rows > 1 ? (rows - 1) * cols : 0) * 2;

    out->n = n;
    out->m = m;
    out->cap_m = m;
    out->site_id = 0;

    const size_t esz = (size_t)(m > 0 ? m : 1);
    out->head  = (int *)std::malloc(sizeof(int) * (size_t)n);
    out->vx    = (double *)std::malloc(sizeof(double) * (size_t)n);
    out->vy    = (double *)std::malloc(sizeof(double) * (size_t)n);
    out->vtype = (int *)std::malloc(sizeof(int) * (size_t)n);
    out->to    = (int *)std::malloc(sizeof(int) * esz);
    out->next  = (int *)std::malloc(sizeof(int) * esz);
    out->wlen  = (double *)std::malloc(sizeof(double) * esz);
    out->wtime = (double *)std::malloc(sizeof(double) * esz);
    out->modes = (unsigned char *)std::malloc(sizeof(unsigned char) * esz);
    out->eid   = (int *)std::malloc(sizeof(int) * esz);
    if (!out->head || !out->vx || !out->vy || !out->vtype ||
        !out->to || !out->next || !out->wlen || !out->wtime ||
        !out->modes || !out->eid) {
        free_demo_graph(out);
        return false;
    }

    /* 顶点：坐标 + 类型。四角设为出入口(3)，其余路口(0)，便于看出着色。 */
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const int vid = r * cols + c;
            out->vx[vid] = c * spacing;
            out->vy[vid] = r * spacing;
            const bool corner = (r == 0 || r == rows - 1) && (c == 0 || c == cols - 1);
            out->vtype[vid] = corner ? 3 : 0;
            out->head[vid] = -1;
        }
    }

    /* 加一条有向边 u->v（前向星头插） */
    int e = 0;
    auto add_edge = [&](int u, int v) {
        out->to[e]    = v;
        out->wlen[e]  = spacing;
        out->wtime[e] = spacing / 1.2;                       /* 步行 1.2 m/s */
        out->modes[e] = (unsigned char)(1u << MODE_WALK);    /* bit0 步行 */
        out->eid[e]   = e;
        out->next[e]  = out->head[u];
        out->head[u]  = e;
        ++e;
    };

    /* 横向相邻（同排左右） */
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c + 1 < cols; ++c) {
            const int a = r * cols + c, b = r * cols + c + 1;
            add_edge(a, b);
            add_edge(b, a);
        }
    /* 纵向相邻（同列上下） */
    for (int r = 0; r + 1 < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            const int a = r * cols + c, b = (r + 1) * cols + c;
            add_edge(a, b);
            add_edge(b, a);
        }
    return true;
}

#endif /* UI_DEMO_GRAPH_H */
