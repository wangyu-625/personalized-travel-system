/*
 * tsp_exact.c —— B5 TSP 回溯/分支限界精确解（n <= 8）
 * 任务书：B-哈希-检索-TopK.md §B5
 * commit: feat(tsp): 回溯/分支限界精确解（n≤8）
 *
 * 只吃 C 的 build_distance_matrix 产出的 n×n 行主序 mat，
 * 不建图、不碰 Graph、不调求解库、不许退化成枚举全部排列后直接交差
 * （全排列基线由 A 的 tsp_perm.c 负责，本文件要体现剪枝/限界）。
 */
#include "tsp_exact.h"

/* TODO(B5): 递归状态 (visited bitmask, cur)；
 *   下界 lb 可取“未访问点最小出边之和”等，并在设计文档中说明它为何是下界；
 *   cur + lb >= best 时剪枝；mask 全满时用 mat[cur][0] 闭合更新 best；
 *   out_nodes 累计扩展节点数；超过 500 万节点停止并返回当前最优。 */

int tsp_branch_bound(const double *mat, int n, int *order,
                     double *out_len, long *out_nodes)
{
    (void)mat; (void)order;

    if (out_len != 0) {
        *out_len = -1.0;
    }
    if (out_nodes != 0) {
        *out_nodes = 0;
    }

    /* TODO(B5): n<=8 才执行；起点固定 0，不做全起点枚举。
     *           完成后 order[0]==0，order 为最优访问顺序。 */
    if (n > 8 || n <= 0) {
        return -1;
    }

    return -1;  /* W5 替换为真实实现，成功返回 0 */
}
