/* core.h - the PDF engine (32-bit int, big or little-endian) */
#ifndef CORE_H
#define CORE_H
#include "../pdfcore.h"
typedef unsigned char u8;
typedef unsigned short u16;
typedef short i16;
typedef unsigned int u32;
typedef int i32;
typedef long long i64;
typedef unsigned long long u64;
#ifndef NULL
#define NULL ((void *)0)
#endif
void *memcpy(void *, const void *, unsigned long);
void *memset(void *, int, unsigned long);
void *memmove(void *, const void *, unsigned long);
int memcmp(const void *, const void *, unsigned long);
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* ---- memory: lists of blocks, freed together; no memory ends the call ---- */
typedef struct Blk { struct Blk *next, *prev; } Blk;
typedef struct { Blk *first; } Pool;
void *pool_alloc(Pool *l, i32 n);       /* zeroed */
void *pool_try(Pool *l, i32 n);         /* NULL without memory; not zeroed */
void *pool_grow(Pool *l, void *p, i32 old, i32 n);
void pool_free(Pool *l, void *p);
void pool_empty(Pool *l);
typedef struct Chunk { struct Chunk *next; i32 at, size; } Chunk;
typedef struct { Chunk *c; i32 used; } Arena;
void *ar_alloc(Arena *a, i32 n);
void ar_reset(Arena *a);                /* empties it, its first chunk kept */
void ar_free(Arena *a);
void fail(int code) __attribute__((noreturn));
extern Pool pg;                         /* the page's */

/* ---- objects ---- */
enum { T_NULL, T_BOOL, T_INT, T_REAL, T_STR, T_NAME, T_ARR, T_DICT, T_REF, T_STREAM, T_KW, T_END, T_CLOSE };
typedef struct Obj {
    i32 t, n;                           /* n: length; pairs; REF: generation */
    union { i32 i; float f; const char *s; struct Obj *a; } u;
} Obj;                                  /* STREAM: a[0] {n object number, u.i offset}, then the pairs */
typedef struct { const u8 *p, *e; Arena *ar; i32 num, gen; } Lex;       /* num: to decrypt strings; 0 not */
void lex(Lex *l, Obj *o);
extern const Obj nul;
const Obj *res(const Obj *o);           /* a REF's object */
const Obj *obj_get(i32 num);
const Obj *dget(const Obj *d, const char *k);
const Obj *dget2(const Obj *d, const char *k, const char *k2);
const Obj *aget(const Obj *a, i32 i);
float num(const Obj *o);
i32 inum(const Obj *o, i32 def);
int is_name(const Obj *o, const char *s);
int streq(const char *a, const char *b);
#define ISDICT(o) ((o)->t == T_DICT || (o)->t == T_STREAM)
/* a stream's bytes, filters undone; the last if it is a picture's own
   (DCT, CCITT, JBIG2, JPX) is left and named. In pool */
typedef struct { u8 *p; i32 n; const char *img; const Obj *parms; } Data;
int stream_get(const Obj *s, Pool *l, Data *d);
void run_filters(const Obj *dict, Pool *l, Data *d);    /* (inline pictures) */
/* a big picture's rows (rb bytes) one by one, never all in memory; 0: its
   filters are not for that */
int stream_rows(const Obj *s, i32 rb, void (*fn)(void *, const u8 *), void *arg);
extern i32 inflate_hint;                /* the length it will have */
int guard(void (*fn)(void *), void *arg);
void func_reset(void);
extern const u8 *file;
extern i32 filen;
extern i32 npages, *pagenum;
/* crypt.c */
int crypt_open(const Obj *enc, const Obj *id);
i32 crypt_do(int str, i32 num, i32 gen, const u8 *s, i32 n, u8 *d);     /* the length it has then */
extern int crypted;
/* filt.c */
u8 *inflate(Pool *l, const u8 *s, i32 n, i32 *out);

/* ---- drawing: device coordinates in 1/256 dots ---- */
typedef struct { i32 x, y; } Pt;
typedef struct {
    Pt *p; i32 n, cap;
    i32 *sub; i32 nsub, scap;           /* each contour's first point */
    Pool *pool;
} Path;
void path_reset(Path *p);
void path_move(Path *p, i32 x, i32 y);
void path_line(Path *p, i32 x, i32 y);
void path_quad(Path *p, i32 x1, i32 y1, i32 x2, i32 y2);
void path_cubic(Path *p, i32 x1, i32 y1, i32 x2, i32 y2, i32 x3, i32 y3);
typedef struct Mask { i32 refs, x0, y0, x1, y1, wb; u8 b[1]; } Mask;    /* a bit a dot */
typedef struct { i32 x0, y0, x1, y1; Mask *m; } Clip;
typedef struct Paint {
    u8 r, g, b, idx, alpha;
    u8 lut[17];                         /* over white */
    void (*fn)(struct Paint *, i32 x, i32 y, i32 n);    /* a gradient: idxs in span */
    u8 *span; void *arg;
} Paint;
void ras_begin(const PDCANVAS *c);
void paint_set(Paint *p, int r, int g, int b, int alpha);
void fill(const Path *p, int evenodd, Paint *pt, const Clip *c);
void fill_rect(i32 x0, i32 y0, i32 x1, i32 y1, Paint *pt, const Clip *c);       /* whole dots */
void clip_path(Clip *c, const Path *p, int evenodd);    /* a new mask (or box) */
void put_dot(i32 x, i32 y, int r, int g, int b, int a, const Clip *c);
int clip_has(const Clip *c, i32 x, i32 y);
u8 rgb_idx(int r, int g, int b);
u8 rgb_idx_soft(int r, int g, int b);
u8 rgb_idx_dither(int r, int g, int b, i32 x, i32 y);
typedef struct Glyph { struct Glyph *next; const void *font; i32 id; i16 x, y, w, h; u8 *b; } Glyph;
i32 ras_cover(const Path *p, i16 box[4], u8 *b, i32 max);       /* a glyph's coverage */
void put_glyph(const Glyph *g, i32 x, i32 y, Paint *pt, const Clip *c);
extern PDCANVAS cv;

/* ---- fonts ---- */
typedef struct Font {
    struct Font *next;
    i32 key, used;
    Pool pool;
    u8 kind;                            /* F_* */
    u8 multi;                           /* two-byte codes (or a CMap's) */
    u8 slant, embold;
    u16 gid[256];
    u16 w[256];                         /* 1/1000 em */
    i32 em;
    const u8 *d; i32 n;                 /* the program's data */
    /* TrueType */
    i32 loca, glyf, hmtx, cmap, maxp, longloca, nhm, ng, loctop, glytop;
    /* CFF, Type 1: charstrings and subroutines as offsets */
    i32 *cs, ncs, *subr, nsubr, *gsubr, ngsubr, leniv;
    i32 **fdsubr, *nfdsubr; u8 *fdsel;
    const char **names;                 /* Type 1, CFF: each glyph's */
    u16 *cids; i32 iscid;               /* CFF with CIDs: each glyph's */
    float fm[6];                        /* glyph space to em */
    /* Type 0 */
    const u8 *c2g; i32 nc2g;
    struct Range { u32 lo, hi, to; u8 len; } *cm; i32 ncm;      /* code to CID */
    struct Range *tu; i32 ntu;          /* code to Unicode (fonts not in the file) */
    i32 dw, nwr; struct WR { i32 lo, hi, w; } *wr;
    /* Type 3 */
    const Obj *t3;
} Font;
enum { F_NONE, F_TT, F_CFF, F_T1, F_T3 };
Font *font_get(const Obj *dict, i32 key);
void fonts_close(void);
i32 font_code(Font *f, const u8 **s, const u8 *e, i32 *gid, i32 *w);    /* the next code; its glyph, width */
/* a glyph's outline: m takes glyph space (1/em's) to 1/256 dots, 16.16 */
void glyph_path(Font *f, i32 gid, const i32 m[4], i32 ox, i32 oy, Path *p);
const char *enc_name(int enc, int code);        /* 0 Standard 1 WinAnsi 2 MacRoman 3 Symbol 4 Dingbats */
i32 name_uni(const char *n);
i32 cff_sid(const char **s, i32 sid);   /* a standard string */

/* ---- pictures (img.c) ---- */
typedef struct Gs Gs;
void draw_image(const Obj *dict, const u8 *inl, i32 inln, const Obj *resd, const float ctm[6], Paint *pt, const Clip *c);
extern int missing;
/* colours (page.c) */
typedef struct CS { u8 kind, n; struct CS *alt; const Obj *fn; u8 *pal; i32 hival; float range[4]; } CS;
CS *cs_get(const Obj *o, const Obj *resd);
void cs_rgb(const CS *c, const float *v, u8 rgb[3]);
extern int cs_level;
#endif
