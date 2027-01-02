/*
 * tsp_exact.c —— B5 TSP 回溯/分支限界精确解（n <= 8）
 * 任务书：B-哈希-检索-TopK.md §B5
 * commit: feat(tsp): 回溯/分支限界精确解（n≤8）
 *
 * 只吃 C 的 build_distance_matrix 产出的 n×n 行主序 mat，
 * 不建图、不碰 Graph、不调求解库。
 *
 * 算法：固定起点 0 的递归 DFS（状态 = 已访问 bitmask + 当前点），
 *   ① 初值：最近邻构造出一条可行回路作上界 best（先有好上界，剪枝才狠）；
 *   ② 下界 lb：对“当前点 cur 以及每个未访问点 v”各取一条离开它的最小允许出边
 *      （cur 可去 未访问点∪{0}；v 可去 其余未访问点∪{0}）之和。
 *      它放松了“每个点只用一次 / 不能成子回路”的约束，因此一定 ≤ 真实剩余路长；
 *   ③ 剪枝：cost + lb >= best 则砍掉；
 *   ④ 邻接点按边权升序展开（先试短边，更早逼近最优）；
 *   ⑤ mask 全满时用 mat[cur][0] 闭合更新 best；
 *   ⑥ 扩展节点数超过 500 万即停并返回当前最优。
 */
#include "tsp_exact.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define TSP_MAX_N 8
#define TSP_NODE_LIMIT 5000000L

typedef struct {
    const double *mat;
    int n;
    int full_mask;
    int start_order[TSP_MAX_N];   /* 最近邻初值路线，仅用于初始化上界 */
    int cur_order[TSP_MAX_N];
    int best_order[TSP_MAX_N];
    double best_len;
    long nodes;
    int stopped;
} TspCtx;

/* 剩余路长的下界：cur 的一条出边 + 每个未访问点各自的一条出边 */
static double tsp_lower_bound(const TspCtx *ctx, int cur, int mask)
{
    const int n = ctx->n;
    const double *mat = ctx->mat;
    double lb = 0.0;

    /* cur 必须离开一次：可去任一未访问点，或直接回 0（此时已是最后一段） */
    double mcur = INFINITY;
    for (int u = 0; u < n; ++u) {
        if (u == cur) {
            continue;
        }
        if (!(mask & (1 << u)) || u == 0) {
            double w = mat[(size_t)cur * n + u];
            if (w < mcur) {
                mcur = w;
            }
        }
    }
    if (isinf(mcur)) {
        return INFINITY;
    }
    lb += mcur;

    /* 每个未访问点进入后都要再离开：去另一未访问点，或回 0 */
    for (int v = 1; v < n; ++v) {
        if (mask & (1 << v)) {
            continue;
        }
        double mv = INFINITY;
        for (int u = 0; u < n; ++u) {
            if (u == v) {
                continue;
            }
            if (!(mask & (1 << u)) || u == 0) {
                double w = mat[(size_t)v * n + u];
                if (w < mv) {
                    mv = w;
                }
            }
        }
        if (isinf(mv)) {
            return INFINITY;
        }
        lb += mv;
    }
    return lb;
}

static void tsp_dfs(TspCtx *ctx, int cur, int mask, int depth, double cost)
{
    if (ctx->stopped) {
        return;
    }
    ctx->nodes++;
    if (ctx->nodes > TSP_NODE_LIMIT) {
        ctx->stopped = 1;
        return;
    }

    const int n = ctx->n;
    const double *mat = ctx->mat;

    if (mask == ctx->full_mask) {
        double total = cost + mat[(size_t)cur * n + 0];
        if (total < ctx->best_len) {
            ctx->best_len = total;
            memcpy(ctx->best_order, ctx->cur_order, (size_t)n * sizeof(int));
        }
        return;
    }

    double lb = tsp_lower_bound(ctx, cur, mask);
    if (!(cost + lb < ctx->best_len)) {
        return;   /* 含 lb == INF / NaN 的情形 */
    }

    /* 候选点按 cur→v 边权升序（n <= 8，插入排序足够） */
    int cand[TSP_MAX_N];
    double wgt[TSP_MAX_N];
    int nc = 0;
    for (int v = 1; v < n; ++v) {
        if (!(mask & (1 << v))) {
            cand[nc] = v;
            wgt[nc] = mat[(size_t)cur * n + v];
            ++nc;
        }
    }
    for (int i = 1; i < nc; ++i) {
        int cv = cand[i];
        double cw = wgt[i];
        int j = i - 1;
        while (j >= 0 && wgt[j] > cw) {
            cand[j + 1] = cand[j];
            wgt[j + 1] = wgt[j];
            --j;
        }
        cand[j + 1] = cv;
        wgt[j + 1] = cw;
    }

    for (int k = 0; k < nc; ++k) {
        int v = cand[k];
        double ncost = cost + wgt[k];
        if (!(ncost < ctx->best_len)) {
            continue;      /* 连已走部分都追不上 best，直接跳过 */
        }
        ctx->cur_order[depth] = v;
        tsp_dfs(ctx, v, mask | (1 << v), depth + 1, ncost);
        if (ctx->stopped) {
            return;
        }
    }
}

/* 最近邻构造可行回路，作为分支限界的初始上界 */
static double tsp_nearest_neighbor(const TspCtx *ctx, int *order)
{
    const int n = ctx->n;
    const double *mat = ctx->mat;
    int visited[TSP_MAX_N] = {0};

    order[0] = 0;
    visited[0] = 1;
    int cur = 0;
    double total = 0.0;

    for (int step = 1; step < n; ++step) {
        int bestv = -1;
        double bw = INFINITY;
        for (int v = 1; v < n; ++v) {
            if (!visited[v]) {
                double w = mat[(size_t)cur * n + v];
                if (w < bw) {
                    bw = w;
                    bestv = v;
                }
            }
        }
        if (bestv < 0) {
            return INFINITY;
        }
        order[step] = bestv;
        visited[bestv] = 1;
        total += bw;
        cur = bestv;
    }
    double back = mat[(size_t)cur * n + 0];
    if (isnan(back)) {
        return INFINITY;
    }
    return total + back;
}

int tsp_branch_bound(const double *mat, int n, int *order,
                     double *out_len, long *out_nodes)
{
    if (out_len != NULL) {
        *out_len = -1.0;
    }
    if (out_nodes != NULL) {
        *out_nodes = 0;
    }
    if (mat == NULL || n <= 0 || n > TSP_MAX_N) {
        return -1;
    }
    for (int i = 0; i < n * n; ++i) {
        if (isnan(mat[i]) || mat[i] < 0.0) {
            return -1;
        }
    }

    if (n == 1) {
        if (order != NULL) {
            order[0] = 0;
        }
        if (out_len != NULL) {
            *out_len = 0.0;
        }
        if (out_nodes != NULL) {
            *out_nodes = 1;
        }
        return 0;
    }

    TspCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.mat = mat;
    ctx.n = n;
    ctx.full_mask = (1 << n) - 1;

    ctx.cur_order[0] = 0;
    ctx.best_len = tsp_nearest_neighbor(&ctx, ctx.start_order);
    memcpy(ctx.best_order, ctx.start_order, (size_t)n * sizeof(int));

    tsp_dfs(&ctx, 0, 1, 1, 0.0);

    if (order != NULL) {
        memcpy(order, ctx.best_order, (size_t)n * sizeof(int));
    }
    if (out_len != NULL) {
        *out_len = ctx.best_len;
    }
    if (out_nodes != NULL) {
        *out_nodes = ctx.nodes;
    }
    return 0;
}
