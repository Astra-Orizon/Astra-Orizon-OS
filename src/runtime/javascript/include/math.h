#define NAN (__builtin_nan(""))
#define INFINITY (__builtin_inf())
#define isnan(x) __builtin_isnan(x)
#define isfinite(x) __builtin_isfinite(x)
#define isinf(x) __builtin_isinf(x)
#define signbit(x) __builtin_signbit(x)
#define M_PI 3.14159265358979323846
double fabs(double),floor(double),ceil(double),trunc(double),sqrt(double);
double sin(double),cos(double),tan(double),asin(double),acos(double),atan(double);
double atan2(double,double),pow(double,double),fmod(double,double);
double exp(double),expm1(double),log(double),log2(double),log10(double),log1p(double);
double sinh(double),cosh(double),tanh(double),asinh(double),acosh(double),atanh(double);
double cbrt(double),round(double),nearbyint(double);
double fmax(double,double),fmin(double,double),copysign(double,double);
double ldexp(double,int);
long lrint(double);
double hypot(double,double);
