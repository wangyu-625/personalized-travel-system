/* B1 哈希表测试。 */
#include <stdio.h>
#include "index.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
} while (0)

int main(void)
{
    HashMap *m = ht_create(16);
    CHECK(m != NULL, "ht_create");
    CHECK(ht_count(m) == 0, "empty count");

    CHECK(ht_put(m, "yiheyuan", 1) == 1, "new key returns 1");
    CHECK(ht_put(m, "yiheyuan", 2) == 0, "same key append returns 0");
    CHECK(ht_count(m) == 2, "count after append");

    int out[8] = {0};
    int n = ht_get(m, "yiheyuan", out, 8);
    CHECK(n == 2, "get two values");
    CHECK(out[0] + out[1] == 3, "values are 1 and 2 (order not fixed)");

    CHECK(ht_remove(m, "yiheyuan", 1) == 1, "remove existing returns 1");
    CHECK(ht_count(m) == 1, "count after remove");
    CHECK(ht_get(m, "yiheyuan", out, 8) == 1, "one value left");
    CHECK(ht_remove(m, "yiheyuan", 99) == 0, "remove missing value returns 0");

    ht_free(m);

    /* 小桶连续插入，强制触发多次 rehash，验证扩容后数据不丢。 */
    HashMap *b = ht_create(4);
    CHECK(b != NULL, "small bucket create");

    for (int i = 0; i < 200; ++i) {
        char key[16];
        sprintf(key, "k%d", i);
        CHECK(ht_put(b, key, i) == 1, "bulk put new keys");
    }
    CHECK(ht_count(b) == 200, "bulk count == 200");

    for (int i = 0; i < 200; ++i) {
        char key[16];
        int v = -1;
        sprintf(key, "k%d", i);
        CHECK(ht_get(b, key, &v, 1) == 1 && v == i, "value correct after rehash");
    }

    ht_free(b);

    printf("[test_hash] all B1 basic cases passed.\n");
    return 0;
}
