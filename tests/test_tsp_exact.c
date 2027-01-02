/* B5 分支限界测试：实现 tsp_exact.c 后，与 A 的全排列基线对拍。 */
#include <stdio.h>
#include "tsp_exact.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
} while (0)

int main(void)
{
    printf("[test_tsp_exact] skeleton OK. TODO: B5 cases.\n");

    /* n>8 必须直接失败： */
    CHECK(tsp_branch_bound(NULL, 9, NULL, NULL, NULL) < 0, "n>8 rejected");

    /* 实现后补充 n=5/6/7 随机矩阵，与 tsp_perm 最优值比较（误差 < 1e-9）。 */

    return 0;
}
