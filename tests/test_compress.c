/* K11 Huffman 单元测试：往返无损 + 边界 + 畸形流拒绝。
 * 手工编译：gcc -std=c11 -Wall -Wextra -Isource_code/include \
 *     source_code/src/core/compress.c tests/test_compress.c -o tests/out/test_compress.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compress.h"

static int fails = 0;

static void roundtrip(const char *label, const unsigned char *in, size_t n)
{
    unsigned char *enc = NULL, *dec = NULL;
    size_t enc_len = 0, dec_len = 0;
    int r1, r2;

    r1 = huff_encode(in, n, &enc, &enc_len);
    if (r1 != 0) { printf("[FAIL] %-22s encode 返回 %d\n", label, r1); fails++; return; }
    r2 = huff_decode(enc, enc_len, &dec, &dec_len);
    if (r2 != 0) { printf("[FAIL] %-22s decode 返回 %d\n", label, r2); fails++; free(enc); return; }
    if (dec_len != n || (n > 0 && memcmp(in, dec, n) != 0)) {
        printf("[FAIL] %-22s 往返不一致 orig=%zu dec=%zu\n", label, n, dec_len);
        fails++;
    } else {
        size_t ratio = n ? (enc_len * 100 + n / 2) / n : 0;
        printf("[ OK ] %-22s 原始=%zu 压缩后=%zu 占比=%zu%%\n", label, n, enc_len, ratio);
    }
    free(enc); free(dec);
}

int main(void)
{
    /* 1 空输入：in_len==0，不建树直接闭环 */
    roundtrip("空输入", (const unsigned char *)"", 0);

    /* 2 单字符退化：树退化为单节点，须强制 1 位码 */
    {
        unsigned char a[5000];
        memset(a, 'a', sizeof a);
        roundtrip("单字符重复(5000)", a, sizeof a);
    }

    /* 3 256 种字节各一次：等长码，压完头部开销后必然大于原文 */
    {
        unsigned char all[256];
        int i;
        for (i = 0; i < 256; i++) all[i] = (unsigned char)i;
        roundtrip("256种字节各一次", all, sizeof all);
    }

    /* 4 高位字节 >=128：专测 char 符号位与下标映射 */
    {
        unsigned char hi[600];
        int i;
        for (i = 0; i < 600; i++) hi[i] = (unsigned char)(128 + (i % 128));
        roundtrip("高位字节128-255", hi, sizeof hi);
    }

    /* 5 斐波那契频率：最坏码长，验证 uint64_t 码值不溢出 */
    {
        unsigned char fib[3000];
        size_t p = 0;
        size_t f1 = 1, f2 = 1;
        int sym = 0;
        while (p < sizeof fib && sym < 20) {
            size_t k = f1;
            size_t j;
            size_t t;
            for (j = 0; j < k && p < sizeof fib; j++) fib[p++] = (unsigned char)sym;
            t = f1 + f2; f1 = f2; f2 = t; sym++;
        }
        roundtrip("斐波那契频率(深树)", fib, p);
    }

    /* 6 中文 UTF-8：多字节序列按字节压缩，不应被破坏 */
    {
        const char *zh =
            "银杏道上人不多，阳光穿过树叶洒下来，坐了一下午都不腻。"
            "中午在食堂二楼吃了麻辣香锅，排队的人不少但翻台很快。"
            "图书馆前那排银杏全黄了，风一吹满地金叶，随手一拍就是壁纸。";
        roundtrip("中文UTF-8日记", (const unsigned char *)zh, strlen(zh));
    }

    /* 7 随机数据：均匀分布，接近 Huffman 的理论下界 */
    {
        unsigned char rnd[20000];
        size_t i;
        unsigned int seed = 12345;
        for (i = 0; i < sizeof rnd; i++) {
            seed = seed * 1103515245u + 12345u;
            rnd[i] = (unsigned char)((seed >> 16) & 0xFF);
        }
        roundtrip("随机二进制", rnd, sizeof rnd);
    }

    /* 8 畸形流：短于头部必须被拒绝，不得越界读 */
    {
        unsigned char tiny[4] = {1, 2, 3, 4};
        unsigned char *o = NULL;
        size_t ol = 0;
        if (huff_decode(tiny, sizeof tiny, &o, &ol) == 0) {
            printf("[FAIL] 畸形流未报错\n"); fails++;
        } else {
            printf("[ OK ] 畸形流被拒绝\n");
        }
    }

    /* 9 空输入编解码闭环：encode 后 decode 应得到 0 字节且成功 */
    {
        unsigned char *e = NULL, *d = NULL;
        size_t el = 0, dl = 0;
        if (huff_encode(NULL, 0, &e, &el) != 0) {
            printf("[FAIL] 空编码失败\n"); fails++;
        } else if (huff_decode(e, el, &d, &dl) != 0 || dl != 0) {
            printf("[FAIL] 空解码失败\n"); fails++;
        } else {
            printf("[ OK ] 空输入编解码闭环\n");
        }
        free(e); free(d);
    }

    printf(fails ? "\n=== 失败 %d 项 ===\n" : "\n=== 全部通过 ===\n", fails);
    return fails ? 1 : 0;
}
