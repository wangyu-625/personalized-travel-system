/*
 * text_search.c —— B3 手写 KMP/BM + 全文检索
 * 任务书：B-哈希-检索-TopK.md §B3
 * commit: feat(search): 手写 KMP/BM 与全文检索
 *
 * 红线：禁止 strstr/memmem；ts_query 的排序也不能调 qsort，
 *       候选数很少时可手写小顶堆或插入排序。
 */
#include "text_search.h"

/* TODO(B3): KMP 的 lps/next 构造、BM 的 256 项坏字符表等 static 辅助函数。 */

int kmp_find(const char *text, const char *pat, int *out_pos, int max)
{
    (void)text; (void)pat; (void)out_pos; (void)max;
    /* TODO(B3): 先求前缀表，再主循环不回溯匹配；命中位置写 out_pos，返回次数。
     *           注意空模式、模式长于文本、单字符、全同字符等边界。 */
    return 0;
}

int bm_find(const char *text, const char *pat, int *out_pos, int max)
{
    (void)text; (void)pat; (void)out_pos; (void)max;
    /* TODO(B3): 坏字符表 + 从右向左比较，失配时右移 max(1, 坏字符位移)。 */
    return 0;
}

int ts_query(const InvertedIndex *ii, const char *const *terms, int n_terms,
             int op_and, int *out_ids, int *out_hits, int k)
{
    (void)ii; (void)terms; (void)n_terms; (void)op_and;
    (void)out_ids; (void)out_hits; (void)k;
    /* TODO(B3):
     *   1) ii_candidates 取候选；
     *   2) 对每个候选 ii_doc_text 取正文，用 kmp_find/bm_find 再确认并累计命中数；
     *   3) 按命中降序、同分 docid 升序取前 k；k 大于候选数时返回实际条数。 */
    return 0;
}

int ts_refine(const InvertedIndex *ii, const int *cur_ids, int cur_n,
              const char *term, int *out_ids)
{
    (void)ii; (void)cur_ids; (void)cur_n; (void)term; (void)out_ids;
    /* TODO(B3): 只保留 cur_ids 中正文命中 term 的文档，返回保留条数。 */
    return 0;
}
