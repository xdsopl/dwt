/*
WebAssembly module for lossless image compression based on the discrete wavelet transformation

Copyright 2026 Ahmet Inan <xdsopl@gmail.com>
*/

#include "libc.h"
#include "encoder.h"
#include "decoder.h"

#define EXPORT(name) __attribute__((export_name(#name)))

void *memcpy(void *dst, const void *src, size_t num)
{
	__builtin_memcpy(dst, src, num);
	return dst;
}

void *memmove(void *dst, const void *src, size_t num)
{
	__builtin_memmove(dst, src, num);
	return dst;
}

void *memset(void *dst, int val, size_t num)
{
	__builtin_memset(dst, val, num);
	return dst;
}

int abs(int x)
{
	return x < 0 ? -x : x;
}

/*
First fit allocator with a free list sorted by address.
Every block starts with a header holding its size including the header.
*/

struct block {
	size_t size;
	struct block *next;
};

#define ALIGN 16
#define HEADER ((sizeof(struct block) + ALIGN - 1) & ~(size_t)(ALIGN - 1))
#define PAGE 65536

extern unsigned char __heap_base;
static unsigned char *heap_end;
static struct block *free_list;

static void insert_block(struct block *blk)
{
	struct block *prev = 0, *next = free_list;
	while (next && next < blk) {
		prev = next;
		next = next->next;
	}
	if (next && (unsigned char *)blk + blk->size == (unsigned char *)next) {
		blk->size += next->size;
		next = next->next;
	}
	blk->next = next;
	if (prev && (unsigned char *)prev + prev->size == (unsigned char *)blk) {
		prev->size += blk->size;
		prev->next = blk->next;
	} else if (prev) {
		prev->next = blk;
	} else {
		free_list = blk;
	}
}

static void init_heap(void)
{
	size_t base = ((size_t)&__heap_base + ALIGN - 1) & ~(size_t)(ALIGN - 1);
	heap_end = (unsigned char *)(__builtin_wasm_memory_size(0) * PAGE);
	if ((size_t)heap_end >= base + HEADER + ALIGN) {
		struct block *blk = (struct block *)base;
		blk->size = (size_t)heap_end - base;
		insert_block(blk);
	}
}

static int grow_heap(size_t size)
{
	size_t pages = (size + PAGE - 1) / PAGE;
	if (__builtin_wasm_memory_grow(0, pages) == (size_t)-1)
		return 0;
	struct block *blk = (struct block *)heap_end;
	blk->size = pages * PAGE;
	heap_end += pages * PAGE;
	insert_block(blk);
	return 1;
}

EXPORT(malloc)
void *malloc(size_t size)
{
	if (!size || size > ((size_t)-1) / 2)
		return 0;
	size = (size + HEADER + ALIGN - 1) & ~(size_t)(ALIGN - 1);
	if (!heap_end)
		init_heap();
	while (1) {
		struct block *prev = 0, *blk = free_list;
		while (blk && blk->size < size) {
			prev = blk;
			blk = blk->next;
		}
		if (blk) {
			struct block *next = blk->next;
			if (blk->size - size >= HEADER + ALIGN) {
				struct block *rest = (struct block *)((unsigned char *)blk + size);
				rest->size = blk->size - size;
				rest->next = next;
				next = rest;
				blk->size = size;
			}
			if (prev)
				prev->next = next;
			else
				free_list = next;
			return (unsigned char *)blk + HEADER;
		}
		if (!grow_heap(size))
			return 0;
	}
}

EXPORT(free)
void free(void *ptr)
{
	if (ptr)
		insert_block((struct block *)((unsigned char *)ptr - HEADER));
}

void *calloc(size_t num, size_t size)
{
	if (size && num > ((size_t)-1) / size)
		return 0;
	void *ptr = malloc(num * size);
	if (ptr)
		memset(ptr, 0, num * size);
	return ptr;
}

void *realloc(void *ptr, size_t size)
{
	if (!ptr)
		return malloc(size);
	size_t old = ((struct block *)((unsigned char *)ptr - HEADER))->size - HEADER;
	if (size <= old)
		return ptr;
	void *tmp = malloc(size);
	if (tmp) {
		memcpy(tmp, ptr, old);
		free(ptr);
	}
	return tmp;
}

static int result_size, result_width, result_height, result_channels;

EXPORT(result_size)
int get_result_size(void)
{
	return result_size;
}

EXPORT(result_width)
int get_result_width(void)
{
	return result_width;
}

EXPORT(result_height)
int get_result_height(void)
{
	return result_height;
}

EXPORT(result_channels)
int get_result_channels(void)
{
	return result_channels;
}

/*
Encode width * height pixels of 1 (gray), 3 (RGB) or 4 (RGBA, alpha ignored) channels.
Truncate the output to capacity bytes if capacity is positive,
which fails if capacity is too small for the root image.
Return the encoded data, to be released with free, and its size in result_size.
Return 0 on error.
*/
EXPORT(encode)
unsigned char *encode(const unsigned char *pixels, int width, int height, int channels, int capacity)
{
	result_size = 0;
	if ((channels != 1 && channels != 3 && channels != 4) || !valid_size(width, height))
		return 0;
	int chans = channels == 1 ? 1 : 3;
	struct image *image = new_image(width, height, chans);
	if (!image)
		return 0;
	for (int i = 0; i < width * height; ++i)
		for (int c = 0; c < chans; ++c)
			image->buffer[chans * i + c] = pixels[channels * i + c];
	unsigned char *data;
	int size = dwt_encode(&data, image, capacity);
	delete_image(image);
	if (size < 0)
		return 0;
	result_size = size;
	return data;
}

/*
Decode size bytes of data, only up to pixels_max pixels if pixels_max is not negative.
Return RGBA pixels, to be released with free, with result_width, result_height
and result_channels set to the decoded size and the encoded number of channels.
Return 0 on error.
*/
EXPORT(decode)
unsigned char *decode(const unsigned char *data, int size, int pixels_max)
{
	result_width = result_height = result_channels = 0;
	struct image *image = dwt_decode(data, size, pixels_max);
	if (!image)
		return 0;
	int total = image->total, chans = image->channels;
	unsigned char *pixels = malloc(4 * (size_t)total);
	if (pixels) {
		for (int i = 0; i < total; ++i) {
			for (int c = 0; c < 3; ++c) {
				int v = image->buffer[chans * i + (chans == 1 ? 0 : c)];
				pixels[4 * i + c] = v < 0 ? 0 : v > 255 ? 255 : v;
			}
			pixels[4 * i + 3] = 255;
		}
		result_width = image->width;
		result_height = image->height;
		result_channels = chans;
	}
	delete_image(image);
	return pixels;
}
