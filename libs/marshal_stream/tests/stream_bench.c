/* Deterministic codec microbenchmark. Run with make bench. */
#include <stdio.h>
#include <time.h>

#define MARSHAL_STREAM_IMPLEMENTATION
#define MARSHAL_STREAM_USE_ZSTD
#include "marshal_stream.h"

#define FRAME_BYTES 32768u
#define RUNS 2000u

static MsU8 base[FRAME_BYTES], frame[FRAME_BYTES], decoded[FRAME_BYTES];
static MsU8 wire[FRAME_BYTES + 1u], scratch[MS_BLOCK_LIMIT];

static int measure(MsCodec *codec, const char *name, const MsU8 *baseline)
{
    MsU32 i, size, packets, bytes;
    clock_t start, middle, end;
    double us = 1000000.0 / ((double)CLOCKS_PER_SEC * RUNS);

    start = clock();
    size = 0u;
    for (i = 0u; i < RUNS; i++)
    {
        size = ms_frame_encode(codec, wire, (MsU32)sizeof wire, frame, baseline, FRAME_BYTES);
        if (size == 0u) return 0;
    }
    middle = clock();
    for (i = 0u; i < RUNS; i++)
        if (!ms_frame_decode(codec, decoded, FRAME_BYTES, baseline, wire, size)) return 0;
    end = clock();
    if (memcmp(frame, decoded, FRAME_BYTES) != 0) return 0;
    packets = 1u + (size - 1u) / (MS_DATAGRAM - MS_HEADER_BYTES);
    bytes = size + packets * MS_HEADER_BYTES;
    printf("%-13s %7u %7u %9.1f %11.2f %11.2f\n", name, size, packets,
           (double)bytes * 60.0 / 1024.0, (double)(middle - start) * us, (double)(end - middle) * us);
    return 1;
}

int main(void)
{
    MsCodec codec;
    MsU32 i;
    int zstd, ok;
    for (i = 0u; i < FRAME_BYTES; i++) base[i] = (MsU8)(i % 251u);
    for (zstd = 0; zstd <= 1; zstd++)
    {
        if (!ms_codec_init(&codec, scratch, MS_BLOCK_LIMIT, zstd, zstd)) return 1;
        printf("32 KiB frame, %u iterations, Zstd %s\n", RUNS, zstd ? "on" : "off");
        puts("case            bytes packets     KiB/s   encode us   decode us");
        memcpy(frame, base, FRAME_BYTES);
        ok = measure(&codec, "keyframe", NULL) && measure(&codec, "unchanged", base);
        for (i = 0u; i < FRAME_BYTES; i += 1024u) frame[i]++;
        ok = ok && measure(&codec, "32 blocks", base);
        for (i = 0u; i < FRAME_BYTES; i++) frame[i] = (MsU8)(base[i] ^ 0x55u);
        ok = ok && measure(&codec, "all blocks", base);
        ms_codec_destroy(&codec);
        if (!ok) return 1;
    }
    return 0;
}
