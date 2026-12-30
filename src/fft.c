/*
 * fft.c - iterative radix-2 Cooley-Tukey FFT, written from scratch.
 *
 * Forward transform:  X[k] = sum_n x[n] * exp(-j*2*pi*k*n/N)
 * Inverse transform:  x[n] = (1/N) sum_k X[k] * exp(+j*2*pi*k*n/N)
 */
#include "tsa.h"

#include <math.h>

int fft_radix2(double complex *x, size_t n, int inverse)
{
    if (n == 0 || (n & (n - 1)) != 0)
        return -1; /* n must be a power of two */

    /* Bit-reversal permutation. */
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double complex t = x[i];
            x[i] = x[j];
            x[j] = t;
        }
    }

    /* Butterfly stages. */
    const double dir = inverse ? 1.0 : -1.0;
    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = dir * 2.0 * TSA_PI / (double)len;
        double complex wlen = cos(ang) + sin(ang) * I;
        size_t half = len / 2;
        for (size_t i = 0; i < n; i += len) {
            double complex w = 1.0;
            for (size_t k = 0; k < half; k++) {
                double complex u = x[i + k];
                double complex v = x[i + k + half] * w;
                x[i + k] = u + v;
                x[i + k + half] = u - v;
                w *= wlen;
            }
        }
    }

    if (inverse) {
        for (size_t i = 0; i < n; i++)
            x[i] /= (double)n;
    }
    return 0;
}
