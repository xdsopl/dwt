/*
Encoder for lossless image compression based on the discrete wavelet transformation

Copyright 2021 Ahmet Inan <xdsopl@gmail.com>
*/

#include "encoder.h"
#include "file.h"
#include "pnm.h"

int main(int argc, char **argv)
{
	if (argc != 3 && argc != 4) {
		fprintf(stderr, "usage: %s input.pnm output.dwt [CAPACITY]\n", argv[0]);
		return 1;
	}
	struct image *image = read_pnm(argv[1]);
	if (!image)
		return 1;
	int capacity = 0;
	if (argc >= 4)
		capacity = atoi(argv[3]);
	unsigned char *data;
	int size = dwt_encode(&data, image, capacity);
	delete_image(image);
	if (size < 0)
		return 1;
	int ret = !write_file(argv[2], data, size);
	free(data);
	return ret;
}
