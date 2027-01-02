/*
 * index.c —— B1 拉链哈希表 + B2 倒排索引
 * 任务书：B-哈希-检索-TopK.md
 */
#include "index.h"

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
 * B2 倒排索引：term -> posting(docid, tf)，并保存正文副本
 * 函数签名已在 index.h 冻结，实现由 B 本人完成。
 * ===================================================================== */

typedef struct Posting {
    int docid;
    int tf;
    struct Posting *next;
} Posting;

typedef struct TermEntry {
    char *term;
    int df;
    Posting *posts;
    struct TermEntry *next;
} TermEntry;

struct InvertedIndex {
    TermEntry **term_buckets;
    int term_cap;
    int term_count;

    char **doc_text;
    int  *doc_len;
    int   doc_cap;
    int   doc_count;
};

InvertedIndex *ii_create(void)
{
    /* TODO(B2) */
    return NULL;
}

int ii_tokenize(const char *text, char ***out_terms, int *out_n)
{
    (void)text; (void)out_terms; (void)out_n;
    /* TODO(B2): UTF-8 按字符切中文 bigram，英文按词小写；空串返回 0。 */
    return -1;
}

int ii_add_doc(InvertedIndex *ii, int docid, const char *text)
{
    (void)ii; (void)docid; (void)text;
    /* TODO(B2): 存正文 -> 切词 -> posting 累加 tf。 */
    return -1;
}

int ii_add_term(InvertedIndex *ii, int docid, const char *term)
{
    (void)ii; (void)docid; (void)term;
    /* TODO(B2): 标签/类别等整词直接入索引。 */
    return -1;
}

int ii_remove_doc(InvertedIndex *ii, int docid)
{
    (void)ii; (void)docid;
    /* TODO(B2): 删除该 doc 的全部 posting 与正文副本。 */
    return -1;
}

const char *ii_doc_text(const InvertedIndex *ii, int docid)
{
    (void)ii; (void)docid;
    return NULL;
}

int ii_doc_count(const InvertedIndex *ii)
{
    (void)ii;
    return 0;
}

int ii_term_count(const InvertedIndex *ii)
{
    (void)ii;
    return 0;
}

int ii_candidates(const InvertedIndex *ii, const char *const *terms, int n_terms,
                   int op_and, int *out_ids, int max)
{
    (void)ii; (void)terms; (void)n_terms; (void)op_and; (void)out_ids; (void)max;
    /* TODO(B2): op_and=1 交集，0 并集；只做集合运算。 */
    return 0;
}

void ii_free(InvertedIndex *ii)
{
    (void)ii;
    /* TODO(B2) */
}
