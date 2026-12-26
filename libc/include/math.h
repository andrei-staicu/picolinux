#pragma once
#define M_PI 3.14159265358979f
#define M_E 2.71828182845905f
#define M_SQRT2 1.41421356237310f
#define HUGE_VALF 1e39f
#define INFINITY 1e39f
#define NAN (0.0f / 0.0f)
#define isnan(x) ((x) != (x))
#define isinf(x) ((x) > 3.4028235e38f || (x) < -3.4028235e38f)
#ifdef __cplusplus
extern "C" {
#endif
float sinf(float), cosf(float), tanf(float), asinf(float), acosf(float), atanf(float), sinhf(float), coshf(float), tanhf(float), expf(float), logf(float), log2f(float), log10f(float), sqrtf(float), cbrtf(float), floorf(float), ceilf(float), roundf(float), truncf(float), fabsf(float), atan2f(float, float), powf(float, float), hypotf(float, float), fmodf(float, float);
#ifdef __cplusplus
}
#endif
/* numbers have 32 bits here: the names without f are the same functions */
#define sin(x) sinf(x)
#define cos(x) cosf(x)
#define tan(x) tanf(x)
#define asin(x) asinf(x)
#define acos(x) acosf(x)
#define atan(x) atanf(x)
#define sinh(x) sinhf(x)
#define cosh(x) coshf(x)
#define tanh(x) tanhf(x)
#define exp(x) expf(x)
#define log(x) logf(x)
#define log2(x) log2f(x)
#define log10(x) log10f(x)
#define sqrt(x) sqrtf(x)
#define cbrt(x) cbrtf(x)
#define floor(x) floorf(x)
#define ceil(x) ceilf(x)
#define round(x) roundf(x)
#define trunc(x) truncf(x)
#define fabs(x) fabsf(x)
#define atan2(x, y) atan2f(x, y)
#define pow(x, y) powf(x, y)
#define hypot(x, y) hypotf(x, y)
#define fmod(x, y) fmodf(x, y)
