/* Astra double-precision x87 backend. This initial backend is not a
 * correctly-rounded libm: extreme transcendental inputs need further work. */
#include <math.h>
double fabs(double x){return __builtin_fabs(x);}
double copysign(double x,double y){return __builtin_copysign(x,y);}
double sqrt(double x){double r;__asm__("fsqrt":"=t"(r):"0"(x));return r;}
double nearbyint(double x){double r;__asm__("frndint":"=t"(r):"0"(x));return r;}
static double rounded(double x,unsigned short mode){unsigned short old,next;double r;__asm__ volatile("fnstcw %0":"=m"(old));next=(old&~0x0c00)|mode;__asm__ volatile("fldcw %0"::"m"(next));__asm__ volatile("frndint":"=t"(r):"0"(x));__asm__ volatile("fldcw %0"::"m"(old));return r;}
double floor(double x){return rounded(x,0x400);}
double ceil(double x){return rounded(x,0x800);}
double trunc(double x){return rounded(x,0xc00);}
long lrint(double x){long r;__asm__("fistpl %0":"=m"(r):"t"(x):"st");return r;}
double round(double x){return copysign(floor(fabs(x)+0.5),x);}
double log2(double x){double r;__asm__("fyl2x":"=t"(r):"0"(x),"u"(1.0):"st(1)");return r;}
double log(double x){return log2(x)*0.69314718055994530942;}
double log10(double x){return log2(x)*0.30102999566398119521;}
double ldexp(double x,int n){double r;__asm__("fscale":"=t"(r):"0"(x),"u"((double)n));return r;}
double exp(double x){if(isnan(x))return x;if(x>709.782712893384)return INFINITY;if(x< -745.133219101941)return 0;double y=x*1.4426950408889634074,n=floor(y),r;__asm__("f2xm1":"=t"(r):"0"(y-n));return ldexp(r+1,(int)n);}
double expm1(double x){if(fabs(x)<1e-5){double term=x,sum=x;for(int k=2;k<12;k++){term*=x/k;sum+=term;}return sum;}return exp(x)-1;}
double log1p(double x){if(fabs(x)<1e-5){double term=x,sum=x;for(int k=2;k<12;k++){term*= -x;sum+=term/k;}return sum;}return log(1+x);}
double fmod(double x,double y){double r;unsigned short status;__asm__ volatile("1: fprem; fnstsw %%ax; testw $0x400,%%ax; jnz 1b":"=t"(r),"=a"(status):"0"(x),"u"(y));return r;}
double sin(double x){double r;if(!isfinite(x))return NAN;x=fmod(x,2*M_PI);__asm__("fsin":"=t"(r):"0"(x));return r;}
double cos(double x){double r;if(!isfinite(x))return NAN;x=fmod(x,2*M_PI);__asm__("fcos":"=t"(r):"0"(x));return r;}
double tan(double x){return sin(x)/cos(x);}
double atan2(double y,double x){double r;__asm__("fpatan":"=t"(r):"0"(x),"u"(y):"st(1)");return r;}
double atan(double x){return atan2(x,1);}
double asin(double x){return atan2(x,sqrt((1-x)*(1+x)));}
double acos(double x){return atan2(sqrt((1-x)*(1+x)),x);}
double pow(double x,double y){if(y==0)return 1;if(isnan(y))return NAN;if(x==1)return isinf(y)?NAN:1;if(x<0){if(trunc(y)!=y)return NAN;double r=exp(y*log(-x));return fmod(y,2)!=0?-r:r;}return exp(y*log(x));}
double sinh(double x){return (expm1(x)-expm1(-x))*0.5;}
double cosh(double x){return (exp(x)+exp(-x))*0.5;}
double tanh(double x){if(x>20)return 1;if(x< -20)return-1;double t=expm1(2*x);return t/(t+2);}
double asinh(double x){double a=fabs(x);return copysign(log(a+sqrt(a*a+1)),x);}
double acosh(double x){return log(x+sqrt((x-1)*(x+1)));}
double atanh(double x){return 0.5*log1p(2*x/(1-x));}
double cbrt(double x){return x==0?x:copysign(exp(log(fabs(x))/3),x);}
double hypot(double x,double y){x=fabs(x);y=fabs(y);if(isinf(x)||isinf(y))return INFINITY;if(isnan(x)||isnan(y))return NAN;if(x<y){double t=x;x=y;y=t;}if(x==0)return 0;y/=x;return x*sqrt(1+y*y);}
double fmax(double x,double y){if(isnan(x))return y;if(isnan(y))return x;if(x==y&&x==0)return signbit(x)?y:x;return x>y?x:y;}
double fmin(double x,double y){if(isnan(x))return y;if(isnan(y))return x;if(x==y&&x==0)return signbit(x)?x:y;return x<y?x:y;}
