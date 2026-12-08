/*
Encoder for lossless image compression based on the discrete wavelet transformation

Copyright 2021 Ahmet Inan <xdsopl@gmail.com>
*/

#pragma once

#include <limits.h>
#include "hilbert.h"
#include "cdf53.h"
#include "utils.h"
#include "image.h"
#include "rle.h"
#include "vli.h"
#include "bits.h"
#include "bytes.h"
#include "summary.h"

void forward_transform(int *out, int *in, int N0, int W, int H, int SW, int CH)
{
	for (int j = 0; j < H; ++j) {
		// constant number of channels lets the compiler unroll the inner loops
		if (CH == 1)
			cdf53(out + SW * j, in + SW * j, W, 1, 1, 1);
		else
			cdf53(out + SW * j, in + SW * j, W, 3, 3, 3);
		memcpy(in + SW * j, out + SW * j, sizeof(int) * W * CH);
	}
	cdf53(out, in, H, SW, SW, W * CH);
	int W2 = (W + 1) / 2, H2 = (H + 1) / 2;
	for (int j = 0; j < H2; ++j)
		memcpy(in + SW * j, out + SW * j, sizeof(int) * W2 * CH);
	if (W2 >= N0 && H2 >= N0)
		forward_transform(out, in, N0, W2, H2, SW, CH);
}

static inline void linearize_level(int *output, int *input, int width, int total, int n, int inner_width, int inner_height, int level_width, int level_height, int channels)
{
	struct hilbert_walk walk;
	hilbert_begin(&walk, n, inner_width, inner_height, level_width, level_height);
	struct hilbert_frame *t = &walk.tile;
	while (hilbert_tile(&walk)) {
		int *in = input + channels * (width * t->oy + t->ox);
		int dx = channels * (t->a + width * t->c), dy = channels * (t->b + width * t->d);
		for (int i = 0; i < walk.count; ++i) {
			if (walk.clip && hilbert_clip(&walk, i))
				continue;
			int *p = in + dx * walk.tx[i] + dy * walk.ty[i];
			for (int chan = 0; chan < channels; ++chan)
				output[chan * total] = p[chan];
			++output;
		}
	}
}

void linearization(int *output, int *input, int *widths, int *heights, int *lengths, int levels, int channels)
{
	int width = widths[levels];
	int height = heights[levels];
	int total = width * height;
	for (int y = 0; y < heights[0]; ++y) {
		for (int x = 0; x < widths[0]; ++x) {
			for (int chan = 0; chan < channels; ++chan) {
				int v = input[channels * (width * y + x) + chan];
				output[chan * total] = v;
			}
			++output;
		}
	}
	for (int l = 0; l < levels; ++l) {
		// constant number of channels lets the compiler unroll the inner loop
		if (channels == 1)
			linearize_level(output, input, width, total, lengths[l + 1], widths[l], heights[l], widths[l + 1], heights[l + 1], 1);
		else
			linearize_level(output, input, width, total, lengths[l + 1], widths[l], heights[l], widths[l + 1], heights[l + 1], 3);
		output += widths[l + 1] * heights[l + 1] - widths[l] * heights[l];
	}
}

void init_summaries(struct summary *sum, int *val, int num)
{
	for (int b = 0, i0 = 0; i0 < num; ++b, i0 += BLOCK_SIZE) {
		int i1 = i0 + BLOCK_SIZE < num ? i0 + BLOCK_SIZE : num;
		int peak = 0;
		for (int i = i0; i < i1; ++i)
			if (peak < (val[i] & INT_MAX))
				peak = val[i] & INT_MAX;
		sum[b].peak = peak;
		sum[b].count = 0;
	}
}

int encode_plane(struct rle_writer *rle, int *val, struct summary *sum, int num, int plane)
{
	int bit_mask = 1 << plane;
	int int_bits = sizeof(int) * 8;
	int sig_pos = int_bits - 2;
	int ref_pos = int_bits - 3;
	int sgn_mask = INT_MIN;
	int sig_mask = 1 << sig_pos;
	int ref_mask = 1 << ref_pos;
	int mag_mask = ~(sgn_mask | sig_mask | ref_mask);
	for (int b = 0, i0 = 0; i0 < num; ++b, i0 += BLOCK_SIZE) {
		int i1 = i0 + BLOCK_SIZE < num ? i0 + BLOCK_SIZE : num;
		int insig = i1 - i0 - sum[b].count;
		if (!insig)
			continue;
		if (sum[b].peak < bit_mask) {
			int ret = rle_put_zeros(rle, insig);
			if (ret)
				return ret;
			continue;
		}
		int peak = 0;
		for (int i = i0; i < i1; ++i) {
			if (!(val[i] & ref_mask)) {
				int bit = val[i] & bit_mask;
				int ret = put_rle(rle, bit);
				if (ret)
					return ret;
				if (bit) {
					int ret = rle_put_bit(rle, val[i] & sgn_mask);
					if (ret)
						return ret;
					val[i] |= sig_mask;
					++sum[b].count;
				} else if (peak < (val[i] & mag_mask)) {
					peak = val[i] & mag_mask;
				}
			}
		}
		sum[b].peak = peak;
	}
	for (int b = 0, i0 = 0; i0 < num; ++b, i0 += BLOCK_SIZE) {
		if (!sum[b].count)
			continue;
		int i1 = i0 + BLOCK_SIZE < num ? i0 + BLOCK_SIZE : num;
		for (int i = i0; i < i1; ++i) {
			if (val[i] & ref_mask) {
				int bit = val[i] & bit_mask;
				int ret = rle_put_bit(rle, bit);
				if (ret)
					return ret;
			} else if (val[i] & sig_mask) {
				val[i] ^= sig_mask | ref_mask;
			}
		}
	}
	return 0;
}

void encode_root(struct vli_writer *vli, int *val, int num)
{
	int max = 0;
	for (int i = 0; i < num; ++i)
		if (max < abs(val[i]))
			max = abs(val[i]);
	int cnt = 1 + ilog2(max);
	put_vli(vli, cnt);
	for (int i = 0; cnt && i < num; ++i) {
		vli_write_bits(vli, abs(val[i]), cnt);
		if (val[i])
			vli_put_bit(vli, val[i] < 0);
	}
}

int to_sign_magnitude(int *val, int num)
{
	int max = 0;
	int int_bits = sizeof(int) * 8;
	int sig_pos = int_bits - 2;
	int ref_pos = int_bits - 3;
	int sgn_mask = INT_MIN;
	int sig_mask = 1 << sig_pos;
	int ref_mask = 1 << ref_pos;
	int mix_mask = sgn_mask | sig_mask | ref_mask;
	for (int i = 0; i < num; ++i) {
		int sgn = val[i] < 0;
		int mag = abs(val[i]);
		if (max < mag)
			max = mag;
		val[i] = (sgn ? sgn_mask : 0) | (mag & ~mix_mask);
	}
	return 1 + ilog2(max);
}

/*
Encode image into a newly allocated buffer stored at *output.
Truncate the output to capacity bytes if capacity is positive,
which fails if capacity is too small for the root image.
The contents of image are destroyed in the process.
Return the number of bytes written or -1 on error.
*/
int dwt_encode(unsigned char **output, struct image *image, int capacity)
{
	int width = image->width;
	int height = image->height;
	if (!valid_size(width, height))
		return -1;
	int min_len = 8;
	int total = width * height;
	int lengths[16], pixels[16], widths[16], heights[16];
	int levels = compute_lengths(lengths, pixels, widths, heights, width, height, min_len);
	int channels = image->channels;
	int color = channels == 3;
	if (color)
		ycocg_from_rgb(image);
	int *temp = malloc(sizeof(int) * channels * total);
	int *buffer = malloc(sizeof(int) * channels * total);
	if (!temp || !buffer) {
		message("could not allocate memory\n");
		free(temp);
		free(buffer);
		return -1;
	}
	forward_transform(temp, image->buffer, min_len, width, height, width * channels, channels);
	linearization(buffer, temp, widths, heights, lengths, levels, channels);
	free(temp);
	int planes[channels];
	for (int chan = 0; chan < channels; ++chan)
		planes[chan] = to_sign_magnitude(buffer + chan * total + pixels[0], total - pixels[0]);
	int offsets[16];
	int blocks = summary_offsets(offsets, pixels, levels);
	struct summary *sums = malloc(sizeof(struct summary) * channels * (blocks ? blocks : 1));
	if (!sums) {
		message("could not allocate memory\n");
		free(buffer);
		return -1;
	}
	for (int chan = 0; chan < channels; ++chan)
		for (int l = 0; l < levels; ++l)
			init_summaries(sums + chan * blocks + offsets[l], buffer + chan * total + pixels[l], pixels[l + 1] - pixels[l]);
	// capacity applies after the root image, which must be complete
	struct bytes_writer *bytes = bytes_writer(0);
	if (!bytes) {
		message("could not allocate memory\n");
		free(sums);
		free(buffer);
		return -1;
	}
	put_byte(bytes, 'W');
	put_byte(bytes, color ? '6' : '5');
	write_bytes(bytes, width - 1, 2);
	write_bytes(bytes, height - 1, 2);
	struct bits_writer *bits = bits_writer(bytes);
	struct vli_writer *vli = vli_writer(bits);
	int meta_data = bits_count(bits);
	message("%d bits for meta data\n", meta_data);
	for (int chan = 0; chan < channels; ++chan)
		encode_root(vli, buffer + chan * total, pixels[0]);
	int root_image = bits_count(bits);
	message("%d bits for root image\n", root_image - meta_data);
	for (int chan = 0; chan < channels; ++chan)
		put_vli(vli, planes[chan]);
	int minimum = (bits_count(bits) + 7) / 8;
	if (capacity > 0 && capacity < minimum) {
		message("capacity of %d bytes is too small, need at least %d bytes for the root image\n", capacity, minimum);
		delete_vli_writer(vli);
		close_bits_writer(bits);
		unsigned char *data;
		close_bytes_writer(bytes, &data);
		free(data);
		free(sums);
		free(buffer);
		return -1;
	}
	bytes_capacity(bytes, capacity);
	int planes_max = 0;
	for (int chan = 0; chan < channels; ++chan)
		if (planes_max < planes[chan])
			planes_max = planes[chan];
	int maximum = levels > planes_max ? levels : planes_max;
	int layers_max = 2 * maximum - 1;
	struct rle_writer *rle = rle_writer(vli);
	if (planes_max && planes_max == planes[0]) {
		int num = pixels[1] - pixels[0];
		if (encode_plane(rle, buffer + pixels[0], sums, num, planes[0] - 1))
			goto end;
	}
	for (int layers = 0; layers < layers_max; ++layers) {
		for (int l = 0, *buf = buffer + pixels[0],
			num = pixels[l + 1] - pixels[l];
			l < levels && l <= layers + 1; buf += num, ++l,
			num = pixels[l + 1] - pixels[l]) {
			for (int chan = 0; chan < 1; ++chan) {
				int plane = planes_max - 1 - (layers + 1 - l);
				if (plane < 0 || plane >= planes[chan])
					continue;
				if (encode_plane(rle, buf + chan * total, sums + chan * blocks + offsets[l], num, plane))
					goto end;
			}
		}
		for (int l = 0, *buf = buffer + pixels[0],
			num = pixels[l + 1] - pixels[l];
			l < levels && l <= layers; buf += num, ++l,
			num = pixels[l + 1] - pixels[l]) {
			for (int chan = 1; chan < channels; ++chan) {
				int plane = planes_max - 1 - (layers - l);
				if (plane < 0 || plane >= planes[chan])
					continue;
				if (encode_plane(rle, buf + chan * total, sums + chan * blocks + offsets[l], num, plane))
					goto end;
			}
		}
	}
	rle_flush(rle);
end:
	delete_rle_writer(rle);
	delete_vli_writer(vli);
	free(sums);
	free(buffer);
	int cnt = bits_count(bits);
	close_bits_writer(bits);
	int kib = (bytes_count(bytes) + 512) / 1024;
	int size = close_bytes_writer(bytes, output);
	if (size >= 0)
		message("%d bits (%d KiB) encoded\n", cnt, kib);
	return size;
}

