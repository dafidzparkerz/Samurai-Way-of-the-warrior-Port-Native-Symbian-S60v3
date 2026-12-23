/* The few C library functions the engine uses, for the Symbian build: no Open C is needed.
   The maths is single precision with errors near 1e-7 (range reduction plus short polynomials). */
#include <string.h>
#include <math.h>

extern "C" {

size_t strlen(const char *s) { const char *p = s; while (*p) p++; return (size_t)(p - s); }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, size_t n) { while (n && *a && *a == *b) { a++; b++; n--; } return n ? (unsigned char)*a - (unsigned char)*b : 0; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++) != 0) ; return r; }
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    for (; n; n--, p++, q++) if (*p != *q) return *p - *q;
    return 0;
}

/* ---- maths ---- */
#define PI_2_HI 1.5707962513f              /* pi / 2 in two parts, for an exact reduction */
#define PI_2_LO 7.5497894159e-08f
#define PI_F 3.14159265f

float fabsf(float x) { return x < 0 ? -x : x; }
float floorf(float x)
{
    if (x > 8388608.0f || x < -8388608.0f) return x;
    float f = (float)(int)x; return f > x ? f - 1 : f;
}
float ceilf(float x)
{
    if (x > 8388608.0f || x < -8388608.0f) return x;
    float f = (float)(int)x; return f < x ? f + 1 : f;
}
float fmodf(float x, float y)
{
    if (y == 0) return 0;
    float q = x / y; q = q < 0 ? ceilf(q) : floorf(q);
    return x - q * y;
}
float sqrtf(float v)
{
    if (v <= 0) return 0;
    union { float f; unsigned int i; } u; u.f = v;
    u.i = (u.i >> 1) + 0x1fbd1df5u;             /* first guess, then Newton */
    u.f = 0.5f * (u.f + v / u.f); u.f = 0.5f * (u.f + v / u.f);
    return 0.5f * (u.f + v / u.f);
}
static float sin_k(float r) { float q = r * r; return r * (1 + q * (-1.6666667e-1f + q * (8.3333333e-3f + q * (-1.9841270e-4f + q * 2.7557319e-6f)))); }
static float cos_k(float r) { float q = r * r; return 1 + q * (-0.5f + q * (4.1666667e-2f + q * (-1.3888889e-3f + q * (2.4801587e-5f + q * -2.7557319e-7f)))); }
static int reduce(float x, float &r)
{
    float k = x * 0.63661977f;                  /* x / (pi / 2), rounded */
    int n = (int)(k < 0 ? k - 0.5f : k + 0.5f);
    r = (x - n * PI_2_HI) - n * PI_2_LO;
    return n;
}
float sinf(float x)
{
    float r; int n = reduce(x, r) & 3;
    return n == 0 ? sin_k(r) : n == 1 ? cos_k(r) : n == 2 ? -sin_k(r) : -cos_k(r);
}
float cosf(float x)
{
    float r; int n = reduce(x, r) & 3;
    return n == 0 ? cos_k(r) : n == 1 ? -sin_k(r) : n == 2 ? -cos_k(r) : sin_k(r);
}
float tanf(float x) { float c = cosf(x); return c == 0 ? 1e30f : sinf(x) / c; }
float atanf(float x)
{
    bool neg = x < 0; if (neg) x = -x;
    float off = 0;
    if (x > 1) { x = 1 / x; off = -1; }          /* atan x = pi/2 - atan(1/x) */
    float base = 0;
    if (x > 0.41421356f) { x = (x - 1) / (x + 1); base = PI_F / 4; }
    float q = x * x;
    float r = x * (1 + q * (-0.33333333f + q * (0.2f + q * (-0.14285714f + q * (0.11111111f + q * (-0.09090909f + q * (0.07692308f + q * -0.06666667f)))))));
    r += base;
    if (off) r = PI_F / 2 - r;
    return neg ? -r : r;
}
float atan2f(float y, float x)
{
    if (x == 0) return y > 0 ? PI_F / 2 : y < 0 ? -PI_F / 2 : 0;
    float a = atanf(y / x);
    if (x < 0) a += y < 0 ? -PI_F : PI_F;
    return a;
}
float asinf(float x) { if (x >= 1) return PI_F / 2; if (x <= -1) return -PI_F / 2; return atan2f(x, sqrtf(1 - x * x)); }
float acosf(float x) { if (x >= 1) return 0; if (x <= -1) return PI_F; return atan2f(sqrtf(1 - x * x), x); }
float expf(float x)
{
    if (x > 88) return 1e38f; if (x < -87) return 0;
    float k = x * 1.44269504f; int n = (int)(k < 0 ? k - 0.5f : k + 0.5f);
    float r = x - n * 0.69314718f;
    float e = 1 + r * (1 + r * (0.5f + r * (1.6666667e-1f + r * (4.1666667e-2f + r * (8.3333333e-3f + r * 1.3888889e-3f)))));
    union { float f; int i; } u; u.i = (n + 127) << 23;
    return e * u.f;
}
float logf(float x)
{
    if (x <= 0) return -1e30f;
    union { float f; int i; } u; u.f = x;
    int e = ((u.i >> 23) & 255) - 127; u.i = (u.i & 0x007fffff) | 0x3f800000;   /* x = m * 2^e, m in [1, 2) */
    float m = u.f; if (m > 1.41421356f) { m *= 0.5f; e++; }
    float s = (m - 1) / (m + 1), q = s * s;
    float l = 2 * s * (1 + q * (0.33333333f + q * (0.2f + q * (0.14285714f + q * 0.11111111f))));
    return l + e * 0.69314718f;
}
float powf(float x, float y)
{
    if (y == 0) return 1; if (x == 0) return 0;
    if (x < 0) { int n = (int)y; if ((float)n != y) return 0; float r = expf(y * logf(-x)); return n & 1 ? -r : r; }
    return expf(y * logf(x));
}

}
