#ifndef TSP_EXACT_H
#define TSP_EXACT_H

#ifdef __cplusplus
extern "C" {
#endif

/* ============ B5 TSP 回溯/分支限界精确解（n <= 8） ============ */

/* mat：n×n 行主序距离矩阵（来自 C 的 build_distance_matrix），本函数不拥有它。
   order：输出访问顺序，长度 n，order[0] == 0，回路按闭合算。
   out_len：输出最优回路长度。
   out_nodes：输出扩展节点数（对比实验用），可为 NULL。
   返回 0 成功；<0 失败（n>8 或参数非法）。 */
int tsp_branch_bound(const double *mat, int n, int *order,
                     double *out_len, long *out_nodes);

#ifdef __cplusplus
}
#endif

#endif /* TSP_EXACT_H */
