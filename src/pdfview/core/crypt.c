/* crypt.c - files encrypted with no password to open them (only to change
   them): RC4 and AES of 128 bits, the standard handler to revision 4 */
#include "core.h"
int crypted;
static u8 key[32];
static int klen, aes_str, aes_stm, none_str, none_stm;

static void md5(const u8 *s, i32 n, u8 out[16])
{
    static const u8 rot[16] = { 7,12,17,22, 5,9,14,20, 4,11,16,23, 6,10,15,21 };
    static const u32 K[64] = {
        0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
        0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
        0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
        0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391 };
    u32 h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
    i32 tot = (n + 8) / 64 + 1, b, i;
    for (b = 0; b < tot; b++) {
        u32 w[16], a = h[0], B = h[1], c = h[2], d = h[3];
        for (i = 0; i < 64; i++) {
            i32 at = b * 64 + i;
            u8 v = at < n ? s[at] : at == n ? 0x80 : b == tot - 1 && i >= 56 && i < 60 ? (u32)n * 8 >> (i - 56) * 8 : 0;
            if (!(i & 3)) w[i >> 2] = 0;
            w[i >> 2] |= (u32)v << (i & 3) * 8;
        }
        for (i = 0; i < 64; i++) {
            u32 f, t;
            int g;
            if (i < 16) f = (B & c) | (~B & d), g = i;
            else if (i < 32) f = (d & B) | (~d & c), g = (5 * i + 1) & 15;
            else if (i < 48) f = B ^ c ^ d, g = (3 * i + 5) & 15;
            else f = c ^ (B | ~d), g = 7 * i & 15;
            f += a + K[i] + w[g];
            t = rot[(i >> 4) * 4 + (i & 3)];
            a = d, d = c, c = B, B += f << t | f >> (32 - t);
        }
        h[0] += a, h[1] += B, h[2] += c, h[3] += d;
    }
    for (i = 0; i < 16; i++) out[i] = h[i >> 2] >> (i & 3) * 8;
}
static void rc4(const u8 *k, int kn, const u8 *s, i32 n, u8 *d)
{
    u8 S[256], t;
    int i, j = 0;
    for (i = 0; i < 256; i++) S[i] = i;
    for (i = 0; i < 256; i++) j = (j + S[i] + k[i % kn]) & 255, t = S[i], S[i] = S[j], S[j] = t;
    for (i = j = 0; n-- > 0; ) {
        i = (i + 1) & 255, j = (j + S[i]) & 255;
        t = S[i], S[i] = S[j], S[j] = t;
        *d++ = *s++ ^ S[(S[i] + S[j]) & 255];
    }
}
/* AES, decoding only; the tables made the first time */
static u8 sb[256], isb[256];
static u8 xt(u8 a) { return a << 1 ^ (a & 0x80 ? 0x1B : 0); }
static u8 mul(u8 a, u8 b) { u8 r = 0; while (b) { if (b & 1) r ^= a; a = xt(a), b >>= 1; } return r; }
static void aes_tab(void)
{
    u8 p = 1, q = 1;
    if (sb[0]) return;
    do {
        u8 x;
        p = p ^ xt(p);
        q ^= q << 1, q ^= q << 2, q ^= q << 4;
        if (q & 0x80) q ^= 9;
        x = q ^ (u8)(q << 1 | q >> 7) ^ (u8)(q << 2 | q >> 6) ^ (u8)(q << 3 | q >> 5) ^ (u8)(q << 4 | q >> 4);
        sb[p] = x ^ 0x63, isb[x ^ 0x63] = p;
    } while (p != 1);
    sb[0] = 0x63, isb[0x63] = 0;
}
static i32 aes(const u8 *k, const u8 *s, i32 n, u8 *d)
{
    static u8 m9[256], mb[256], md[256], me[256];
    u8 rk[176], st[16], t[16];
    int i, r;
    i32 at;
    if (n < 32) return 0;
    aes_tab();
    if (!m9[1]) for (i = 0; i < 256; i++) m9[i] = mul(i, 9), mb[i] = mul(i, 11), md[i] = mul(i, 13), me[i] = mul(i, 14);
    memcpy(rk, k, 16);
    for (i = 16, r = 1; i < 176; i += 4) {
        u8 a = rk[i - 4], b = rk[i - 3], c = rk[i - 2], e = rk[i - 1];
        if (!(i & 15)) {
            u8 z = a;
            a = sb[b] ^ r, b = sb[c], c = sb[e], e = sb[z], r = xt(r);
        }
        rk[i] = rk[i - 16] ^ a, rk[i + 1] = rk[i - 15] ^ b, rk[i + 2] = rk[i - 14] ^ c, rk[i + 3] = rk[i - 13] ^ e;
    }
    for (at = 16; at + 16 <= n; at += 16) {
        for (i = 0; i < 16; i++) st[i] = s[at + i] ^ rk[160 + i];
        for (r = 9; r >= 0; r--) {
            for (i = 0; i < 16; i++) t[(i + (i & 3) * 4) & 15] = isb[st[i]];
            for (i = 0; i < 16; i++) t[i] ^= rk[r * 16 + i];
            if (!r) { memcpy(st, t, 16); break; }
            for (i = 0; i < 16; i += 4) {
                u8 a = t[i], b = t[i + 1], c = t[i + 2], e = t[i + 3];
                st[i] = me[a] ^ mb[b] ^ md[c] ^ m9[e], st[i + 1] = m9[a] ^ me[b] ^ mb[c] ^ md[e];
                st[i + 2] = md[a] ^ m9[b] ^ me[c] ^ mb[e], st[i + 3] = mb[a] ^ md[b] ^ m9[c] ^ me[e];
            }
        }
        for (i = 0; i < 16; i++) d[at - 16 + i] = st[i] ^ s[at - 16 + i];
    }
    at -= 16;
    i = at ? d[at - 1] : 0;
    return i >= 1 && i <= 16 ? at - i : at;
}

i32 crypt_do(int str, i32 num, i32 gen, const u8 *s, i32 n, u8 *d)
{
    u8 k[32], h[16];
    int a = str ? aes_str : aes_stm, kn;
    if (str ? none_str : none_stm) {
        memcpy(d, s, n);
        return n;
    }
    memcpy(k, key, klen);
    k[klen] = num, k[klen + 1] = num >> 8, k[klen + 2] = num >> 16, k[klen + 3] = gen, k[klen + 4] = gen >> 8;
    if (a) memcpy(k + klen + 5, "sAlT", 4);
    md5(k, klen + (a ? 9 : 5), h);
    kn = MIN(klen + 5, 16);
    if (a) return aes(h, s, n, d);
    rc4(h, kn, s, n, d);
    return n;
}

int crypt_open(const Obj *enc, const Obj *id)
{
    static const u8 pad[32] = { 0x28,0xBF,0x4E,0x5E,0x4E,0x75,0x8A,0x41,0x64,0x00,0x4E,0x56,0xFF,0xFA,0x01,0x08,
                                0x2E,0x2E,0x00,0xB6,0xD0,0x68,0x3E,0x80,0x2F,0x0C,0xA9,0xFE,0x64,0x53,0x69,0x7A };
    i32 v = inum(dget(enc, "V"), 0), r = inum(dget(enc, "R"), 0), p, i, k;
    const Obj *o = dget(enc, "O"), *u = dget(enc, "U"), *id0 = aget(id, 0), *po = dget(enc, "P");
    u8 b[32 + 32 + 4 + 64 + 4], h[16], x[32], y[32];
    if (!is_name(dget(enc, "Filter"), "Standard") || r < 2 || r > 4 || o->t != T_STR || o->n < 32 || u->t != T_STR || u->n < 16)
        return 0;
    p = po->t == T_REAL ? (i32)(u32)(i64)po->u.f : po->u.i;
    if (po->t == T_INT && po->u.i == 0x7FFFFFFF) p = -4;
    klen = r == 2 ? 5 : inum(dget(enc, "Length"), 40) / 8;
    aes_str = aes_stm = none_str = none_stm = 0;
    if (v == 4) {
        const Obj *cf = dget(enc, "CF");
        for (i = 0; i < 2; i++) {
            const Obj *n = dget(enc, i ? "StrF" : "StmF"), *m;
            int none, a;
            if (n->t != T_NAME || is_name(n, "Identity")) none = 1, a = 0;
            else {
                m = dget(dget(cf, n->u.s), "CFM");
                none = is_name(m, "None"), a = is_name(m, "AESV2");
                if (is_name(m, "AESV3")) return 0;
            }
            if (i) aes_str = a, none_str = none; else aes_stm = a, none_stm = none;
        }
        klen = 16;
    }
    if (klen < 5 || klen > 16) klen = 5;
    memcpy(b, pad, 32), memcpy(b + 32, o->u.s, 32);
    b[64] = p, b[65] = p >> 8, b[66] = p >> 16, b[67] = p >> 24;
    k = id0->t == T_STR ? MIN(id0->n, 64) : 0;
    memcpy(b + 68, id0->u.s, k);
    k += 68;
    if (r >= 4 && dget(enc, "EncryptMetadata")->t == T_BOOL && !dget(enc, "EncryptMetadata")->u.i)
        memset(b + k, 255, 4), k += 4;
    md5(b, k, h);
    if (r >= 3) for (i = 0; i < 50; i++) md5(h, klen, h);
    memcpy(key, h, klen);
    /* the empty password is right if it makes U */
    if (r == 2) {
        rc4(key, klen, pad, 32, x);
        if (memcmp(x, u->u.s, 32)) return 0;
    } else {
        memcpy(b, pad, 32), memcpy(b + 32, id0->u.s, k = id0->t == T_STR ? MIN(id0->n, 64) : 0);
        md5(b, 32 + k, x);
        for (i = 0; i < 20; i++) {
            u8 kk[16];
            for (k = 0; k < klen; k++) kk[k] = key[k] ^ i;
            rc4(kk, klen, x, 16, y), memcpy(x, y, 16);
        }
        if (memcmp(x, u->u.s, 16)) return 0;
    }
    crypted = 1;
    return 1;
}
