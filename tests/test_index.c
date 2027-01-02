/* B2 倒排索引 + B3 手写 KMP/BM 与全文检索测试（含与暴力实现对拍）。 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "index.h"
#include "text_search.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); return 1; } \
} while (0)

/* ---------------- 通用小工具 ---------------- */

static int tok_is(const char *text, const char *const *expect, int en)
{
    char **terms = NULL;
    int n = 0;
    if (ii_tokenize(text, &terms, &n) != 0) {
        return 0;
    }
    int ok = (n == en);
    for (int i = 0; ok && i < en; ++i) {
        if (terms[i] == NULL || strcmp(terms[i], expect[i]) != 0) {
            ok = 0;
        }
    }
    for (int i = 0; i < n; ++i) {
        free(terms[i]);
    }
    free(terms);
    return ok;
}

static int has_id(const int *ids, int n, int id)
{
    for (int i = 0; i < n; ++i) {
        if (ids[i] == id) {
            return 1;
        }
    }
    return 0;
}

static int ids_equal(const int *a, int na, const int *b, int nb)
{
    if (na != nb) {
        return 0;
    }
    for (int i = 0; i < na; ++i) {
        if (a[i] != b[i]) {
            return 0;
        }
    }
    return 1;
}

/* 测试专用朴素匹配（允许用 strstr，业务代码禁用） */
static int naive_count(const char *text, const char *pat)
{
    int c = 0;
    const char *p = text;
    if (pat == NULL || pat[0] == '\0') {
        return 0;
    }
    while ((p = strstr(p, pat)) != NULL) {
        ++c;
        ++p;
    }
    return c;
}

/* ---------------- B2 切词 ---------------- */

static int test_tokenize(void)
{
    const char *e1[] = {"旅游", "游攻", "攻略"};
    CHECK(tok_is("旅游攻略", e1, 3), "chinese bigram");

    const char *e2[] = {"hello", "world", "2026", "旅游", "游2", "2年"};
    /* "旅游2026年"：旅游(+游2? 不，数字与汉字相邻不算 bigram) */
    (void)e2;
    const char *e2b[] = {"hello", "world", "旅游", "2026", "年"};
    CHECK(tok_is("Hello, World! 旅游2026年", e2b, 5), "mixed english/chinese");

    CHECK(tok_is("", NULL, 0), "empty string");
    CHECK(tok_is("，。！？ ...", NULL, 0), "pure punctuation");

    const char *e3[] = {"湖"};
    CHECK(tok_is("湖", e3, 1), "single chinese char");

    const char *e4[] = {"银杏", "大道"};
    CHECK(tok_is("银杏，大道", e4, 2), "punctuation splits bigram");

    const char *e5[] = {"ab", "ab", "c"};
    CHECK(tok_is("AB-ab-c", e5, 3), "english lower + split");

    /* UTF-8 被截断：非法尾部字节按分隔符处理，不崩溃 */
    const char *trunc = "旅游\xE6\x97";
    const char *e6[] = {"旅游"};
    CHECK(tok_is(trunc, e6, 1), "truncated utf8 tolerated");

    /* NULL 文本按空处理 */
    char **out = (char **)0x1;
    int n = -1;
    CHECK(ii_tokenize(NULL, &out, &n) == 0 && n == 0 && out == NULL, "null text");
    return 0;
}

/* ---------------- B2 倒排索引基础用例 ---------------- */

static int test_index_basic(void)
{
    InvertedIndex *ii = ii_create();
    CHECK(ii != NULL, "ii_create");
    CHECK(ii_doc_count(ii) == 0 && ii_term_count(ii) == 0, "empty index");

    const char *d1 = "今天去食堂吃饭，食堂人很多";
    const char *d2 = "图书馆旁边有食堂";
    const char *d3 = "银杏大道很漂亮";

    CHECK(ii_add_doc(ii, 1, d1) == 0, "add doc1");
    CHECK(ii_add_doc(ii, 2, d2) == 0, "add doc2");
    CHECK(ii_add_doc(ii, 3, d3) == 0, "add doc3");
    CHECK(ii_doc_count(ii) == 3, "doc count 3");
    CHECK(ii_term_count(ii) > 0, "term count > 0");
    CHECK(strcmp(ii_doc_text(ii, 1), d1) == 0, "doc text copy");
    CHECK(ii_doc_text(ii, 99) == NULL, "missing doc text NULL");

    int ids[16];
    const char *t_st[] = {"食堂"};
    int n = ii_candidates(ii, t_st, 1, 1, ids, 16);
    CHECK(n == 2 && ids[0] == 1 && ids[1] == 2, "食堂 -> {1,2}");

    const char *t_and[] = {"食堂", "图书馆"};
    n = ii_candidates(ii, t_and, 2, 1, ids, 16);
    CHECK(n == 1 && ids[0] == 2, "AND 食堂+图书馆 -> {2}");

    n = ii_candidates(ii, t_and, 2, 0, ids, 16);
    CHECK(n == 2 && ids[0] == 1 && ids[1] == 2, "OR 食堂+图书馆 -> {1,2}");

    const char *t_or3[] = {"食堂", "银杏"};
    n = ii_candidates(ii, t_or3, 2, 0, ids, 16);
    CHECK(n == 3 && ids[0] == 1 && ids[1] == 2 && ids[2] == 3, "OR 食堂+银杏 -> {1,2,3}");

    /* 多字关键词自动拆 bigram 求交："银杏大道" -> 银杏/杏大/大道 */
    const char *t_phrase[] = {"银杏大道"};
    n = ii_candidates(ii, t_phrase, 1, 1, ids, 16);
    CHECK(n == 1 && ids[0] == 3, "phrase 银杏大道 -> {3}");

    /* max 截断不越界 */
    int guard[2] = {-7, -7};
    n = ii_candidates(ii, t_or3, 2, 0, guard, 1);
    CHECK(n == 1 && guard[1] == -7, "max truncates safely");

    /* 空查询 */
    CHECK(ii_candidates(ii, t_st, 0, 1, ids, 16) == 0, "zero terms");
    const char *t_blank[] = {"   "};
    CHECK(ii_candidates(ii, t_blank, 1, 1, ids, 16) == 0, "blank term ignored");

    /* 添加整个类别词（不经正文切词） */
    CHECK(ii_add_term(ii, 10, "食堂") == 0, "add_term category");
    CHECK(ii_doc_count(ii) == 4, "add_term registers doc");
    CHECK(strcmp(ii_doc_text(ii, 10), "") == 0, "term-only doc text is empty string");
    n = ii_candidates(ii, t_st, 1, 1, ids, 16);
    CHECK(n == 3 && has_id(ids, n, 10), "category term candidate");

    /* 删除整词登记的文档 */
    CHECK(ii_remove_doc(ii, 10) == 0, "remove term-only doc");
    CHECK(ii_doc_count(ii) == 3, "doc count back to 3");
    n = ii_candidates(ii, t_st, 1, 1, ids, 16);
    CHECK(n == 2 && !has_id(ids, n, 10), "removed doc gone");
    CHECK(ii_remove_doc(ii, 999) < 0, "remove missing returns <0");

    /* 删除正文文档后不再命中 */
    CHECK(ii_remove_doc(ii, 1) == 0, "remove doc1");
    n = ii_candidates(ii, t_st, 1, 1, ids, 16);
    CHECK(n == 1 && ids[0] == 2, "doc1 removed from postings");
    CHECK(ii_doc_text(ii, 1) == NULL, "removed doc text NULL");

    /* 删除后再添加同 docid：重建成功且旧 posting 不残留 */
    CHECK(ii_add_doc(ii, 1, "只有银杏大道") == 0, "re-add doc1 new content");
    n = ii_candidates(ii, t_st, 1, 1, ids, 16);
    CHECK(n == 1 && ids[0] == 2, "old postings of doc1 cleaned");
    const char *t_yx[] = {"银杏"};
    n = ii_candidates(ii, t_yx, 1, 1, ids, 16);
    CHECK(n == 2 && ids[0] == 1 && ids[1] == 3, "doc1 new posting visible");

    /* 同 docid 重复 add_doc = 覆盖重建，不产生重复候选/tf 叠加 */
    CHECK(ii_add_doc(ii, 1, "银杏") == 0, "overwrite doc1");
    n = ii_candidates(ii, t_yx, 1, 1, ids, 16);
    CHECK(n == 2 && ids[0] == 1 && ids[1] == 3, "overwrite keeps single posting");
    CHECK(ii_doc_count(ii) == 3, "overwrite keeps doc count");

    /* 大 id / 稀疏 id 也正常 */
    CHECK(ii_add_doc(ii, 700000, "稀疏编号的食堂") == 0, "sparse big docid");
    n = ii_candidates(ii, t_st, 1, 1, ids, 16);
    CHECK(n == 2 && ids[0] == 2 && ids[1] == 700000, "big docid candidate");
    CHECK(ii_remove_doc(ii, 700000) == 0, "remove big docid");

    ii_free(ii);
    return 0;
}

/* ---------------- B2 文档增删压力 + 与朴素集合并行 ---------------- */

static int test_index_stress(void)
{
    enum { NDOC = 120 };
    static char docs[NDOC][96];
    static const char *words[5] = {"食堂", "图书馆", "银杏", "湖边", "操场"};
    InvertedIndex *ii = ii_create();
    CHECK(ii != NULL, "stress create");

    unsigned int seed = 12345u;
    for (int i = 0; i < NDOC; ++i) {
        docs[i][0] = '\0';
        seed = seed * 1103515245u + 12345u;
        int k = (int)((seed >> 16) % 4u) + 1;
        for (int j = 0; j < k; ++j) {
            seed = seed * 1103515245u + 12345u;
            strcat(docs[i], words[(seed >> 16) % 5u]);
            strcat(docs[i], "，");
        }
        CHECK(ii_add_doc(ii, i + 1, docs[i]) == 0, "stress add");
    }

    /* 删除偶数 id */
    for (int i = 0; i < NDOC; i += 2) {
        CHECK(ii_remove_doc(ii, i + 1) == 0, "stress remove");
    }
    CHECK(ii_doc_count(ii) == NDOC / 2, "stress doc count");

    /* 对每个词 / 每对词与朴素数组求交并对照 */
    for (int a = 0; a < 5; ++a) {
        int got[128];
        const char *t[1] = {words[a]};
        int ng = ii_candidates(ii, t, 1, 1, got, 128);
        int expect[128];
        int ne = 0;
        for (int i = 0; i < NDOC; ++i) {
            if ((i % 2) == 0) {
                continue;
            }
            if (strstr(docs[i], words[a]) != NULL) {
                expect[ne++] = i + 1;
            }
        }
        CHECK(ids_equal(got, ng, expect, ne), "stress single term vs naive");

        for (int b = a + 1; b < 5; ++b) {
            const char *t2[2] = {words[a], words[b]};
            for (int op = 0; op <= 1; ++op) {
                ng = ii_candidates(ii, t2, 2, op, got, 128);
                ne = 0;
                for (int i = 0; i < NDOC; ++i) {
                    if ((i % 2) == 0) {
                        continue;
                    }
                    int ha = strstr(docs[i], words[a]) != NULL;
                    int hb = strstr(docs[i], words[b]) != NULL;
                    if (op ? (ha && hb) : (ha || hb)) {
                        expect[ne++] = i + 1;
                    }
                }
                CHECK(ids_equal(got, ng, expect, ne), "stress two terms vs naive");
            }
        }
    }

    ii_free(ii);
    return 0;
}

/* ---------------- B3 KMP / BM 单模式匹配 ---------------- */

static int naive_positions(const char *text, const char *pat, int *pos, int max)
{
    int n = (int)strlen(text);
    int m = (int)strlen(pat);
    int c = 0;
    if (m == 0 || m > n) {
        return 0;
    }
    for (int i = 0; i + m <= n; ++i) {
        if (memcmp(text + i, pat, (size_t)m) == 0) {
            if (c < max) {
                pos[c] = i;
            }
            ++c;
        }
    }
    return c;
}

static int test_kmp_bm_basic(void)
{
    int pos[64];
    CHECK(kmp_find("aaaa", "aa", pos, 64) == 3, "kmp overlap count");
    CHECK(pos[0] == 0 && pos[1] == 1 && pos[2] == 2, "kmp overlap pos");
    CHECK(bm_find("aaaa", "aa", pos, 64) == 3, "bm overlap count");
    CHECK(pos[0] == 0 && pos[1] == 1 && pos[2] == 2, "bm overlap pos");

    /* 空模式 / 模式长于文本 / 单字符 */
    CHECK(kmp_find("abc", "", pos, 64) == 0, "kmp empty pat");
    CHECK(bm_find("abc", "", pos, 64) == 0, "bm empty pat");
    CHECK(kmp_find("ab", "abcd", pos, 64) == 0, "kmp pat longer");
    CHECK(bm_find("ab", "abcd", pos, 64) == 0, "bm pat longer");
    CHECK(kmp_find("banana", "a", pos, 64) == 3, "kmp single char");
    CHECK(bm_find("banana", "a", pos, 64) == 3, "bm single char");

    /* 经典例子 */
    CHECK(kmp_find("abababcabab", "abab", pos, 64) == 3, "kmp abababcabab");
    CHECK(pos[0] == 0 && pos[1] == 2 && pos[2] == 7, "kmp abababcabab pos");
    CHECK(bm_find("abababcabab", "abab", pos, 64) == 3, "bm abababcabab");
    CHECK(pos[0] == 0 && pos[1] == 2 && pos[2] == 7, "bm abababcabab pos");

    /* 中文 UTF-8：位置为字节偏移 */
    const char *zh = "银杏大道上的银杏大道";
    const char *pat = "银杏大道";
    int expect_pos = (int)strlen("银杏大道上的");
    CHECK(kmp_find(zh, pat, pos, 64) == 2, "kmp chinese count");
    CHECK(pos[0] == 0 && pos[1] == expect_pos, "kmp chinese byte pos");
    CHECK(bm_find(zh, pat, pos, 64) == 2, "bm chinese count");
    CHECK(pos[0] == 0 && pos[1] == expect_pos, "bm chinese byte pos");

    /* max 限制只写前 max 个位置，但返回真实总数 */
    int small[2] = {-1, -1};
    CHECK(kmp_find("aaaa", "aa", small, 1) == 3 && small[0] == 0 && small[1] == -1,
          "kmp max cap");
    CHECK(bm_find("aaaa", "aa", small, 1) == 3 && small[0] == 0 && small[1] == -1,
          "bm max cap");
    CHECK(kmp_find("abc", "a", NULL, 0) == 1, "kmp null out");
    return 0;
}

static int test_kmp_bm_random(void)
{
    const char *alpha = "ab";
    const char *alpha2 = "abcde123";
    unsigned int seed = 20270102u;
    char text[128];
    char pat[16];

    for (int tc = 0; tc < 1000; ++tc) {
        const char *al = (tc % 2 == 0) ? alpha : alpha2;
        int alen = (int)strlen(al);
        seed = seed * 1103515245u + 12345u;
        int tn = (int)((seed >> 16) % 61u);           /* 0..60 */
        for (int i = 0; i < tn; ++i) {
            seed = seed * 1103515245u + 12345u;
            text[i] = al[(seed >> 16) % (unsigned)alen];
        }
        text[tn] = '\0';
        seed = seed * 1103515245u + 12345u;
        int pn = (int)((seed >> 16) % 5u) + 1;        /* 1..5 */
        for (int i = 0; i < pn; ++i) {
            seed = seed * 1103515245u + 12345u;
            pat[i] = al[(seed >> 16) % (unsigned)alen];
        }
        pat[pn] = '\0';

        int ref_pos[128];
        int nr = naive_positions(text, pat, ref_pos, 128);

        /* 用 strstr 再交叉验证一遍（测试里允许） */
        int sr = naive_count(text, pat);
        CHECK(sr == nr, "naive vs strstr counts");

        int pk[128], pb[128];
        int nk = kmp_find(text, pat, pk, 128);
        int nb = bm_find(text, pat, pb, 128);
        CHECK(nk == nr, "kmp count vs naive");
        CHECK(nb == nr, "bm count vs naive");
        for (int i = 0; i < nr; ++i) {
            CHECK(pk[i] == ref_pos[i], "kmp pos vs naive");
            CHECK(pb[i] == ref_pos[i], "bm pos vs naive");
        }
    }
    return 0;
}

/* ---------------- B3 ts_query / ts_refine 对拍 ---------------- */

typedef struct {
    int id;
    char text[512];
} Doc;

static int brute_ts_query(const Doc *docs, int nd, const char *const *terms, int n_terms,
                          int op_and, int *out_ids, int *out_hits, int k)
{
    enum { MAXD = 128 };
    int ids[MAXD];
    int hits[MAXD];
    int n = 0;
    for (int i = 0; i < nd; ++i) {
        int sum = 0;
        int all = 1;
        int any = 0;
        for (int t = 0; t < n_terms; ++t) {
            int c = naive_count(docs[i].text, terms[t]);
            if (c > 0) {
                sum += c;
                any = 1;
            } else {
                all = 0;
            }
        }
        if ((op_and ? all : any) && sum > 0) {
            ids[n] = docs[i].id;
            hits[n] = sum;
            ++n;
        }
    }
    /* 冒泡：命中降序、同分 id 升序 */
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            int swap = (hits[j] > hits[i]) ||
                       (hits[j] == hits[i] && ids[j] < ids[i]);
            if (swap) {
                int ti = ids[i]; ids[i] = ids[j]; ids[j] = ti;
                int th = hits[i]; hits[i] = hits[j]; hits[j] = th;
            }
        }
    }
    int cnt = (k < n) ? k : n;
    if (k <= 0) {
        cnt = 0;
    }
    for (int i = 0; i < cnt; ++i) {
        out_ids[i] = ids[i];
        out_hits[i] = hits[i];
    }
    return cnt;
}

static int build_diary_corpus(Doc *docs)
{
    static const char *phr[10] = {
        "银杏大道", "图书馆", "食堂", "未名湖", "教学楼",
        "咖啡屋", "自行车道", "樱花小径", "体育馆", "观景台"
    };
    for (int i = 0; i < 50; ++i) {
        docs[i].id = i + 1;
        docs[i].text[0] = '\0';
        int k = (i % 4) + 2;
        for (int j = 0; j < k; ++j) {
            strcat(docs[i].text, phr[(i * 3 + j * 3) % 10]);
            strcat(docs[i].text, "，");
        }
        if (i % 4 == 0) {
            strcat(docs[i].text, "银杏大道的秋色正好，");
        }
        if (i % 7 == 0) {
            strcat(docs[i].text, "傍晚在观景台看日落，");
        }
    }
    /* 拼字误命中：三个 bigram 都在，但正文没有连续短语“银杏大道” */
    docs[50].id = 901;
    strcpy(docs[50].text, "银杏，杏大，大道");
    /* 英文大小写 */
    docs[51].id = 902;
    strcpy(docs[51].text, "Hello World Travel Guide");
    docs[52].id = 903;
    strcpy(docs[52].text, "欢迎来到 Travel 世界");
    return 53;
}

static int check_ts_case(const InvertedIndex *ii, const Doc *docs, int nd,
                         const char *const *terms, int n_terms, int op_and, int k)
{
    int gid[128], ghit[128], bid[128], bhit[128];
    int ng = ts_query(ii, terms, n_terms, op_and, gid, ghit, k);
    int nb = brute_ts_query(docs, nd, terms, n_terms, op_and, bid, bhit, k);
    if (ng != nb) {
        printf("  [ts mismatch] n_terms=%d op_and=%d k=%d ng=%d nb=%d\n",
               n_terms, op_and, k, ng, nb);
        return 0;
    }
    for (int i = 0; i < ng; ++i) {
        if (gid[i] != bid[i] || ghit[i] != bhit[i]) {
            printf("  [ts mismatch] i=%d got(%d,%d) want(%d,%d)\n",
                   i, gid[i], ghit[i], bid[i], bhit[i]);
            return 0;
        }
    }
    return 1;
}

static int test_ts_query_vs_brute(void)
{
    Doc docs[64];
    int nd = build_diary_corpus(docs);

    InvertedIndex *ii = ii_create();
    CHECK(ii != NULL, "ts create");
    for (int i = 0; i < nd; ++i) {
        CHECK(ii_add_doc(ii, docs[i].id, docs[i].text) == 0, "ts add doc");
    }
    CHECK(ii_doc_count(ii) == nd, "ts doc count");

    /* 拼字误命中：倒排候选包含 901，但全文检索必须由 KMP 拦掉 */
    int cand[128];
    const char *t_phrase[1] = {"银杏大道"};
    int nc = ii_candidates(ii, t_phrase, 1, 1, cand, 128);
    CHECK(has_id(cand, nc, 901), "false positive candidate present");
    int gid[128], ghit[128];
    int ng = ts_query(ii, t_phrase, 1, 1, gid, ghit, 128);
    CHECK(ng > 0 && !has_id(gid, ng, 901), "ts_query filters false positive");

    const char *q1[] = {"银杏大道"};
    CHECK(check_ts_case(ii, docs, nd, q1, 1, 1, 10), "ts 银杏大道 k=10");
    CHECK(check_ts_case(ii, docs, nd, q1, 1, 1, 100), "ts 银杏大道 k=100");
    CHECK(check_ts_case(ii, docs, nd, q1, 1, 1, 3), "ts 银杏大道 k=3");

    const char *q2[] = {"图书馆"};
    CHECK(check_ts_case(ii, docs, nd, q2, 1, 1, 128), "ts 图书馆 all");

    const char *q3[] = {"图书馆", "食堂"};
    CHECK(check_ts_case(ii, docs, nd, q3, 2, 1, 10), "ts AND 图书馆+食堂");
    CHECK(check_ts_case(ii, docs, nd, q3, 2, 0, 10), "ts OR 图书馆+食堂");

    const char *q4[] = {"银杏大道", "图书馆"};
    CHECK(check_ts_case(ii, docs, nd, q4, 2, 1, 10), "ts AND 银杏大道+图书馆");
    CHECK(check_ts_case(ii, docs, nd, q4, 2, 0, 7), "ts OR 银杏大道+图书馆");

    const char *q5[] = {"未名湖", "自行车道"};
    CHECK(check_ts_case(ii, docs, nd, q5, 2, 0, 128), "ts OR 未名湖+自行车道");

    /* 边界：k<=0、无命中、空词 */
    CHECK(ts_query(ii, q1, 1, 1, gid, ghit, 0) == 0, "ts k=0");
    const char *qmiss[] = {"不存在的词"};
    CHECK(ts_query(ii, qmiss, 1, 1, gid, ghit, 10) == 0, "ts no hit");
    CHECK(ts_query(ii, q1, 0, 1, gid, ghit, 10) == 0, "ts zero terms");

    /* 英文大小写不敏感（索引小写，查 HELLO / travel 都能中） */
    const char *qen1[] = {"HELLO"};
    ng = ts_query(ii, qen1, 1, 1, gid, ghit, 10);
    CHECK(ng == 1 && gid[0] == 902, "english case-insensitive HELLO");
    const char *qen2[] = {"travel"};
    ng = ts_query(ii, qen2, 1, 1, gid, ghit, 10);
    CHECK(ng == 2 && gid[0] == 902 && gid[1] == 903, "english lowercase hit two docs");

    /* ts_refine：在结果集中继续查（只保留正文真正命中 term 的，保持原序） */
    const char *base[] = {"银杏大道"};
    ng = ts_query(ii, base, 1, 1, gid, ghit, 128);
    CHECK(ng > 0, "refine base non-empty");
    int rid[128];
    int nr = ts_refine(ii, gid, ng, "大道", rid);
    int expect = 0;
    for (int i = 0; i < ng; ++i) {
        if (naive_count(ii_doc_text(ii, gid[i]), "大道") > 0) {
            CHECK(rid[expect] == gid[i], "refine keeps order");
            ++expect;
        }
    }
    CHECK(nr == expect && nr > 0, "refine count matches naive");

    /* 删掉一篇后 ts_query 同步失效 */
    CHECK(ii_remove_doc(ii, docs[0].id) == 0, "remove diary doc");
    ng = ts_query(ii, q1, 1, 1, gid, ghit, 128);
    CHECK(!has_id(gid, ng, docs[0].id), "removed doc absent from ts_query");

    ii_free(ii);
    return 0;
}

/* ---------------- 耗时对比：倒排 + KMP vs 逐篇 strstr ---------------- */

static int test_search_timing(void)
{
    Doc docs[64];
    int nd = build_diary_corpus(docs);
    InvertedIndex *ii = ii_create();
    CHECK(ii != NULL, "timing create");
    for (int i = 0; i < nd; ++i) {
        CHECK(ii_add_doc(ii, docs[i].id, docs[i].text) == 0, "timing add");
    }

    const char *q[] = {"银杏大道"};
    int ids[64], hits[64];
    const int REPS = 3000;
    clock_t t0 = clock();
    int total = 0;
    for (int r = 0; r < REPS; ++r) {
        total += ts_query(ii, q, 1, 1, ids, hits, 10);
    }
    clock_t t1 = clock();

    volatile int sinksum = 0;
    clock_t t2 = clock();
    for (int r = 0; r < REPS; ++r) {
        sinksum = 0;
        for (int i = 0; i < nd; ++i) {
            sinksum += naive_count(docs[i].text, "银杏大道");
        }
    }
    clock_t t3 = clock();
    (void)sinksum;

    double ms_inv = 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC;
    double ms_scan = 1000.0 * (double)(t3 - t2) / CLOCKS_PER_SEC;
    printf("[bench] %d docs, query=银杏大道, %d reps: inv+KMP=%.2f ms (%.3f ms/query), strstr full scan=%.2f ms (%.3f ms/query), total=%d\n",
           nd, REPS, ms_inv, ms_inv / REPS, ms_scan, ms_scan / REPS, total);

    ii_free(ii);
    return 0;
}

/* 规模扩大后的对照：稀有景点关键词只出现在约 2% 的日记里（贴近真实景区专名） */
static void timing_scaled(int ndocs, int reps)
{
    char **texts = (char **)malloc((size_t)ndocs * sizeof(char *));
    InvertedIndex *ii = ii_create();
    if (texts == NULL || ii == NULL) {
        free(texts);
        ii_free(ii);
        return;
    }
    int with_kw = 0;
    for (int i = 0; i < ndocs; ++i) {
        char buf[768];
        snprintf(buf, sizeof(buf),
                 "第%d篇游记：今天天气不错，从学校正门出发，先去了图书馆和食堂，"
                 "又绕着未名湖走了半圈，路过教学楼与体育馆，在咖啡屋坐了一会儿，"
                 "傍晚沿着自行车道回宿舍，整体体验很好。", i + 1);
        if (i % 50 == 0) {
            strcat(buf, "秋天一定要去银杏大道走走，银杏大道的落叶非常漂亮，银杏大道人不算多。");
            ++with_kw;
        }
        texts[i] = (char *)malloc(strlen(buf) + 1);
        if (texts[i] == NULL) {
            for (int j = 0; j < i; ++j) free(texts[j]);
            free(texts);
            ii_free(ii);
            return;
        }
        strcpy(texts[i], buf);
        ii_add_doc(ii, i + 1, texts[i]);
    }

    const char *q[] = {"银杏大道"};
    int ids[16], hits[16];
    const int kw_reps = reps;

    clock_t a = clock();
    int total = 0;
    for (int r = 0; r < kw_reps; ++r) {
        total += ts_query(ii, q, 1, 1, ids, hits, 10);
    }
    clock_t b = clock();

    volatile int sinksum = 0;
    clock_t c = clock();
    for (int r = 0; r < kw_reps; ++r) {
        sinksum = 0;
        for (int i = 0; i < ndocs; ++i) {
            sinksum += naive_count(texts[i], "银杏大道");
        }
    }
    clock_t d = clock();
    (void)sinksum;

    double us_inv = 1e6 * (double)(b - a) / CLOCKS_PER_SEC / kw_reps;
    double us_scan = 1e6 * (double)(d - c) / CLOCKS_PER_SEC / kw_reps;
    printf("[bench-scaled] docs=%d (kw in %d docs), query=银杏大道: inv+KMP=%.1f us/query, "
           "strstr scan=%.1f us/query, speedup=%.2fx\n",
           ndocs, with_kw, us_inv, us_scan, us_scan / us_inv);

    for (int i = 0; i < ndocs; ++i) {
        free(texts[i]);
    }
    free(texts);
    ii_free(ii);
}

/* 100 篇 vs 1000 篇：稀有词候选查询耗时不应随总文档数线性增长 */
static int timing_candidate_n(int ndocs, int reps)
{
    InvertedIndex *ii = ii_create();
    if (ii == NULL) {
        return -1;
    }
    char buf[512];
    for (int i = 0; i < ndocs; ++i) {
        strcpy(buf, "校园游记记录了食堂图书馆教学楼操场湖边风景，");
        if (i == 0) {
            strcat(buf, "独特景点非常少见");
        }
        if (ii_add_doc(ii, i + 1, buf) != 0) {
            ii_free(ii);
            return -1;
        }
    }
    const char *q[] = {"独特景点"};
    int out[16];
    clock_t t0 = clock();
    long sum = 0;
    for (int r = 0; r < reps; ++r) {
        sum += ii_candidates(ii, q, 1, 1, out, 16);
    }
    clock_t t1 = clock();
    double ms = 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC;
    printf("[bench] docs=%4d rare-term candidates x%d: %.2f ms (%.3f ms/query), hits total=%ld\n",
           ndocs, reps, ms, ms / reps, sum);
    ii_free(ii);
    return 0;
}

/* 边界：超长正文（> 64 KB）、纯标点查询、删空再查 */
static int test_long_text_and_edges(void)
{
    enum { REPS = 20000 };
    const char *chunk = "旅游攻略，";
    size_t clen = strlen(chunk);
    size_t total = clen * (size_t)REPS;
    CHECK(total > 65536, "long text exceeds 64KB");
    char *big = (char *)malloc(total + 1);
    CHECK(big != NULL, "alloc long text");
    for (int i = 0; i < REPS; ++i) {
        memcpy(big + (size_t)i * clen, chunk, clen);
    }
    big[total] = '\0';

    InvertedIndex *ii = ii_create();
    CHECK(ii != NULL, "long create");
    CHECK(ii_add_doc(ii, 5000, big) == 0, "add 300KB doc");
    int ids[8];
    const char *q1[] = {"旅游"};
    CHECK(ii_candidates(ii, q1, 1, 1, ids, 8) == 1 && ids[0] == 5000, "long doc candidate");

    const char *q2[] = {"旅游攻略"};
    int hits[4];
    int ng = ts_query(ii, q2, 1, 1, ids, hits, 4);
    CHECK(ng == 1 && ids[0] == 5000 && hits[0] == REPS, "long doc KMP hit count");

    /* 纯标点 / 空白查询不命中也不崩 */
    const char *q3[] = {"，。！？"};
    CHECK(ii_candidates(ii, q3, 1, 1, ids, 8) == 0, "punct query no candidates");
    CHECK(ts_query(ii, q3, 1, 1, ids, hits, 4) == 0, "punct query no hits");

    CHECK(ii_remove_doc(ii, 5000) == 0, "remove long doc");
    CHECK(ii_doc_count(ii) == 0 && ii_term_count(ii) == 0, "all terms cleaned after remove");
    CHECK(ii_candidates(ii, q1, 1, 1, ids, 8) == 0, "no candidate after remove");
    ii_free(ii);
    free(big);
    return 0;
}

/* ---------------- 入口 ---------------- */

int main(void)
{
    int (*tests[])(void) = {
        test_tokenize,
        test_index_basic,
        test_index_stress,
        test_kmp_bm_basic,
        test_kmp_bm_random,
        test_ts_query_vs_brute,
        test_long_text_and_edges,
        test_search_timing
    };
    const char *names[] = {
        "B2 ii_tokenize",
        "B2 inverted index basic",
        "B2 stress vs naive",
        "B3 kmp/bm basic",
        "B3 kmp/bm 1000 random vs naive",
        "B3 ts_query/ts_refine vs brute",
        "B6 long text & edges",
        "B3 search timing"
    };
    int nt = (int)(sizeof(tests) / sizeof(tests[0]));
    for (int i = 0; i < nt; ++i) {
        if (tests[i]() != 0) {
            printf("[test_index] FAILED at: %s\n", names[i]);
            return 1;
        }
        printf("[test_index] PASS: %s\n", names[i]);
    }
    if (timing_candidate_n(100, 20000) != 0 || timing_candidate_n(1000, 20000) != 0) {
        printf("[test_index] FAILED at candidate timing\n");
        return 1;
    }
    timing_scaled(500, 200);
    timing_scaled(2000, 60);
    timing_scaled(5000, 25);
    printf("[test_index] all B2/B3 cases passed.\n");
    return 0;
}
