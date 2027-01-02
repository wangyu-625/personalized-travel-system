#ifndef TEXT_SEARCH_H
#define TEXT_SEARCH_H

#include "index.h"   /* 要用 InvertedIndex */

#ifdef __cplusplus
extern "C" {
#endif

/* ============ B3 手写单模式匹配（禁止 strstr/memmem） ============ */

/* 返回命中次数；命中位置写入 out_pos（最多 max 个） */
int kmp_find(const char *text, const char *pat, int *out_pos, int max);
int bm_find(const char *text, const char *pat, int *out_pos, int max);

/* 全文检索：
   ii_candidates 取候选 -> KMP/BM 在正文确认并计命中数
   -> 命中降序、同分 docid 升序取前 k。
   out_ids/out_hits 由调用方按 k 分配，返回实际条数。 */
int ts_query(const InvertedIndex *ii, const char *const *terms, int n_terms,
             int op_and, int *out_ids, int *out_hits, int k);

/* 在已有结果中继续查询：只保留 cur_ids 中也命中 term 的；
   out_ids 由调用方分配，返回条数。 */
int ts_refine(const InvertedIndex *ii, const int *cur_ids, int cur_n,
              const char *term, int *out_ids);

#ifdef __cplusplus
}
#endif

#endif /* TEXT_SEARCH_H */
