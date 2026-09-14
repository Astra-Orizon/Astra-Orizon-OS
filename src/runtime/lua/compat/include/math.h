#ifndef ASTRA_MATH_H
#define ASTRA_MATH_H

#define HUGE_VAL (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())

float fabsf(float value);
float floorf(float value);
float ceilf(float value);
float fmodf(float dividend, float divisor);
float powf(float base, float exponent);
float ldexpf(float value, int exponent);
float frexpf(float value, int *exponent);

#endif
