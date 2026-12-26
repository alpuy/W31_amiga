/*
 * fpu.c - w16 Calculator: floating-point helpers, in double precision with
 * no coprocessor (the A1200's 68EC020 has none; w16's own use the x87).
 */
#include "calc.h"

typedef union { double d; unsigned long w[2]; } DBL;       /* w[0]: sign, exponent */
#define LN2HI 6.93147180369123816490e-01
#define LN2LO 1.90821492927058770002e-10
#define PI    3.14159265358979323846

void fp_init(void) {}

/* the EXT keeps a double */
static void put(EXT *e, double v) { DBL d; int i; d.d = v; for (i = 0; i < 8; i++) e->b[i] = ((unsigned char *)&d)[i]; }
static double get(const EXT *e) { DBL d; int i; for (i = 0; i < 8; i++) ((unsigned char *)&d)[i] = e->b[i]; return d.d; }

/* d digits after the point: the scale kept as 10, 100, ... (exact) */
void fp_frac_start(EXT *sc) { put(sc, 10.0); }
double fp_frac_digit(double x, int d, EXT *sc)
{
    double s = get(sc), r = x + (double)d / s;
    put(sc, s * 10.0);
    return r;
}

double fp_trunc(double x)
{
    DBL d;
    int e;
    d.d = x;
    e = (int)((d.w[0] >> 20) & 0x7FF) - 1023;
    if (e < 0) return 0;
    if (e >= 52) return x;
    if (e <= 20) {
        d.w[0] &= ~(0x000FFFFFUL >> e);
        d.w[1] = 0;
    } else
        d.w[1] &= ~(0xFFFFFFFFUL >> (e - 20));
    return d.d;
}
double fp_floor(double x) { double t = fp_trunc(x); return t > x ? t - 1 : t; }

/* 10^n, n 0..400: from the exact powers, few roundings */
static double pow10d(int n)
{
    static const double p1[] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12,
                                 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };
    static const double p2[] = { 1e16, 1e32, 1e64, 1e128, 1e256 };
    double r = p1[n & 15];
    int i;
    for (i = 0, n >>= 4; n; n >>= 1, i++)
        if (n & 1) r *= p2[i];
    return r;
}
/* a * 10^n with n of either sign and beyond the range of 10^|n| alone */
static double scale10(double a, int n)
{
    if (n > 300) { a *= 1e300; n -= 300; }
    if (n < -300) { a /= 1e300; n += 300; }
    return n < 0 ? a / pow10d(-n) : a * pow10d(n);
}

int fp_ilog10(double a)
{
    int e = (int)fp_trunc(fp_log10(a));         /* chopped, as the x87's */
    int k;
    /* the powers themselves exactly */
    for (k = e - 1; k <= e + 1; k++)
        if (scale10(1.0, k) == a) return k;
    return e;
}

int fp_digits(double a, int n, char *out)
{
    double v = scale10(a, n), q;
    char t[32];
    int k = 0, i;
    q = fp_trunc(v);
    if (v - q > 0.5 || (v - q == 0.5 && q - 2 * fp_trunc(q / 2) != 0)) q += 1;
    do {
        /* four digits at a time */
        double h = fp_trunc(q / 10000.0);
        long r = (long)(q - h * 10000.0);
        if (r < 0) r += 10000, h -= 1;
        for (i = 0; i < 4 && (h != 0 || r || i == 0); i++) {
            t[k++] = (char)('0' + r % 10);
            r /= 10;
        }
        q = h;
    } while (q != 0 && k < 28);
    for (i = 0; i < k; i++) out[i] = t[k - 1 - i];
    out[k] = 0;
    return k;
}

double fp_sqrt(double x)
{
    DBL d;
    double r, e;
    int i;
    if (!(x > 0) || fp_isinf(x)) return x;
    d.d = x;
    d.w[0] = (d.w[0] >> 1) + 0x1FF80000UL;
    r = d.d;
    for (i = 0; i < 6; i++) {
        e = 0.5 * (r + x / r);
        if (e == r) break;
        r = e;
    }
    /* whole squares give whole roots */
    e = fp_floor(r + 0.5);
    return e * e == x ? e : r;
}

double fp_ln(double x)
{
    DBL d;
    long k;
    double f, s, z, w, r;
    d.d = x;
    k = (long)(d.w[0] >> 20) - 1023;
    if (k == -1023) { d.d = x * 18014398509481984.0; k = (long)(d.w[0] >> 20) - 1023 - 54; }
    d.w[0] = (d.w[0] & 0xFFFFF) | 0x3FF00000UL;
    if (d.d > 1.41421356237309504880) { d.d *= 0.5; k++; }
    f = d.d - 1.0;
    s = f / (2.0 + f);
    z = s * s, w = z * z;
    r = z * (6.666666666666735130e-01 + w * (2.857142874366239149e-01 + w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)))
        + w * (3.999999999940941908e-01 + w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01));
    w = 0.5 * f * f;
    return k * LN2HI - ((w - (s * (w + r) + k * LN2LO)) - f);
}
double fp_log10(double x)
{
    double r = fp_ln(x) * 4.34294481903251816668e-01, n = fp_floor(r + 0.5), d = r - n;
    if (d < 0) d = -d;
    if (d < 1e-13 && n > -300 && n < 300 && scale10(1.0, (int)n) == x) return n;
    return r;
}

double fp_exp(double x)
{
    DBL d;
    long k;
    double hi, lo, r, t, c;
    if (x > 709.782712893383973096) { d.w[0] = 0x7FF00000UL, d.w[1] = 0; return d.d; }
    if (x < -745.13321910194110842) return 0;
    k = (long)(x * 1.44269504088896338700 + (x < 0 ? -0.5 : 0.5));
    hi = x - k * LN2HI, lo = k * LN2LO;
    r = hi - lo;
    t = r * r;
    c = r - t * (1.66666666666666019037e-01 + t * (-2.77777777770155933842e-03 + t * (6.61375632143793436117e-05 + t * (-1.65339022054652515390e-06 + t * 4.13813679705723846039e-08))));
    d.d = 1.0 - ((lo - (r * c) / (2.0 - c)) - hi);
    if (k >= -1021) {
        if (k == 1024) { d.d *= 2; k--; }
        d.w[0] += (unsigned long)k << 20;
        return d.d;
    }
    d.w[0] += (unsigned long)(k + 1000) << 20;
    d.d *= 9.33263618503218878990e-302;
    return d.d;
}

static double ipow(double b, long n)
{
    double r = 1;
    for (; n; n >>= 1, b *= b)
        if (n & 1) r *= b;
    return r;
}
double fp_exp10(double x)
{
    double n = fp_trunc(x);
    if (n == x && x >= -400 && x <= 400) return scale10(1.0, (int)x);
    return fp_exp(x * 2.30258509299404568402);
}
double fp_pow(double x, double y)
{
    double n = fp_trunc(y);
    if (n == y && y > -1024 && y < 1024) {
        double r = ipow(x, (long)(y < 0 ? -y : y));
        return y < 0 ? 1 / r : r;
    }
    return fp_exp(y * fp_ln(x));
}
double fp_pow10i(double m, int e) { return scale10(m, e); }
double fp_pi(void) { return PI; }

/* sin and cos on [-pi/4, pi/4] */
static double ks(double x)
{
    double z = x * x;
    return x + x * z * (-1.66666666666666324348e-01 + z * (8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 + z * (2.75573137070700676789e-06 + z * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10)))));
}
static double kc(double x)
{
    double z = x * x;
    return 1.0 - (0.5 * z - z * z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * (2.48015872894767294178e-05 + z * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 - z * 1.13596475577881948265e-11))))));
}
static double trig(double x, int fn)
{
    /* x - q pi/2 with pi/2 in three parts */
    double q = fp_floor(x * 6.36619772367581382433e-01 + 0.5), r, s, c;
    int o;
    r = ((x - q * 1.57079632673412561417e+00) - q * 6.07710050630396597660e-11) - q * 2.02226624879595063154e-21;
    o = (int)(q - 4 * fp_floor(q / 4));
    s = ks(r), c = kc(r);
    if (o & 1) { double t = s; s = c; c = -t; }
    if (o & 2) s = -s, c = -c;
    return fn == 0 ? s : fn == 1 ? c : s / c;
}
double fp_sin(double x) { return trig(x, 0); }
double fp_cos(double x) { return trig(x, 1); }
double fp_tan(double x) { return trig(x, 2); }

static double at(double x)              /* 0 <= x <= 1 */
{
    double add = 0, z, w, s1, s2;
    if (x >= 0.6875) add = 7.85398163397448278999e-01, x = (x - 1) / (x + 1);
    else if (x >= 0.4375) add = 4.63647609000806093515e-01, x = (2 * x - 1) / (2 + x);
    z = x * x, w = z * z;
    s1 = z * (3.33333333333329318027e-01 + w * (1.42857142725034663711e-01 + w * (9.09088713343650656196e-02 + w * (6.66107313738753120669e-02 + w * (4.97687799461593236017e-02 + w * 1.62858201153657823623e-02)))));
    s2 = w * (-1.99999999998764832476e-01 + w * (-1.11111104054623557880e-01 + w * (-7.69187620504482999495e-02 + w * (-5.83357013379057348645e-02 + w * -3.65315727442169155270e-02))));
    return add + (x - x * (s1 + s2));
}
double fp_atan2(double y, double x)
{
    double r, ay = y < 0 ? -y : y, ax = x < 0 ? -x : x;
    if (ay == 0 && ax == 0) return 0;
    r = ay > ax ? PI / 2 - at(ax / ay) : at(ay / ax);
    if (x < 0) r = PI - r;
    return y < 0 ? -r : r;
}

int fp_isinf(double x) { DBL d; d.d = x; return (d.w[0] & 0x7FF00000UL) == 0x7FF00000UL; }

double fp_fmod(double x, double y)
{
    double a = x < 0 ? -x : x, b = y < 0 ? -y : y;
    if (b == 0 || fp_isinf(a)) return 0;
    while (a >= b) {
        /* the largest b * 2^k <= a taken away: exact */
        DBL p, q;
        long k;
        p.d = a, q.d = b;
        k = (long)(p.w[0] >> 20) - (long)(q.w[0] >> 20);
        if (k > 0) q.w[0] += (unsigned long)k << 20;
        if (q.d > a) q.w[0] -= 0x100000UL;
        a -= q.d;
    }
    return x < 0 ? -a : a;
}

U32 fp_lowbits(double x)
{
    double a = fp_trunc(x < 0 ? -x : x), h = fp_floor(a / 4294967296.0);
    unsigned long v = (unsigned long)(a - h * 4294967296.0);
    return x < 0 ? 0UL - v : v;
}
