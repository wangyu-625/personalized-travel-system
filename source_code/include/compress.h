/* K11 Huffman 无损压缩（W1 存根，W2 由 C 本人实现） */
#ifndef COMPRESS_H
#define COMPRESS_H
#include <stddef.h>

/* 成功 0；失败 <0。out 由本函数 malloc，调用方 free。
 * 编码输出自包含：magic(4B) + in_len(8B) + 码表(256 项) + 位流 */
int huff_encode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
int huff_decode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
#endif
