/*
 * index.c —— B1 拉链哈希表 + B2 倒排索引
 * 任务书：B-哈希-检索-TopK.md
 */
#include "index.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =====================================================================
 * B1 拉链哈希表：桶内单链表，允许同名多值
 * ===================================================================== */

typedef struct HNode {
    char *key;
    int value;
    struct HNode *next;
} HNode;

struct HashMap {
    HNode **buckets;
    int cap;
    int size;
};

static unsigned int ht_djb2(const char *key)
{
    unsigned int h = 5381u;
    while (*key != '\0') {
        h = h * 33u ^ (unsigned char)(*key);
        ++key;
    }
    return h;
}

static int ht_rehash(HashMap *m)
{
    int new_cap = m->cap * 2;
    HNode **new_buckets = (HNode **)calloc((size_t)new_cap, sizeof(HNode *));
    if (new_buckets == NULL) {
        return -1;
    }

    for (int i = 0; i < m->cap; ++i) {
        HNode *p = m->buckets[i];
        while (p != NULL) {
            HNode *next = p->next;
            int idx = (int)(ht_djb2(p->key) % (unsigned)new_cap);
            p->next = new_buckets[idx];
            new_buckets[idx] = p;
            p = next;
        }
    }

    free(m->buckets);
    m->buckets = new_buckets;
    m->cap = new_cap;
    return 0;
}

HashMap *ht_create(int bucket_cap)
{
    if (bucket_cap <= 0) {
        bucket_cap = 1024;
    }

    HashMap *m = (HashMap *)malloc(sizeof(HashMap));
    if (m == NULL) {
        return NULL;
    }

    m->cap = bucket_cap;
    m->size = 0;
    m->buckets = (HNode **)calloc((size_t)bucket_cap, sizeof(HNode *));
    if (m->buckets == NULL) {
        free(m);
        return NULL;
    }
    return m;
}

int ht_put(HashMap *m, const char *key, int value)
{
    if (m == NULL || key == NULL) {
        return -1;
    }

    int idx = (int)(ht_djb2(key) % (unsigned)m->cap);

    int existed = 0;
    for (HNode *p = m->buckets[idx]; p != NULL; p = p->next) {
        if (strcmp(p->key, key) == 0) {
            existed = 1;
            break;
        }
    }

    HNode *node = (HNode *)malloc(sizeof(HNode));
    if (node == NULL) {
        return -1;
    }

    size_t len = strlen(key) + 1;
    node->key = (char *)malloc(len);
    if (node->key == NULL) {
        free(node);
        return -1;
    }
    memcpy(node->key, key, len);
    node->value = value;

    node->next = m->buckets[idx];
    m->buckets[idx] = node;
    ++m->size;

    if (m->size * 4 > m->cap * 3) {
        (void)ht_rehash(m);
    }

    return existed ? 0 : 1;
}

int ht_get(const HashMap *m, const char *key, int *out, int max)
{
    if (m == NULL || key == NULL || out == NULL || max <= 0) {
        return 0;
    }

    int idx = (int)(ht_djb2(key) % (unsigned)m->cap);
    int written = 0;

    for (const HNode *p = m->buckets[idx]; p != NULL; p = p->next) {
        if (strcmp(p->key, key) == 0 && written < max) {
            out[written++] = p->value;
        }
    }
    return written;
}

int ht_remove(HashMap *m, const char *key, int value)
{
    if (m == NULL || key == NULL) {
        return -1;
    }

    int idx = (int)(ht_djb2(key) % (unsigned)m->cap);
    HNode *cur = m->buckets[idx];
    HNode *prev = NULL;

    while (cur != NULL) {
        if (strcmp(cur->key, key) == 0 && cur->value == value) {
            if (prev == NULL) {
                m->buckets[idx] = cur->next;
            } else {
                prev->next = cur->next;
            }
            free(cur->key);
            free(cur);
            --m->size;
            return 1;
        }
        prev = cur;
        cur = cur->next;
    }

    return 0;
}

int ht_count(const HashMap *m)
{
    return (m == NULL) ? 0 : m->size;
}

void ht_free(HashMap *m)
{
    if (m == NULL) {
        return;
    }

    for (int i = 0; i < m->cap; ++i) {
        HNode *p = m->buckets[i];
        while (p != NULL) {
            HNode *next = p->next;
            free(p->key);
            free(p);
            p = next;
        }
    }

    free(m->buckets);
    free(m);
}

/* =====================================================================
 * B2 倒排索引：term -> posting(doc_slot, tf)，并保存正文副本
 * 设计说明见 document/模块设计-B.md §2
 * ===================================================================== */

typedef struct Posting {
    int doc_slot;              /* docs[] 下标；docid 由 docs[doc_slot].docid 取得 */
    int tf;                    /* 该词在本篇正文中的出现次数 */
    struct Posting *next;
} Posting;

typedef struct TermEntry {
    char *term;                /* NULL = 空洞（词条已删，槽位可复用） */
    int df;                    /* 含该词的文档数（posting 链表长度） */
    Posting *posts;
} TermEntry;

typedef struct DocEntry {
    int docid;
    char *text;                /* 正文副本；NULL 表示仅经 ii_add_term 登记、无正文 */
    int text_len;              /* 正文字节数 */
    int doc_tokens;            /* 切词个数（文档长度，留给 TF-IDF 改进） */
    int active;
} DocEntry;

struct InvertedIndex {
    HashMap *dict;             /* term -> terms[] 下标 */
    TermEntry *terms;
    int term_n;                /* 已用槽位上限（含空洞） */
    int term_cap;
    int term_live;             /* 有效词条数 */
    int *free_terms;
    int free_term_n;
    int free_term_cap;

    HashMap *doc_map;          /* docid 十进制字符串 -> docs[] 下标 */
    DocEntry *docs;
    int doc_n;                 /* 已用槽位上限（含空洞） */
    int doc_cap;
    int doc_live;
    int *free_docs;
    int free_doc_n;
    int free_doc_cap;

    /* 查询期暂存区：只增不缩；计数在每次查询结束前按 touched 表清零，
       因此单次查询代价只与命中的 posting 数有关，不做 O(doc_n) 全表清零。 */
    int *cnt_kw;
    int *cnt_sub;
    int *touched_kw;
    int *touched_sub;
    int scratch_cap;
};

/* ---------------- 小工具 ---------------- */

static char *dup_str(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = (char *)malloc(n);
    if (p != NULL) {
        memcpy(p, s, n);
    }
    return p;
}

static int push_idx(int **arr, int *n, int *cap, int v)
{
    if (*n == *cap) {
        int nc = (*cap > 0) ? (*cap * 2) : 16;
        int *na = (int *)realloc(*arr, (size_t)nc * sizeof(int));
        if (na == NULL) {
            return -1;
        }
        *arr = na;
        *cap = nc;
    }
    (*arr)[(*n)++] = v;
    return 0;
}

/* UTF-8 解码：成功返回字节数并写 *out_cp；非法/截断序列返回 0 */
static int utf8_decode(const unsigned char *s, int *out_cp)
{
    unsigned char c = s[0];
    if (c < 0x80) {
        *out_cp = c;
        return 1;
    }
    if ((c & 0xE0) == 0xC0) {
        if ((s[1] & 0xC0) != 0x80) {
            return 0;
        }
        int cp = ((c & 0x1F) << 6) | (s[1] & 0x3F);
        if (cp < 0x80) {
            return 0;
        }
        *out_cp = cp;
        return 2;
    }
    if ((c & 0xF0) == 0xE0) {
        if ((s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80) {
            return 0;
        }
        int cp = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        if (cp < 0x800) {
            return 0;
        }
        *out_cp = cp;
        return 3;
    }
    if ((c & 0xF8) == 0xF0) {
        if ((s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80 || (s[3] & 0xC0) != 0x80) {
            return 0;
        }
        int cp = ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) |
                 ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        if (cp < 0x10000 || cp > 0x10FFFF) {
            return 0;
        }
        *out_cp = cp;
        return 4;
    }
    return 0;
}

static int is_ascii_alnum(int cp)
{
    return (cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'z') ||
           (cp >= 'A' && cp <= 'Z');
}

/* 全角/CJK 标点（、。「」…）不算汉字，作分隔符 */
static int is_wide_punct(int cp)
{
    if (cp >= 0x3000 && cp <= 0x303F) {
        return 1;
    }
    if (cp >= 0xFF00 && cp <= 0xFF0F) {
        return 1;
    }
    if (cp >= 0xFF1A && cp <= 0xFF20) {
        return 1;
    }
    if (cp >= 0xFF3B && cp <= 0xFF40) {
        return 1;
    }
    if (cp >= 0xFF5B && cp <= 0xFF65) {
        return 1;
    }
    return 0;
}

/* CJK 表意文字/假名/谚文等宽字符按“汉字串”处理，相邻两字切 bigram */
static int is_cjk_letter(int cp)
{
    return cp >= 0x2E80 && !is_wide_punct(cp);
}

/* ---------------- 切词 ---------------- */

typedef struct {
    char **items;
    int n;
    int cap;
} TermList;

static void tl_free(TermList *tl)
{
    for (int i = 0; i < tl->n; ++i) {
        free(tl->items[i]);
    }
    free(tl->items);
    tl->items = NULL;
    tl->n = 0;
    tl->cap = 0;
}

static int tl_push(TermList *tl, const char *s, int len, int lower)
{
    if (tl->n == tl->cap) {
        int nc = (tl->cap > 0) ? tl->cap * 2 : 16;
        char **ni = (char **)realloc(tl->items, (size_t)nc * sizeof(char *));
        if (ni == NULL) {
            return -1;
        }
        tl->items = ni;
        tl->cap = nc;
    }
    char *copy = (char *)malloc((size_t)len + 1);
    if (copy == NULL) {
        return -1;
    }
    for (int i = 0; i < len; ++i) {
        char ch = s[i];
        if (lower && ch >= 'A' && ch <= 'Z') {
            ch = (char)(ch - 'A' + 'a');
        }
        copy[i] = ch;
    }
    copy[len] = '\0';
    tl->items[tl->n++] = copy;
    return 0;
}

int ii_tokenize(const char *text, char ***out_terms, int *out_n)
{
    if (out_terms == NULL || out_n == NULL) {
        return -1;
    }
    *out_terms = NULL;
    *out_n = 0;
    if (text == NULL || text[0] == '\0') {
        return 0;
    }

    TermList tl = {NULL, 0, 0};
    const unsigned char *p = (const unsigned char *)text;
    const unsigned char *prev_cjk = NULL;
    const unsigned char *wstart = NULL;
    int prev_len = 0;
    int wlen = 0;
    int cjk_run = 0;   /* 当前连续汉字串长度：1 表示还只有一个字（未吐词） */

    while (*p != '\0') {
        int cp = -1;
        int len = utf8_decode(p, &cp);
        if (len <= 0) {
            len = 1;   /* 非法字节按分隔符跳过 */
            cp = -1;
        }

        if (cp >= 0 && is_ascii_alnum(cp)) {
            if (cjk_run > 0) {
                if (cjk_run == 1) {
                    if (tl_push(&tl, (const char *)prev_cjk, prev_len, 0) != 0) {
                        tl_free(&tl);
                        return -1;
                    }
                }
                cjk_run = 0;
                prev_cjk = NULL;
                prev_len = 0;
            }
            if (wstart == NULL) {
                wstart = p;
                wlen = 0;
            }
            wlen += len;
        } else if (cp >= 0 && is_cjk_letter(cp)) {
            if (wstart != NULL) {
                if (tl_push(&tl, (const char *)wstart, wlen, 1) != 0) {
                    tl_free(&tl);
                    return -1;
                }
                wstart = NULL;
                wlen = 0;
            }
            if (cjk_run == 0) {
                prev_cjk = p;
                prev_len = len;
                cjk_run = 1;
            } else {
                char buf[16];
                memcpy(buf, prev_cjk, (size_t)prev_len);
                memcpy(buf + prev_len, p, (size_t)len);
                if (tl_push(&tl, buf, prev_len + len, 0) != 0) {
                    tl_free(&tl);
                    return -1;
                }
                prev_cjk = p;
                prev_len = len;
                cjk_run++;
            }
        } else {
            if (wstart != NULL) {
                if (tl_push(&tl, (const char *)wstart, wlen, 1) != 0) {
                    tl_free(&tl);
                    return -1;
                }
                wstart = NULL;
                wlen = 0;
            }
            if (cjk_run > 0) {
                if (cjk_run == 1) {
                    if (tl_push(&tl, (const char *)prev_cjk, prev_len, 0) != 0) {
                        tl_free(&tl);
                        return -1;
                    }
                }
                cjk_run = 0;
                prev_cjk = NULL;
                prev_len = 0;
            }
        }
        p += len;
    }

    if (wstart != NULL) {
        if (tl_push(&tl, (const char *)wstart, wlen, 1) != 0) {
            tl_free(&tl);
            return -1;
        }
    }
    if (cjk_run == 1) {
        if (tl_push(&tl, (const char *)prev_cjk, prev_len, 0) != 0) {
            tl_free(&tl);
            return -1;
        }
    }

    *out_terms = tl.items;
    *out_n = tl.n;
    return 0;
}

/* 整词归一化：去掉首尾空白、ASCII 转小写。返回 malloc 串；空词返回 NULL */
static char *norm_copy(const char *s)
{
    if (s == NULL) {
        return NULL;
    }
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') {
        ++s;
    }
    int len = (int)strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\n' || s[len - 1] == '\r')) {
        --len;
    }
    if (len <= 0) {
        return NULL;
    }
    char *out = (char *)malloc((size_t)len + 1);
    if (out == NULL) {
        return NULL;
    }
    for (int i = 0; i < len; ++i) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        out[i] = c;
    }
    out[len] = '\0';
    return out;
}

/* ---------------- 生命周期 ---------------- */

InvertedIndex *ii_create(void)
{
    InvertedIndex *ii = (InvertedIndex *)calloc(1, sizeof(InvertedIndex));
    if (ii == NULL) {
        return NULL;
    }
    ii->dict = ht_create(1024);
    ii->doc_map = ht_create(1024);
    if (ii->dict == NULL || ii->doc_map == NULL) {
        ht_free(ii->dict);
        ht_free(ii->doc_map);
        free(ii);
        return NULL;
    }
    return ii;
}

static int dict_find(const InvertedIndex *ii, const char *term)
{
    int idx = -1;
    if (ht_get(ii->dict, term, &idx, 1) == 1) {
        return idx;
    }
    return -1;
}

static int ensure_term(InvertedIndex *ii, const char *term)
{
    int idx = dict_find(ii, term);
    if (idx >= 0) {
        return idx;
    }

    if (ii->free_term_n > 0) {
        idx = ii->free_terms[--ii->free_term_n];
    } else {
        if (ii->term_n == ii->term_cap) {
            int nc = (ii->term_cap > 0) ? ii->term_cap * 2 : 256;
            TermEntry *nt = (TermEntry *)realloc(ii->terms, (size_t)nc * sizeof(TermEntry));
            if (nt == NULL) {
                return -1;
            }
            ii->terms = nt;
            ii->term_cap = nc;
        }
        idx = ii->term_n++;
    }

    ii->terms[idx].term = dup_str(term);
    ii->terms[idx].df = 0;
    ii->terms[idx].posts = NULL;
    if (ii->terms[idx].term == NULL) {
        (void)push_idx(&ii->free_terms, &ii->free_term_n, &ii->free_term_cap, idx);
        return -1;
    }
    if (ht_put(ii->dict, term, idx) < 0) {
        free(ii->terms[idx].term);
        ii->terms[idx].term = NULL;
        (void)push_idx(&ii->free_terms, &ii->free_term_n, &ii->free_term_cap, idx);
        return -1;
    }
    ii->term_live++;
    return idx;
}

static int doc_slot_get(const InvertedIndex *ii, int docid)
{
    char key[32];
    int slot = -1;
    snprintf(key, sizeof(key), "%d", docid);
    if (ht_get(ii->doc_map, key, &slot, 1) == 1) {
        return slot;
    }
    return -1;
}

static int doc_slot_create(InvertedIndex *ii, int docid)
{
    int slot;
    if (ii->free_doc_n > 0) {
        slot = ii->free_docs[--ii->free_doc_n];
    } else {
        if (ii->doc_n == ii->doc_cap) {
            int nc = (ii->doc_cap > 0) ? ii->doc_cap * 2 : 32;
            DocEntry *nd = (DocEntry *)realloc(ii->docs, (size_t)nc * sizeof(DocEntry));
            if (nd == NULL) {
                return -1;
            }
            ii->docs = nd;
            ii->doc_cap = nc;
        }
        slot = ii->doc_n++;
    }

    ii->docs[slot].docid = docid;
    ii->docs[slot].text = NULL;
    ii->docs[slot].text_len = 0;
    ii->docs[slot].doc_tokens = 0;
    ii->docs[slot].active = 1;

    char key[32];
    snprintf(key, sizeof(key), "%d", docid);
    if (ht_put(ii->doc_map, key, slot) < 0) {
        ii->docs[slot].active = 0;
        (void)push_idx(&ii->free_docs, &ii->free_doc_n, &ii->free_doc_cap, slot);
        return -1;
    }
    ii->doc_live++;
    return slot;
}

static int add_posting(InvertedIndex *ii, const char *term, int slot)
{
    int ti = ensure_term(ii, term);
    if (ti < 0) {
        return -1;
    }
    TermEntry *te = &ii->terms[ti];
    /* 同一篇文档的同一个词只保留一个 posting，重复出现累加 tf */
    if (te->posts != NULL && te->posts->doc_slot == slot) {
        te->posts->tf++;
        return 0;
    }
    Posting *p = (Posting *)malloc(sizeof(Posting));
    if (p == NULL) {
        return -1;
    }
    p->doc_slot = slot;
    p->tf = 1;
    p->next = te->posts;
    te->posts = p;
    te->df++;
    return 0;
}

/* 去掉一个词条并回收其槽位（仅在 df 归零时调用） */
static void drop_term_at(InvertedIndex *ii, int idx)
{
    TermEntry *te = &ii->terms[idx];
    Posting *p = te->posts;
    while (p != NULL) {
        Posting *nx = p->next;
        free(p);
        p = nx;
    }
    te->posts = NULL;
    char *key = te->term;
    te->term = NULL;
    te->df = 0;
    ht_remove(ii->dict, key, idx);
    free(key);
    ii->term_live--;
    (void)push_idx(&ii->free_terms, &ii->free_term_n, &ii->free_term_cap, idx);
}

int ii_add_doc(InvertedIndex *ii, int docid, const char *text)
{
    if (ii == NULL || text == NULL) {
        return -1;
    }
    /* 同 docid 再次添加 = 覆盖重建 */
    if (doc_slot_get(ii, docid) >= 0) {
        (void)ii_remove_doc(ii, docid);
    }

    int slot = doc_slot_create(ii, docid);
    if (slot < 0) {
        return -1;
    }

    size_t blen = strlen(text);
    char *copy = (char *)malloc(blen + 1);
    if (copy == NULL) {
        (void)ii_remove_doc(ii, docid);
        return -1;
    }
    memcpy(copy, text, blen + 1);
    ii->docs[slot].text = copy;
    ii->docs[slot].text_len = (int)blen;

    char **toks = NULL;
    int nt = 0;
    if (ii_tokenize(text, &toks, &nt) != 0) {
        (void)ii_remove_doc(ii, docid);
        return -1;
    }

    int rc = 0;
    for (int i = 0; i < nt; ++i) {
        if (add_posting(ii, toks[i], slot) != 0) {
            rc = -1;
            break;
        }
    }
    for (int i = 0; i < nt; ++i) {
        free(toks[i]);
    }
    free(toks);

    if (rc != 0) {
        (void)ii_remove_doc(ii, docid);
        return -1;
    }
    ii->docs[slot].doc_tokens = nt;
    return 0;
}

int ii_add_term(InvertedIndex *ii, int docid, const char *term)
{
    if (ii == NULL || term == NULL) {
        return -1;
    }
    char *norm = norm_copy(term);
    if (norm == NULL) {
        return -1;
    }
    int slot = doc_slot_get(ii, docid);
    if (slot < 0) {
        slot = doc_slot_create(ii, docid);
        if (slot < 0) {
            free(norm);
            return -1;
        }
    }
    int rc = add_posting(ii, norm, slot);
    free(norm);
    return rc;
}

int ii_remove_doc(InvertedIndex *ii, int docid)
{
    if (ii == NULL) {
        return -1;
    }
    int slot = doc_slot_get(ii, docid);
    if (slot < 0) {
        return -1;
    }

    /* 遍历全部词条，摘掉指向该 slot 的 posting（方案见模块设计说明 §2.4） */
    for (int i = 0; i < ii->term_n; ++i) {
        TermEntry *te = &ii->terms[i];
        if (te->term == NULL) {
            continue;
        }
        Posting **pp = &te->posts;
        while (*pp != NULL) {
            if ((*pp)->doc_slot == slot) {
                Posting *dead = *pp;
                *pp = dead->next;
                free(dead);
                te->df--;
                break;
            }
            pp = &(*pp)->next;
        }
        if (te->df == 0 && te->posts == NULL) {
            drop_term_at(ii, i);
        }
    }

    char key[32];
    snprintf(key, sizeof(key), "%d", docid);
    ht_remove(ii->doc_map, key, slot);

    free(ii->docs[slot].text);
    ii->docs[slot].text = NULL;
    ii->docs[slot].text_len = 0;
    ii->docs[slot].doc_tokens = 0;
    ii->docs[slot].active = 0;
    (void)push_idx(&ii->free_docs, &ii->free_doc_n, &ii->free_doc_cap, slot);
    ii->doc_live--;
    return 0;
}

const char *ii_doc_text(const InvertedIndex *ii, int docid)
{
    if (ii == NULL) {
        return NULL;
    }
    int slot = doc_slot_get(ii, docid);
    if (slot < 0) {
        return NULL;
    }
    return (ii->docs[slot].text != NULL) ? ii->docs[slot].text : "";
}

int ii_doc_count(const InvertedIndex *ii)
{
    return (ii == NULL) ? 0 : ii->doc_live;
}

int ii_term_count(const InvertedIndex *ii)
{
    return (ii == NULL) ? 0 : ii->term_live;
}

/* ---------------- 候选集合查询 ---------------- */

static int ii_ensure_scratch(InvertedIndex *ii, int need)
{
    if (need <= ii->scratch_cap) {
        return 0;
    }
    int ncap = (ii->scratch_cap > 0) ? ii->scratch_cap : 64;
    while (ncap < need) {
        ncap *= 2;
    }
    int *a = (int *)calloc((size_t)ncap, sizeof(int));
    int *b = (int *)calloc((size_t)ncap, sizeof(int));
    int *c = (int *)malloc((size_t)ncap * sizeof(int));
    int *d = (int *)malloc((size_t)ncap * sizeof(int));
    if (a == NULL || b == NULL || c == NULL || d == NULL) {
        free(a);
        free(b);
        free(c);
        free(d);
        return -1;
    }
    /* 不变式：两次查询之间所有计数均为 0 */
    free(ii->cnt_kw);
    free(ii->cnt_sub);
    free(ii->touched_kw);
    free(ii->touched_sub);
    ii->cnt_kw = a;
    ii->cnt_sub = b;
    ii->touched_kw = c;
    ii->touched_sub = d;
    ii->scratch_cap = ncap;
    return 0;
}

int ii_candidates(const InvertedIndex *cii, const char *const *terms, int n_terms,
                  int op_and, int *out_ids, int max)
{
    if (cii == NULL || terms == NULL || n_terms <= 0 || out_ids == NULL || max <= 0) {
        return 0;
    }
    InvertedIndex *ii = (InvertedIndex *)cii;   /* 仅写查询期暂存区，逻辑只读 */
    if (ii->doc_live <= 0) {
        return 0;
    }
    if (ii_ensure_scratch(ii, ii->doc_n) != 0) {
        return 0;
    }

    int n_kw = 0;    /* 有效关键词个数（AND 的分母） */
    int ntk = 0;     /* touched_kw 条数 */

    for (int t = 0; t < n_terms; ++t) {
        char *norm = norm_copy(terms[t]);
        if (norm == NULL) {
            continue;              /* 空词/纯空白忽略 */
        }
        n_kw++;

        int ti = dict_find(ii, norm);
        if (ti >= 0) {
            const TermEntry *te = &ii->terms[ti];
            for (const Posting *p = te->posts; p != NULL; p = p->next) {
                int s = p->doc_slot;
                if (ii->cnt_kw[s] == 0) {
                    ii->touched_kw[ntk++] = s;
                }
                ii->cnt_kw[s]++;
            }
            free(norm);
            continue;
        }

        /* 整词不在词典（例如用户输入“银杏大道”四个字）：拆成 bigram/英文子词，
           子词 posting 求交，作为该关键词的候选集 */
        char **sub = NULL;
        int nsub = 0;
        if (ii_tokenize(norm, &sub, &nsub) != 0) {
            free(norm);
            continue;
        }
        int nts = 0;
        int all_found = (nsub > 0);
        for (int j = 0; j < nsub && all_found; ++j) {
            int sj = dict_find(ii, sub[j]);
            if (sj < 0 || ii->terms[sj].posts == NULL) {
                all_found = 0;
                break;
            }
            const TermEntry *te = &ii->terms[sj];
            for (const Posting *p = te->posts; p != NULL; p = p->next) {
                int s = p->doc_slot;
                if (ii->cnt_sub[s] == 0) {
                    ii->touched_sub[nts++] = s;
                }
                ii->cnt_sub[s]++;
            }
        }
        if (all_found) {
            for (int k = 0; k < nts; ++k) {
                int s = ii->touched_sub[k];
                if (ii->cnt_sub[s] == nsub) {
                    if (ii->cnt_kw[s] == 0) {
                        ii->touched_kw[ntk++] = s;
                    }
                    ii->cnt_kw[s]++;
                }
            }
        }
        for (int k = 0; k < nts; ++k) {
            ii->cnt_sub[ii->touched_sub[k]] = 0;
        }
        for (int j = 0; j < nsub; ++j) {
            free(sub[j]);
        }
        free(sub);
        free(norm);
    }

    int threshold = op_and ? n_kw : 1;
    int written = 0;
    for (int k = 0; k < ntk; ++k) {
        int s = ii->touched_kw[k];
        if (ii->cnt_kw[s] >= threshold && written < max) {
            out_ids[written++] = ii->docs[s].docid;
        }
    }
    for (int k = 0; k < ntk; ++k) {
        ii->cnt_kw[ii->touched_kw[k]] = 0;
    }

    /* 输出按 docid 升序，仅为确定性；不是相关性排序（打分排序由 ts_query 负责） */
    for (int i = 1; i < written; ++i) {
        int v = out_ids[i];
        int j = i - 1;
        while (j >= 0 && out_ids[j] > v) {
            out_ids[j + 1] = out_ids[j];
            --j;
        }
        out_ids[j + 1] = v;
    }
    return written;
}

void ii_free(InvertedIndex *ii)
{
    if (ii == NULL) {
        return;
    }
    for (int i = 0; i < ii->term_n; ++i) {
        TermEntry *te = &ii->terms[i];
        if (te->term == NULL) {
            continue;
        }
        Posting *p = te->posts;
        while (p != NULL) {
            Posting *nx = p->next;
            free(p);
            p = nx;
        }
        free(te->term);
    }
    free(ii->terms);
    free(ii->free_terms);

    for (int i = 0; i < ii->doc_n; ++i) {
        if (ii->docs[i].active && ii->docs[i].text != NULL) {
            free(ii->docs[i].text);
        }
    }
    free(ii->docs);
    free(ii->free_docs);

    free(ii->cnt_kw);
    free(ii->cnt_sub);
    free(ii->touched_kw);
    free(ii->touched_sub);

    ht_free(ii->dict);
    ht_free(ii->doc_map);
    free(ii);
}
