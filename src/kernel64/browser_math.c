/* ceil and trunc are provided by OpenLibm. */

extern double trunc(double);

float floorf(float x){
    double t=trunc((double)x);
    return x<t?(float)(t-1.0):(float)t;
}
