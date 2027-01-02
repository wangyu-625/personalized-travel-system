/* B2 倒排索引 + B3 检索测试：实现 ii_* / kmp_find / ts_query 后加用例。 */
#include <stdio.h>
#include "index.h"
#include "text_search.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
} while (0)

int main(void)
{
    printf("[test_index] skeleton OK. TODO: B2/B3 cases.\n");

    /* 实现后可取消注释：
    InvertedIndex *ii = ii_create();
    CHECK(ii != NULL, "ii_create");
    CHECK(ii_add_doc(ii, 1, "银杏大道的秋天") == 0, "add doc");
    int ids[16] = {0};
    const char *terms[] = {"银杏"};
    CHECK(ii_candidates(ii, terms, 1, 1, ids, 16) == 1, "bigram candidate");
    int pos[16];
    CHECK(kmp_find("aaaa", "aa", pos, 16) == 3, "kmp overlap");
    ii_free(ii);
    */

    return 0;
}
