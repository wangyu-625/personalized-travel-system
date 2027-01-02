#ifndef INDEX_H
#define INDEX_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HashMap HashMap;

HashMap *ht_create(int bucket_cap);                              
int  ht_put(HashMap *m, const char *key, int value);             
int  ht_get(const HashMap *m, const char *key, int *out, int max);
int  ht_remove(HashMap *m, const char *key, int value);
int  ht_count(const HashMap *m);
void ht_free(HashMap *m);

/* ============ S4 倒排索引：term -> posting(docid, tf) ============ */
typedef struct InvertedIndex InvertedIndex;

InvertedIndex *ii_create(void);

/* 中文按相邻两字切 bigram，英文按单词小写切分；out 由调用方逐项 free */
int  ii_tokenize(const char *text, char ***out_terms, int *out_n);

int  ii_add_doc(InvertedIndex *ii, int docid, const char *text);  /* 建索引并保存正文副本 */
int  ii_add_term(InvertedIndex *ii, int docid, const char *term); /* 标签/类别等整词 */
int  ii_remove_doc(InvertedIndex *ii, int docid);
const char *ii_doc_text(const InvertedIndex *ii, int docid);      /* 不存在返回 NULL */
int  ii_doc_count(const InvertedIndex *ii);
int  ii_term_count(const InvertedIndex *ii);

/* op_and=1 求交、0 求并；只做集合运算，不打分不排序；out_ids 由调用方按 max 分配 */
int  ii_candidates(const InvertedIndex *ii, const char *const *terms, int n_terms,
                   int op_and, int *out_ids, int max);
void ii_free(InvertedIndex *ii);

#ifdef __cplusplus
}
#endif

#endif /* INDEX_H */
