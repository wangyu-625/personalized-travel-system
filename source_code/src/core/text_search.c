/*
 * text_search.c —— B3 手写 KMP/BM + 全文检索
 * 任务书：B-哈希-检索-TopK.md §B3
 * commit: feat(search): 手写 KMP/BM 与全文检索
 *
 * 红线：禁止 strstr/memmem；ts_query 的排序也不能调 qsort，
 *       这里用容量 k 的手写小顶堆做部分选择（O(c log k)）。
 */
#include "text_search.h"

#include <stdlib.h>
#include <string.h>

/* =====================================================================
 * 单模式匹配 1：KMP
 *   lps[i] = pat[0..i] 的最长真前缀（同时也是后缀）长度
 *   失配时模式指针按 lps 回退，主串指针不回退 → 最坏 O(n + m)
 * ===================================================================== */

static void build_lps(const char *pat, int m, int *lps)
{
    lps[0] = 0;
    for (int i = 1, len = 0; i < m; ++i) {
        while (len > 0 && pat[i] != pat[len]) {
            len = lps[len - 1];
        }
        if (pat[i] == pat[len]) {
            ++len;
        }
        lps[i] = len;
    }
}

/* 用已建好的 lps 前缀表统计命中次数；out_pos 可为 NULL */
static int kmp_count_pre(const char *text, const char *pat, int m, const int *lps,
                         int *out_pos, int max)
{
    int n = (int)strlen(text);
    if (m <= 0 || m > n) {
        return 0;
    }
    int count = 0;
    for (int i = 0, j = 0; i < n; ++i) {
        while (j > 0 && text[i] != pat[j]) {
            j = lps[j - 1];
        }
        if (text[i] == pat[j]) {
            ++j;
        }
        if (j == m) {
            if (out_pos != NULL && max > 0 && count < max) {
                out_pos[count] = i - m + 1;
            }
            ++count;
            j = lps[j - 1];   /* 允许重叠命中 */
        }
    }
    return count;
}

int kmp_find(const char *text, const char *pat, int *out_pos, int max)
{
    if (text == NULL || pat == NULL || pat[0] == '\0') {
        return 0;
    }
    int m = (int)strlen(pat);
    int n = (int)strlen(text);
    if (m > n) {
        return 0;
    }
    int *lps = (int *)malloc((size_t)m * sizeof(int));
    if (lps == NULL) {
        return 0;
    }
    build_lps(pat, m, lps);
    int count = kmp_count_pre(text, pat, m, lps, out_pos, max);
    free(lps);
    return count;
}

/* =====================================================================
 * 单模式匹配 2：BM（坏字符规则）
 *   bc[c] = 字符 c 在模式中最右一次出现的下标（未出现为 -1）
 *   从右向左比较；失配时右移 max(1, j - bc[text[i+j]])
 *   最好 O(n/m)，最坏 O(n·m)（仅坏字符规则时）
 * ===================================================================== */

int bm_find(const char *text, const char *pat, int *out_pos, int max)
{
    if (text == NULL || pat == NULL || pat[0] == '\0') {
        return 0;
    }
    int n = (int)strlen(text);
    int m = (int)strlen(pat);
    if (m > n) {
        return 0;
    }

    int bc[256];
    for (int c = 0; c < 256; ++c) {
        bc[c] = -1;
    }
    for (int i = 0; i < m; ++i) {
        bc[(unsigned char)pat[i]] = i;
    }

    int count = 0;
    int i = 0;
    while (i <= n - m) {
        int j = m - 1;
        while (j >= 0 && text[i + j] == pat[j]) {
            --j;
        }
        if (j < 0) {
            if (out_pos != NULL && max > 0 && count < max) {
                out_pos[count] = i;
            }
            ++count;
            /* 命中后右移至少 1，保证重叠命中也能被找到 */
            int shift = m - 1 - bc[(unsigned char)text[i + m - 1]];
            if (shift < 1) {
                shift = 1;
            }
            i += shift;
        } else {
            int shift = j - bc[(unsigned char)text[i + j]];
            if (shift < 1) {
                shift = 1;
            }
            i += shift;
        }
    }
    return count;
}

/* 英文入索引时统一小写，检索确认也按 ASCII 大小写不敏感处理；
   无大写字母时返回 NULL（直接复用原串，不额外分配）。 */
static char *lower_dup_if_needed(const char *s)
{
    int has_upper = 0;
    for (const char *p = s; *p != '\0'; ++p) {
        if (*p >= 'A' && *p <= 'Z') {
            has_upper = 1;
            break;
        }
    }
    if (!has_upper) {
        return NULL;
    }
    size_t len = strlen(s);
    char *out = (char *)malloc(len + 1);
    if (out == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < len; ++i) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        out[i] = c;
    }
    out[len] = '\0';
    return out;
}

/* =====================================================================
 * 全文检索：候选 → 正文复核计数 → 手写小顶堆取前 k
 * ===================================================================== */

typedef struct {
    int docid;
    int hits;
} Hit;

/* “更差”排在堆顶：命中数少者差；命中数相同 docid 大者差 */
static int hit_before(Hit a, Hit b)
{
    if (a.hits != b.hits) {
        return a.hits < b.hits;
    }
    return a.docid > b.docid;
}

static void hit_sift_up(Hit *h, int i)
{
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (!hit_before(h[i], h[parent])) {
            break;
        }
        Hit tmp = h[i];
        h[i] = h[parent];
        h[parent] = tmp;
        i = parent;
    }
}

static void hit_sift_down(Hit *h, int n, int i)
{
    for (;;) {
        int l = i * 2 + 1;
        int r = l + 1;
        int smallest = i;
        if (l < n && hit_before(h[l], h[smallest])) {
            smallest = l;
        }
        if (r < n && hit_before(h[r], h[smallest])) {
            smallest = r;
        }
        if (smallest == i) {
            break;
        }
        Hit tmp = h[i];
        h[i] = h[smallest];
        h[smallest] = tmp;
        i = smallest;
    }
}

static Hit hit_pop(Hit *h, int *n)
{
    Hit top = h[0];
    --(*n);
    if (*n > 0) {
        h[0] = h[*n];
        hit_sift_down(h, *n, 0);
    }
    return top;
}

int ts_query(const InvertedIndex *ii, const char *const *terms, int n_terms,
             int op_and, int *out_ids, int *out_hits, int k)
{
    if (ii == NULL || terms == NULL || n_terms <= 0 || out_ids == NULL || k <= 0) {
        return 0;
    }
    int cand_cap = ii_doc_count(ii);
    if (cand_cap <= 0) {
        return 0;
    }

    int *cand = (int *)malloc((size_t)cand_cap * sizeof(int));
    if (cand == NULL) {
        return 0;
    }
    int ncand = ii_candidates(ii, terms, n_terms, op_and, cand, cand_cap);
    if (ncand <= 0) {
        free(cand);
        return 0;
    }

    int heap_cap = (k < ncand) ? k : ncand;
    Hit *heap = (Hit *)malloc((size_t)heap_cap * sizeof(Hit));
    char **lterms = (char **)calloc((size_t)n_terms, sizeof(char *));
    int *plen = (int *)calloc((size_t)n_terms, sizeof(int));
    int **plps = (int **)calloc((size_t)n_terms, sizeof(int *));
    if (heap == NULL || lterms == NULL || plen == NULL || plps == NULL) {
        free(heap);
        free(lterms);
        free(plen);
        free(plps);
        free(cand);
        return 0;
    }
    for (int t = 0; t < n_terms; ++t) {
        if (terms[t] == NULL || terms[t][0] == '\0') {
            continue;
        }
        lterms[t] = lower_dup_if_needed(terms[t]);
        const char *needle = (lterms[t] != NULL) ? lterms[t] : terms[t];
        plen[t] = (int)strlen(needle);
        plps[t] = (int *)malloc((size_t)plen[t] * sizeof(int));
        if (plps[t] != NULL) {
            build_lps(needle, plen[t], plps[t]);
        }
    }
    /* 仅当任一关键词含 ASCII 字母时才需要做正文小写化，纯中文查询省掉一次全文扫描 */
    int need_ci = 0;
    for (int t = 0; t < n_terms; ++t) {
        if (terms[t] == NULL) {
            continue;
        }
        for (const char *p = terms[t]; *p != '\0'; ++p) {
            if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')) {
                need_ci = 1;
                break;
            }
        }
        if (need_ci) {
            break;
        }
    }
    int nheap = 0;

    for (int i = 0; i < ncand; ++i) {
        const char *text = ii_doc_text(ii, cand[i]);
        if (text == NULL) {
            continue;
        }
        char *ltext = need_ci ? lower_dup_if_needed(text) : NULL;
        const char *hay = (ltext != NULL) ? ltext : text;
        int hits = 0;
        int ok = 1;
        for (int t = 0; t < n_terms; ++t) {
            if (plen[t] <= 0 || plps[t] == NULL) {
                continue;
            }
            const char *needle = (lterms[t] != NULL) ? lterms[t] : terms[t];
            /* bigram 倒排只保证“字都出现过”，这里用 KMP 在正文上真正确认短语 */
            int c = kmp_count_pre(hay, needle, plen[t], plps[t], NULL, 0);
            if (c > 0) {
                hits += c;
            } else if (op_and) {
                ok = 0;
                break;
            }
        }
        free(ltext);
        if (!ok || hits <= 0) {
            continue;
        }

        Hit cur;
        cur.docid = cand[i];
        cur.hits = hits;
        if (nheap < heap_cap) {
            heap[nheap] = cur;
            hit_sift_up(heap, nheap);
            ++nheap;
        } else if (hit_before(heap[0], cur)) {
            /* cur 比堆顶（当前保留的最差者）更好 → 替换堆顶 */
            heap[0] = cur;
            hit_sift_down(heap, nheap, 0);
        }
    }
    free(cand);
    for (int t = 0; t < n_terms; ++t) {
        free(lterms[t]);
        free(plps[t]);
    }
    free(lterms);
    free(plen);
    free(plps);

    if (nheap == 0) {
        free(heap);
        return 0;
    }

    Hit *ordered = (Hit *)malloc((size_t)nheap * sizeof(Hit));
    if (ordered == NULL) {
        free(heap);
        return 0;
    }
    int cnt = nheap;
    for (int i = 0; i < cnt; ++i) {
        ordered[i] = hit_pop(heap, &nheap);   /* 最差 → 最好 */
    }
    free(heap);

    for (int i = 0; i < cnt; ++i) {
        Hit h = ordered[cnt - 1 - i];
        out_ids[i] = h.docid;
        if (out_hits != NULL) {
            out_hits[i] = h.hits;
        }
    }
    free(ordered);
    return cnt;
}

int ts_refine(const InvertedIndex *ii, const int *cur_ids, int cur_n,
              const char *term, int *out_ids)
{
    if (ii == NULL || cur_ids == NULL || cur_n <= 0 || out_ids == NULL ||
        term == NULL || term[0] == '\0') {
        return 0;
    }
    char *lterm = lower_dup_if_needed(term);
    const char *needle = (lterm != NULL) ? lterm : term;
    int m = (int)strlen(needle);
    int *lps = (int *)malloc((size_t)m * sizeof(int));
    int kept = 0;
    if (lps != NULL) {
        build_lps(needle, m, lps);
        for (int i = 0; i < cur_n; ++i) {
            const char *text = ii_doc_text(ii, cur_ids[i]);
            if (text == NULL) {
                continue;
            }
            char *ltext = lower_dup_if_needed(text);
            const char *hay = (ltext != NULL) ? ltext : text;
            if (kmp_count_pre(hay, needle, m, lps, NULL, 0) > 0) {
                out_ids[kept++] = cur_ids[i];
            }
            free(ltext);
        }
        free(lps);
    }
    free(lterm);
    return kept;
}
