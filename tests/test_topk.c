/* B4 Top-K 测试：实现 topk.c 后加用例；注意最终要复用 A 的 heap.h。 */
#include <stdio.h>
#include "topk.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
} while (0)

int main(void)
{
    printf("[test_topk] skeleton OK. TODO: B4 cases.\n");

    /* 实现后可取消注释：
    double score[5] = {1, 5, 3, 4, 2};
    int ids[5] = {0, 1, 2, 3, 4};
    RankItem out[3];
    CHECK(topk_select(score, ids, 5, 3, out) == 3, "k=3");
    CHECK(out[0].id == 1 && out[1].id == 3 && out[2].id == 2, "desc order");
    */

    return 0;
}
