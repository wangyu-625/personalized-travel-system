/* W1 存根：签名冻结，W3 实现手写堆排序/快排（C 本人手写，禁用 qsort）。 */
#include "sort.h"

void sort_items(SortItem *a, int n, SortKey key)
{
    (void)a; (void)key;
    if (n <= 1) return; /* TODO(W3): 手写堆排序 + 多关键字比较器 */
}

void sort_ints_asc(int *a, int n)
{
    (void)a;
    if (n <= 1) return; /* TODO(W3): 手写快排 */
}
