/*
 * tsa.h - shared types for the touchstone-sparameter-analyzer.
 *
 * Original code, written from scratch in C11. No external libraries
 * beyond the C standard library and libm.
 */
#ifndef TSA_H
#define TSA_H

#include <complex.h>
#include <stddef.h>
#include <stdio.h>

#define TSA_PI 3.14159265358979323846
#define TSA_C0 299792458.0 /* speed of light in vacuum, m/s */

/* Parsed Touchstone network data (S-parameters only). */
typedef struct {
    size_t n;              /* number of frequency points */
    int nports;            /* 1 or 2 */
    double z0;             /* reference impedance, ohms */
    double *freq;          /* frequency in Hz, size n, ascending */
    double complex *s11;   /* size n */
    double complex *s21;   /* size n, NULL for 1-port files */
    double complex *s12;   /* size n, NULL for 1-port files */
    double complex *s22;   /* size n, NULL for 1-port files */
} sparams_t;

/* Parse a .s1p/.s2p Touchstone file. Returns 0 on success; on failure
 * returns -1 and writes a human-readable message into errbuf. */
int ts_parse(const char *path, sparams_t *out, char *errbuf, size_t errcap);
void ts_free(sparams_t *sp);

/* Radix-2 FFT. n must be a power of two. inverse != 0 selects the
 * inverse transform (with 1/n scaling). Returns 0 on success. */
int fft_radix2(double complex *x, size_t n, int inverse);

/* Analysis entry points; each writes to `out` and returns 0 on success. */
int tsa_metrics_csv(const sparams_t *sp, FILE *out);
int tsa_tdr_csv(const sparams_t *sp, double velocity_factor, FILE *out);
int tsa_plot_svg(const sparams_t *sp, FILE *out);

#endif /* TSA_H */
