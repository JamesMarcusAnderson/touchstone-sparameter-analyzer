 





#ifndef TSA_H
#define TSA_H

#include <complex.h>
#include <stddef.h>
#include <stdio.h>

#define TSA_PI 3.14159265358979323846
#define TSA_C0 299792458.0  

 
typedef struct {
    size_t n;               
    int nports;             
    double z0;              
    double *freq;           
    double complex *s11;    
    double complex *s21;    
    double complex *s12;    
    double complex *s22;    
} sparams_t;

 

int ts_parse(const char *path, sparams_t *out, char *errbuf, size_t errcap);
void ts_free(sparams_t *sp);

 

int fft_radix2(double complex *x, size_t n, int inverse);

 
int tsa_metrics_csv(const sparams_t *sp, FILE *out);
int tsa_tdr_csv(const sparams_t *sp, double velocity_factor, FILE *out);
int tsa_plot_svg(const sparams_t *sp, FILE *out);

#endif  
