/*
Run length encoding of mostly zero bits

Copyright 2021 Ahmet Inan <xdsopl@gmail.com>
*/

#pragma once

#include "vli.h"

struct rle_reader {
	struct vli_reader *vli;
	// zeros remaining before the next one, valid if ready
	int zeros;
	int ready;
};

struct rle_writer {
	struct vli_writer *vli;
	int cnt;
};

struct rle_reader *rle_reader(struct vli_reader *vli)
{
	struct rle_reader *rle = malloc(sizeof(struct rle_reader));
	rle->vli = vli;
	rle->zeros = 0;
	rle->ready = 0;
	return rle;
}

struct rle_writer *rle_writer(struct vli_writer *vli)
{
	struct rle_writer *rle = malloc(sizeof(struct rle_writer));
	rle->vli = vli;
	rle->cnt = 0;
	return rle;
}

int rle_flush(struct rle_writer *rle)
{
	return rle->cnt = put_vli(rle->vli, rle->cnt);
}

void delete_rle_reader(struct rle_reader *rle)
{
	if (rle->ready && rle->zeros > 0)
		message("%d zeros not read.\n", rle->zeros);
	free(rle);
}

void delete_rle_writer(struct rle_writer *rle)
{
	if (rle->cnt > 0)
		message("forgot to flush counter for %d zeros.\n", rle->cnt);
	free(rle);
}

int put_rle(struct rle_writer *rle, int b)
{
	if (rle->cnt < 0)
		return rle->cnt;
	if (b)
		return rle->cnt = put_vli(rle->vli, rle->cnt);
	rle->cnt++;
	return 0;
}

int rle_put_zeros(struct rle_writer *rle, int num)
{
	if (rle->cnt < 0)
		return rle->cnt;
	rle->cnt += num;
	return 0;
}

// return the number of zeros before the next one, reading the run length if needed
int rle_zeros(struct rle_reader *rle)
{
	if (!rle->ready) {
		int cnt = get_vli(rle->vli);
		if (cnt < 0)
			return cnt;
		rle->zeros = cnt;
		rle->ready = 1;
	}
	return rle->zeros;
}

// skip num zeros, at most as many as rle_zeros returned
void rle_skip_zeros(struct rle_reader *rle, int num)
{
	rle->zeros -= num;
}

int get_rle(struct rle_reader *rle)
{
	int zeros = rle_zeros(rle);
	if (zeros < 0)
		return zeros;
	if (zeros) {
		--rle->zeros;
		return 0;
	}
	rle->ready = 0;
	return 1;
}

int rle_put_bit(struct rle_writer *rle, int bit)
{
	if (rle->cnt < 0)
		return rle->cnt;
	if (rle->cnt > 0) {
		int ret = put_rle(rle, 1);
		if (ret)
			return ret;
	}
	return vli_put_bit(rle->vli, bit);
}

int rle_get_bit(struct rle_reader *rle)
{
	if (rle->ready) {
		if (rle->zeros)
			return -1;
		rle->ready = 0;
	}
	return vli_get_bit(rle->vli);
}

