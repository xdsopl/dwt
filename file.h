/*
Read and write whole files

Copyright 2026 Ahmet Inan <xdsopl@gmail.com>
*/

#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <limits.h>

unsigned char *read_file(const char *name, int *size)
{
	FILE *file = stdin;
	if (name[0] != '-' || name[1])
		file = fopen(name, "rb");
	if (!file) {
		fprintf(stderr, "could not open \"%s\" file to read\n", name);
		return 0;
	}
	unsigned char *data = 0;
	int cnt = 0, len = 0;
	while (1) {
		if (cnt == len) {
			if (len > INT_MAX / 2) {
				fprintf(stderr, "file \"%s\" too large\n", name);
				goto fail;
			}
			len = len ? 2 * len : 65536;
			unsigned char *tmp = realloc(data, len);
			if (!tmp) {
				fprintf(stderr, "could not allocate memory\n");
				goto fail;
			}
			data = tmp;
		}
		int ret = fread(data + cnt, 1, len - cnt, file);
		cnt += ret;
		if (cnt < len)
			break;
	}
	if (ferror(file)) {
		fprintf(stderr, "could not read from file \"%s\"\n", name);
		goto fail;
	}
	if (file != stdin)
		fclose(file);
	*size = cnt;
	return data;
fail:
	if (file != stdin)
		fclose(file);
	free(data);
	return 0;
}

int write_file(const char *name, const unsigned char *data, int size)
{
	FILE *file = stdout;
	if (name[0] != '-' || name[1])
		file = fopen(name, "wb");
	if (!file) {
		fprintf(stderr, "could not open \"%s\" file to write\n", name);
		return 0;
	}
	int ret = (int)fwrite(data, 1, size, file) == size;
	if (file == stdout)
		ret &= !fflush(file);
	else
		ret &= !fclose(file);
	if (!ret)
		fprintf(stderr, "could not write to file \"%s\"\n", name);
	return ret;
}
