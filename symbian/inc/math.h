/* Single precision maths for the Symbian build (symbian/src/slibc.cpp): no Open C needed. */
#ifndef SAM_MATH_H
#define SAM_MATH_H
#ifdef __cplusplus
extern "C" {
#endif
float sinf(float x); float cosf(float x); float tanf(float x);
float asinf(float x); float acosf(float x); float atanf(float x); float atan2f(float y, float x);
float sqrtf(float x); float fabsf(float x); float floorf(float x); float ceilf(float x); float fmodf(float x, float y);
float expf(float x); float logf(float x); float powf(float x, float y);
#ifdef __cplusplus
}
#endif
#endif
