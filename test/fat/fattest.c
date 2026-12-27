/* fattest.c IMAGE - kernel/fat.c on a PC, over a disk image; commands on
   stdin (tools/fattest.py) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../kernel/fat.h"
static FILE *f;
FU fat_rdtrack(int d, int t, int spt, FB *b)
{ (void)d; fseek(f, (long)t * spt * 512, SEEK_SET); return fread(b, 512, spt, f) == (size_t)spt ? (1u << spt) - 1 : 0; }
int fat_wrtrack(int d, int t, int spt, const FB *b)
{ (void)d; fseek(f, (long)t * spt * 512, SEEK_SET); return fwrite(b, 512, spt, f) != (size_t)spt; }
int fat_canwrite(int d) { (void)d; return 1; }
void fat_now(FU *d, FU *t) { *d = (46 << 9) | (12 << 5) | 27, *t = 12 << 11; }
FB *fat_mem(FU n) { return malloc(n); }
int main(int n, char **v)
{
    static char l[2000], *a, *b, *c;
    static FB buf[70000];
    FATENT e;
    (void)n;
    f = fopen(v[1], "r+b");
    printf("mount %d\n", fat_mount(0));
    while (fgets(l, sizeof l, stdin)) {
        l[strcspn(l, "\n")] = 0;
        a = strtok(l, "\t"), b = strtok(0, "\t"), c = strtok(0, "\t");
        if (!strcmp(a, "put") || !strcmp(a, "mod")) {   /* mod: written over from a place */
            FILE *g = fopen(b, "rb");
            FL h = fat_open(0, c, *a == 'p'), k, w, at = 0, r = 0;
            char *o = strtok(0, "\t");
            if (h >= 0 && o) fat_seek(h, atoi(o), 0);
            while (h >= 0 && (k = (FL)fread(buf, 1, 1 + (at * 7919 + 333) % 9000, g)) > 0) {
                w = fat_write(h, buf, k);
                if (w != k) { r = 1; break; }
                at += k;
            }
            if (h >= 0) fat_close(h);
            fclose(g);
            printf("%s %d\n", a, h < 0 ? -1 : (int)r);
        } else if (!strcmp(a, "get")) {
            FL h = fat_open(0, b, 0), k;
            FILE *g = fopen(c, "wb");
            if (h >= 0) { while ((k = fat_read(h, buf, 1 + rand() % 7000)) > 0) fwrite(buf, 1, k, g); fat_close(h); }
            fclose(g);
            printf("get %d\n", h < 0 ? -1 : 0);
        } else if (!strcmp(a, "del")) printf("del %d\n", fat_unlink(0, b));
        else if (!strcmp(a, "mv")) printf("mv %d\n", fat_rename(0, b, c));
        else if (!strcmp(a, "md")) printf("md %d\n", fat_mkdir(0, b));
        else if (!strcmp(a, "rd")) printf("rd %d\n", fat_rmdir(0, b));
        else if (!strcmp(a, "label")) printf("label %d\n", fat_label(0, b));
        else if (!strcmp(a, "init")) printf("init %d\n", fat_init(0, atoi(b), c));
        else if (!strcmp(a, "flush")) printf("flush %d\n", fat_flush(0));
        else if (!strcmp(a, "vol")) { char t[14]; FU x, y; fat_volume(0, t, &x, &y); printf("vol %s %u %u\n", t, x, y); }
        else if (!strcmp(a, "ls")) {
            FL h = fat_findfirst(0, b, &e);
            if (h) do printf("  %s\t%s\t%u\t%u\n", e.name, e.real, e.attr, e.size); while (fat_findnext(h, &e));
            printf("ls end\n");
        }
    }
    printf("flush %d\n", fat_flush(0));
    return 0;
}
