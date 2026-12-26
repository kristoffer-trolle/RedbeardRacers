/* brw_rip: the C ripper on the PC (a test: its output must equal tools/ripper/rip.py's, tools/dev/rip_check.py)
 *   brw_rip <iso | folder with data1.cab + data1.hdr> <out>
 *   brw_rip --pack <used_files.txt> <out> <root> [<root> ...]
 *   brw_rip --adpcm <folder> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rip.h"

int main(int argc, char **argv) {
    char err[300];
    if (argc >= 5 && !strcmp(argv[1], "--pack")) {
        FILE *f = fopen(argv[2], "rb");
        if (!f) return 2;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *u = calloc(1, (size_t)n + 1);
        if (fread(u, 1, (size_t)n, f) != (size_t)n) return 2;
        fclose(f);
        if (rip_pack((const char *const *)argv + 4, argc - 4, u, argv[3], NULL, err, sizeof err)) {
            printf("pack failed: %s\n", err);
            return 1;
        }
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--adpcm")) {
        rip_adpcm(argv[2]);
        return 0;
    }
    if (argc < 3) {
        printf("usage: brw_rip <disc> <out> | --pack <used> <out> <root>...\n");
        return 2;
    }
    if (rip_disc(argv[1], argv[2], NULL, err, sizeof err)) {
        printf("rip failed: %s\n", err);
        return 1;
    }
    return 0;
}
