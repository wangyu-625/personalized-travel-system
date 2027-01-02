/* B1/B6 哈希表测试：基本用例 + 1 万随机串增/查/删与朴素数组对拍 + 重名多值。 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "index.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
} while (0)

static int cmp_int(const void *a, const void *b)
{
    int x = *(const int *)a;
    int y = *(const int *)b;
    return (x > y) - (x < y);
}

static int test_basic(void)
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
    CHECK(out[0] + out[1] == 3, "values are 1 and 2");

    CHECK(ht_remove(m, "yiheyuan", 1) == 1, "remove existing returns 1");
    CHECK(ht_count(m) == 1, "count after remove");
    CHECK(ht_get(m, "yiheyuan", out, 8) == 1 && out[0] == 2, "one value left");
    CHECK(ht_remove(m, "yiheyuan", 99) == 0, "remove missing value returns 0");

    /* 同名 3 个值全部返回，max 截断安全 */
    CHECK(ht_put(m, "same", 10) == 1, "3 values put 1");
    CHECK(ht_put(m, "same", 20) == 0, "3 values put 2");
    CHECK(ht_put(m, "same", 30) == 0, "3 values put 3");
    int three[3] = {0, 0, 0};
    CHECK(ht_get(m, "same", three, 3) == 3, "get three values");
    qsort(three, 3, sizeof(int), cmp_int);
    CHECK(three[0] == 10 && three[1] == 20 && three[2] == 30, "three values all present");
    int cap2[2] = {-1, -1};
    CHECK(ht_get(m, "same", cap2, 2) == 2, "get honors max cap");
    CHECK(ht_get(m, "missing", out, 8) == 0, "missing key returns 0");
    CHECK(ht_get(m, NULL, out, 8) == 0, "null key safe");
    CHECK(ht_put(NULL, "x", 1) < 0, "null map put rejected");

    ht_free(m);

    /* 小桶连续插入，强制触发多次 rehash，验证扩容后数据不丢且结果不变 */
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
    return 0;
}

/* 1 万随机字符串：哈希表 vs 朴素数组（有序值多重集合）增/查/删逐项对照 */
static int test_10000_vs_naive(void)
{
    enum { N = 10000 };
    char **keys = (char **)malloc((size_t)N * sizeof(char *));
    int *model_cnt = (int *)calloc((size_t)N, sizeof(int));
    CHECK(keys != NULL && model_cnt != NULL, "alloc test arrays");

    HashMap *m = ht_create(16);
    CHECK(m != NULL, "create small map to force many rehashes");

    unsigned int seed = 987654321u;
    for (int i = 0; i < N; ++i) {
        seed = seed * 1103515245u + 12345u;
        unsigned int a = (seed >> 8) % 1000000u;
        seed = seed * 1103515245u + 12345u;
        unsigned int b = (seed >> 8) % 1000000u;
        keys[i] = (char *)malloc(32);
        sprintf(keys[i], "node_%u_%u", a, b);
    }

    /* 全部插入（值为下标 i），模型记录每个 key 的值个数（这里都唯一） */
    for (int i = 0; i < N; ++i) {
        CHECK(ht_put(m, keys[i], i) == 1, "insert new key returns 1");
        model_cnt[i] = 1;
    }
    CHECK(ht_count(m) == N, "count after 10k puts");

    /* 全查：值必须等于 i（扩容多次后仍能命中） */
    for (int i = 0; i < N; ++i) {
        int v = -1;
        CHECK(ht_get(m, keys[i], &v, 1) == 1 && v == i, "10k get after rehash");
    }

    /* 随机删除一半，对照模型计数 */
    int model_total = N;
    for (int i = 0; i < N; i += 2) {
        int r = ht_remove(m, keys[i], i);
        CHECK(r == 1, "remove even key");
        model_cnt[i] = 0;
        --model_total;
    }
    CHECK(ht_count(m) == model_total, "count after removing half");
    for (int i = 0; i < N; ++i) {
        int out[4] = {-1, -1, -1, -1};
        int n = ht_get(m, keys[i], out, 4);
        CHECK(n == model_cnt[i], "get count matches naive after removals");
        if (model_cnt[i] == 1) {
            CHECK(out[0] == i, "remaining value matches");
        }
    }

    /* 偶数 key 之前已删空，重新插入新值应返回 1；奇数 key 仍在，追加第二值（多值）应返回 0 */
    for (int i = 0; i < N; ++i) {
        if (i % 2 == 0) {
            CHECK(ht_put(m, keys[i], i + 100000) == 1, "re-add removed key returns 1");
            model_cnt[i] = 1;
            ++model_total;
        } else {
            CHECK(ht_put(m, keys[i], i + 200000) == 0, "append second value returns 0");
            model_cnt[i] = 2;
            ++model_total;
        }
    }
    CHECK(ht_count(m) == model_total, "count after re-add and multi-value append");
    for (int i = 0; i < N; ++i) {
        int out[4] = {-1, -1, -1, -1};
        int n = ht_get(m, keys[i], out, 4);
        CHECK(n == model_cnt[i], "multiset size matches naive model");
        if (i % 2 == 0) {
            CHECK(out[0] == i + 100000, "re-added value correct");
        } else {
            int a = out[0], b = out[1];
            if (a > b) { int t = a; a = b; b = t; }
            CHECK(a == i && b == i + 200000, "two values of odd key correct");
        }
    }
    /* 删除奇数 key 的原始值，追加值仍在 */
    for (int i = 1; i < N; i += 2) {
        CHECK(ht_remove(m, keys[i], i) == 1, "remove original value");
        int out[4];
        int n = ht_get(m, keys[i], out, 4);
        CHECK(n == 1 && out[0] == i + 200000, "second value remains");
    }

    ht_free(m);
    for (int i = 0; i < N; ++i) {
        free(keys[i]);
    }
    free(keys);
    free(model_cnt);
    printf("[test_hash] 10000-key insert/get/remove vs naive model passed.\n");
    return 0;
}

int main(void)
{
    if (test_basic() != 0) {
        return 1;
    }
    if (test_10000_vs_naive() != 0) {
        return 1;
    }
    printf("[test_hash] all B1/B6 cases passed.\n");
    return 0;
}
