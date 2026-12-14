/*
Decoder for lossless image compression based on the discrete wavelet transformation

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

void inverse_transform(int *out, int *in, int N0, int W, int H, int SW, int CH)
{
	int W2 = (W + 1) / 2, H2 = (H + 1) / 2;
	if (W2 >= N0 && H2 >= N0)
		inverse_transform(out, in, N0, W2, H2, SW, CH);
	icdf53(out, in, H, SW, SW, W * CH);
	for (int j = 0; j < H; ++j)
		memcpy(in + SW * j, out + SW * j, sizeof(int) * W * CH);
	for (int j = 0; j < H; ++j) {
		// constant number of channels lets the compiler unroll the inner loops
		if (CH == 1)
			icdf53(out + SW * j, in + SW * j, W, 1, 1, 1);
		else
			icdf53(out + SW * j, in + SW * j, W, 3, 3, 3);
		memcpy(in + SW * j, out + SW * j, sizeof(int) * W * CH);
	}
}

static inline void reconstruct_level(int *output, int **input, int index, int *bias, int width, int n, int inner_width, int inner_height, int level_width, int level_height, int channels)
{
	// local copies, as stores to output could otherwise change them
	int *in[3], add[3];
	for (int chan = 0; chan < channels; ++chan) {
		in[chan] = input[chan] + index;
		add[chan] = bias[chan];
	}
	struct hilbert_walk walk;
	hilbert_begin(&walk, n, inner_width, inner_height, level_width, level_height);
	struct hilbert_frame *t = &walk.tile;
	while (hilbert_tile(&walk)) {
		int *out = output + channels * (width * t->oy + t->ox);
		int dx = channels * (t->a + width * t->c), dy = channels * (t->b + width * t->d);
		for (int i = 0; i < walk.count; ++i) {
			if (walk.clip && hilbert_clip(&walk, i))
				continue;
			int *p = out + dx * walk.tx[i] + dy * walk.ty[i];
			for (int chan = 0; chan < channels; ++chan) {
				int v = *in[chan]++;
				p[chan] = v + ((v > 0) - (v < 0)) * add[chan];
			}
		}
	}
}

void reconstruction(int *output, int **input, int *missing, int *widths, int *heights, int *lengths, int levels, int channels)
{
	int index = 0;
	int width = widths[levels];
	for (int y = 0; y < heights[0]; ++y) {
		for (int x = 0; x < widths[0]; ++x) {
			for (int chan = 0; chan < channels; ++chan) {
				int v = input[chan][index];
				output[channels * (width * y + x) + chan] = v;
			}
			++index;
		}
	}
	for (int l = 0; l < levels; ++l) {
		int bias[3];
		for (int chan = 0; chan < channels; ++chan) {
			int m = missing[chan * 16 + l] - 2;
			bias[chan] = m >= 0 ? 1 << m : 0;
		}
		// constant number of channels lets the compiler unroll the inner loop
		if (channels == 1)
			reconstruct_level(output, input, index, bias, width, lengths[l + 1], widths[l], heights[l], widths[l + 1], heights[l + 1], 1);
		else
			reconstruct_level(output, input, index, bias, width, lengths[l + 1], widths[l], heights[l], widths[l + 1], heights[l + 1], 3);
		index += widths[l + 1] * heights[l + 1] - widths[l] * heights[l];
	}
}

int decode_plane(struct rle_reader *rle, int *val, struct summary *sum, int num, int plane)
{
	int int_bits = sizeof(int) * 8;
	int sig_pos = int_bits - 2;
	int ref_pos = int_bits - 3;
	int sgn_mask = INT_MIN;
	int sig_mask = 1 << sig_pos;
	int ref_mask = 1 << ref_pos;
	for (int b = 0, i0 = 0; i0 < num; ++b, i0 += BLOCK_SIZE) {
		int i1 = i0 + BLOCK_SIZE < num ? i0 + BLOCK_SIZE : num;
		int insig = i1 - i0 - sum[b].count;
		if (!insig)
			continue;
		int zeros = rle_zeros(rle);
		if (zeros < 0)
			return zeros;
		if (zeros >= insig) {
			rle_skip_zeros(rle, insig);
			continue;
		}
		for (int i = i0; i < i1; ++i) {
			if (!(val[i] & ref_mask)) {
				int bit = get_rle(rle);
				if (bit < 0)
					return bit;
				val[i] |= bit << plane;
				if (bit) {
					int sgn = rle_get_bit(rle);
					if (sgn < 0)
						return sgn;
					val[i] |= (sgn ? sgn_mask : 0) | sig_mask;
					++sum[b].count;
				}
			}
		}
	}
	for (int b = 0, i0 = 0; i0 < num; ++b, i0 += BLOCK_SIZE) {
		if (!sum[b].count)
			continue;
		int i1 = i0 + BLOCK_SIZE < num ? i0 + BLOCK_SIZE : num;
		for (int i = i0; i < i1; ++i) {
			if (val[i] & ref_mask) {
				int bit = rle_get_bit(rle);
				if (bit < 0)
					return bit;
				val[i] |= bit << plane;
			} else if (val[i] & sig_mask) {
				val[i] ^= sig_mask | ref_mask;
			}
		}
	}
	return 0;
}

void from_sign_magnitude(int *buf, int num)
{
	int int_bits = sizeof(int) * 8;
	int sig_pos = int_bits - 2;
	int ref_pos = int_bits - 3;
	int sgn_mask = INT_MIN;
	int sig_mask = 1 << sig_pos;
	int ref_mask = 1 << ref_pos;
	for (int i = 0; i < num; ++i) {
		int val = buf[i] & ~(sig_mask | ref_mask);
		if (val & sgn_mask)
			val = -(val ^ sgn_mask);
		buf[i] = val;
	}
}

int decode_root(struct vli_reader *vli, int *val, int num)
{
	int cnt = get_vli(vli);
	if (cnt < 0)
		return cnt;
	if (cnt > 30)
		return -1;
	for (int i = 0; cnt && i < num; ++i) {
		int ret = vli_read_bits(vli, val + i, cnt);
		if (ret)
			return ret;
		if (val[i] && (ret = vli_get_bit(vli)))
			val[i] = -val[i];
		if (ret < 0)
			return ret;
	}
	return 0;
}

/*
Decode size bytes of data into a newly allocated image.
Decode only up to pixels_max pixels for a preview if pixels_max is not negative.
Return the image or 0 on error.
*/
struct image *dwt_decode(const unsigned char *data, int size, int pixels_max)
{
	struct bytes_reader *bytes = bytes_reader(data, size);
	if (!bytes) {
		message("could not allocate memory\n");
		return 0;
	}
	int letter = get_byte(bytes);
	int number = get_byte(bytes);
	if (letter != 'W' || (number != '5' && number != '6')) {
		message("not a dwt file\n");
		close_bytes_reader(bytes);
		return 0;
	}
	int color = number == '6';
	int width, height;
	if (read_bytes(bytes, &width, 2) || read_bytes(bytes, &height, 2)) {
		message("data ends within the header\n");
		close_bytes_reader(bytes);
		return 0;
	}
	++width;
	++height;
	if (!valid_size(width, height)) {
		close_bytes_reader(bytes);
		return 0;
	}
	int min_len = 8;
	struct bits_reader *bits = bits_reader(bytes);
	struct vli_reader *vli = vli_reader(bits);
	int lengths[16], pixels[16], widths[16], heights[16];
	int levels = compute_lengths(lengths, pixels, widths, heights, width, height, min_len);
	int levels_max = levels;
	if (pixels_max >= 0) {
		while (levels_max > 0 && pixels[levels_max] > pixels_max)
			--levels_max;
		width = widths[levels_max];
		height = heights[levels_max];
	}
	int total = width * height;
	int channels = color ? 3 : 1;
	int *buffers[3] = { 0, 0, 0 };
	int planes[3], missing[3 * 16];
	int offsets[16];
	int blocks = summary_offsets(offsets, pixels, levels);
	struct summary *sums = calloc(channels * (blocks ? blocks : 1), sizeof(struct summary));
	if (!sums) {
		message("could not allocate memory\n");
		goto fail;
	}
	for (int chan = 0; chan < channels; ++chan) {
		if (!(buffers[chan] = calloc(total, sizeof(int)))) {
			message("could not allocate memory\n");
			goto fail;
		}
	}
	for (int chan = 0; chan < channels; ++chan)
		if (decode_root(vli, buffers[chan], pixels[0]))
			goto root;
	for (int chan = 0; chan < channels; ++chan)
		if ((planes[chan] = get_vli(vli)) < 0 || planes[chan] > 29)
			goto root;
	int planes_max = 0;
	for (int chan = 0; chan < channels; ++chan)
		if (planes_max < planes[chan])
			planes_max = planes[chan];
	int maximum = levels > planes_max ? levels : planes_max;
	int layers_max = 2 * maximum - 1;
	for (int chan = 0; chan < channels; ++chan)
		for (int i = 0; i < levels; ++i)
			missing[chan * 16 + i] = planes[chan];
	int level = -1;
	struct rle_reader *rle = rle_reader(vli);
	if (!levels_max)
		goto end;
	if (!planes_max) {
		level = levels_max - 1;
		goto end;
	}
	if (planes_max == planes[0]) {
		int num = pixels[1] - pixels[0];
		level = 0;
		if (decode_plane(rle, buffers[0] + pixels[0], sums, num, planes[0] - 1))
			goto end;
		--missing[0];
	}
	for (int layers = 0; layers < layers_max; ++layers) {
		for (int l = 0, off = pixels[0],
			num = pixels[l + 1] - pixels[l];
			l < levels && l <= layers + 1; off += num, ++l,
			num = pixels[l + 1] - pixels[l]) {
			if (l >= levels_max)
				goto end;
			for (int chan = 0; chan < 1; ++chan) {
				int plane = planes_max - 1 - (layers + 1 - l);
				if (plane < 0 || plane >= planes[chan])
					continue;
				if (level < l)
					level = l;
				if (decode_plane(rle, buffers[chan] + off, sums + chan * blocks + offsets[l], num, plane))
					goto end;
				--missing[chan * 16 + l];
			}
		}
		for (int l = 0, off = pixels[0],
			num = pixels[l + 1] - pixels[l];
			l < levels && l <= layers; off += num, ++l,
			num = pixels[l + 1] - pixels[l]) {
			if (l >= levels_max)
				goto end;
			for (int chan = 1; chan < channels; ++chan) {
				int plane = planes_max - 1 - (layers - l);
				if (plane < 0 || plane >= planes[chan])
					continue;
				if (level < l)
					level = l;
				if (decode_plane(rle, buffers[chan] + off, sums + chan * blocks + offsets[l], num, plane))
					goto end;
				--missing[chan * 16 + l];
			}
		}
	}
end:
	free(sums);
	delete_rle_reader(rle);
	delete_vli_reader(vli);
	close_bits_reader(bits);
	close_bytes_reader(bytes);
	for (int chan = 0; chan < channels; ++chan)
		from_sign_magnitude(buffers[chan] + pixels[0], pixels[level + 1] - pixels[0]);
	levels = level + 1;
	width = widths[levels];
	height = heights[levels];
	total = pixels[levels];
	struct image *image = new_image(width, height, channels);
	int *temp = malloc(sizeof(int) * channels * total);
	if (!image || !temp) {
		message("could not allocate memory\n");
		free(temp);
		if (image)
			delete_image(image);
		for (int chan = 0; chan < channels; ++chan)
			free(buffers[chan]);
		return 0;
	}
	reconstruction(temp, buffers, missing, widths, heights, lengths, levels, channels);
	// only the root image has no levels to undo
	if (levels)
		inverse_transform(image->buffer, temp, min_len, width, height, width * channels, channels);
	else
		memcpy(image->buffer, temp, sizeof(int) * channels * total);
	for (int chan = 0; chan < channels; ++chan)
		free(buffers[chan]);
	free(temp);
	if (color)
		rgb_from_ycocg(image);
	return image;
root:
	if (bytes->pos >= bytes->size)
		message("data ends within the root image, which must be complete\n");
	else
		message("invalid root image\n");
fail:
	free(sums);
	for (int chan = 0; chan < channels; ++chan)
		free(buffers[chan]);
	delete_vli_reader(vli);
	close_bits_reader(bits);
	close_bytes_reader(bytes);
	return 0;
}

