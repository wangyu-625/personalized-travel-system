/* K11 Huffman 无损压缩（C 本人手写，实现见 src/core/compress.c） */
#ifndef COMPRESS_H
#define COMPRESS_H
#include <stddef.h>

/* 成功 0；失败 <0。
 * out 由本函数 malloc（in_len==0 时为 NULL，调用方 free 仍可接受 NULL），调用方 free。
 * 编码输出自包含：in_len(8B, 小端) + 频次表(256 项 × 4B, 小端) + 位流
 * 解码时由频次表重建 Huffman 树，逐位走树还原。 */
int huff_encode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
int huff_decode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
#endif
