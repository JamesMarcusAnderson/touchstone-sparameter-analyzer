/*
 * analyze.c - metrics table, TDR (time-domain reflectometry) and
 * SVG plotting for parsed S-parameter data.
 *
 * Original code, written from scratch.
 *
 * TDR method (band-limited, frequency-domain data):
 *   1. Apply a Hann window to S11 across the sweep (sidelobe control).
 *   2. Zero-pad to a power of two and take the inverse FFT, giving the
 *      band-limited impulse response h(t).
 *   3. The step response rho(t) is the cumulative sum of h(t); with the
 *      1/N-scaled IFFT used here, that sum is exactly the discrete
 *      integral of h over the time step dt = 1/(M*df).
 *   4. Impedance from the step reflection coefficient:
 *      Z(t) = Z0 * (1 + rho) / (1 - rho).
 *   5. Distance uses the round trip: d = v * t / 2, v = vf * c.
 * Assumes the sweep is uniformly spaced in frequency (checked for the
 * endpoints/step; standard Touchstone sweeps are uniform).
 */
#include "tsa.h"

#include <math.h>
#include <stdlib.h>

static double db_of(double complex z)
{
    double m = cabs(z);
    if (m <= 0.0)
        return -300.0; /* floor for log(0) */
    return 20.0 * log10(m);
}

/* Unwrapped phase of S21, radians, into caller array (size n). */
static void unwrap_phase_s21(const sparams_t *sp, double *phase)
{
    double prev_raw = carg(sp->s21[0]);
    double offset = 0.0;
    phase[0] = prev_raw;
    for (size_t i = 1; i < sp->n; i++) {
        double raw = carg(sp->s21[i]);
        double d = raw - prev_raw;
        if (d > TSA_PI)
            offset -= 2.0 * TSA_PI;
        else if (d < -TSA_PI)
            offset += 2.0 * TSA_PI;
        phase[i] = raw + offset;
        prev_raw = raw;
    }
}

int tsa_metrics_csv(const sparams_t *sp, FILE *out)
{
    double *phase = NULL;
    if (sp->nports == 2) {
        phase = malloc(sp->n * sizeof *phase);
        if (!phase)
            return -1;
        unwrap_phase_s21(sp, phase);
    }

    fprintf(out, "freq_hz,s11_db,return_loss_db,s21_db,vswr,"
                 "zin_real_ohm,zin_imag_ohm,group_delay_ns\n");
    for (size_t i = 0; i < sp->n; i++) {
        double complex g = sp->s11[i];
        double mag = cabs(g);
        double s11_db = db_of(g);
        double vswr = (mag >= 1.0) ? INFINITY : (1.0 + mag) / (1.0 - mag);
        double complex zin = sp->z0 * (1.0 + g) / (1.0 - g);

        double s21_db = NAN, gd_ns = NAN;
        if (sp->nports == 2) {
            s21_db = db_of(sp->s21[i]);
            if (cabs(sp->s21[i]) > 0.0 && sp->n > 1) {
                double dphi, domega;
                if (i == 0) {
                    dphi = phase[1] - phase[0];
                    domega = 2.0 * TSA_PI * (sp->freq[1] - sp->freq[0]);
                } else if (i + 1 == sp->n) {
                    dphi = phase[i] - phase[i - 1];
                    domega = 2.0 * TSA_PI * (sp->freq[i] - sp->freq[i - 1]);
                } else {
                    dphi = phase[i + 1] - phase[i - 1];
                    domega = 2.0 * TSA_PI * (sp->freq[i + 1] - sp->freq[i - 1]);
                }
                if (domega > 0.0)
                    gd_ns = -dphi / domega * 1e9;
            }
        }
        fprintf(out, "%.9g,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
                sp->freq[i], s11_db, -s11_db, s21_db, vswr,
                creal(zin), cimag(zin), gd_ns);
    }
    free(phase);
    return 0;
}

int tsa_tdr_csv(const sparams_t *sp, double velocity_factor, FILE *out)
{
    size_t n = sp->n;
    if (n < 16)
        return -1;
    double df = (sp->freq[n - 1] - sp->freq[0]) / (double)(n - 1);
    if (df <= 0.0)
        return -1;

    /* Zero-pad to at least 4x the sample count, power of two. */
    size_t m = 1;
    while (m < 4 * n)
        m <<= 1;
    double complex *x = calloc(m, sizeof *x);
    if (!x)
        return -1;

    /* Hann window across the measured band. */
    for (size_t k = 0; k < n; k++) {
        double w = 0.5 * (1.0 - cos(2.0 * TSA_PI * (double)k / (double)(n - 1)));
        x[k] = w * sp->s11[k];
    }
    if (fft_radix2(x, m, 1) != 0) {
        free(x);
        return -1;
    }

    double v = velocity_factor * TSA_C0;
    fprintf(out, "distance_m,impedance_ohm\n");
    double rho = 0.0; /* step response: cumulative sum of impulse response */
    for (size_t k = 0; k < m; k++) {
        rho += creal(x[k]);
        double rc = rho;
        if (rc > 0.999999)
            rc = 0.999999;
        if (rc < -0.999999)
            rc = -0.999999;
        double t = (double)k / ((double)m * df);
        double dist = v * t / 2.0;
        double z = sp->z0 * (1.0 + rc) / (1.0 - rc);
        fprintf(out, "%.6f,%.4f\n", dist, z);
    }
    free(x);
    return 0;
}

/* ---------------- SVG plot ---------------- */

typedef struct {
    double xmin, xmax, ymin, ymax;
    double px, py, pw, ph; /* plot area in pixels */
} axes_t;

static double ax_x(const axes_t *a, double x, int logx)
{
    double t = logx ? (log10(x) - log10(a->xmin)) / (log10(a->xmax) - log10(a->xmin))
                    : (x - a->xmin) / (a->xmax - a->xmin);
    return a->px + t * a->pw;
}

static double ax_y(const axes_t *a, double y)
{
    return a->py + (a->ymax - y) / (a->ymax - a->ymin) * a->ph;
}

static void plot_series(const sparams_t *sp, const axes_t *a, int logx,
                        const double complex *s, const char *color, FILE *out)
{
    fprintf(out, "<polyline fill=\"none\" stroke=\"%s\" stroke-width=\"1.5\" points=\"",
            color);
    for (size_t i = 0; i < sp->n; i++) {
        double y = db_of(s[i]);
        if (y < a->ymin)
            y = a->ymin;
        if (y > a->ymax)
            y = a->ymax;
        fprintf(out, "%.1f,%.1f ", ax_x(a, sp->freq[i], logx), ax_y(a, y));
    }
    fprintf(out, "\"/>\n");
}

int tsa_plot_svg(const sparams_t *sp, FILE *out)
{
    const double W = 920.0, H = 540.0;
    axes_t a;
    a.px = 80.0;
    a.py = 50.0;
    a.pw = W - 110.0;
    a.ph = H - 130.0;
    a.xmin = sp->freq[0];
    a.xmax = sp->freq[sp->n - 1];
    if (a.xmax <= a.xmin)
        return -1;
    int logx = (a.xmax / a.xmin >= 10.0);

    /* Y range from the data, padded. */
    double lo = 0.0, hi = -1e30;
    for (size_t i = 0; i < sp->n; i++) {
        double v1 = db_of(sp->s11[i]);
        if (v1 < lo)
            lo = v1;
        if (v1 > hi)
            hi = v1;
        if (sp->nports == 2) {
            double v2 = db_of(sp->s21[i]);
            if (v2 < lo)
                lo = v2;
            if (v2 > hi)
                hi = v2;
        }
    }
    if (hi < 0.0)
        hi = 0.0;
    a.ymin = floor((lo - 2.0) / 5.0) * 5.0;
    a.ymax = ceil((hi + 2.0) / 5.0) * 5.0;
    if (a.ymax - a.ymin < 10.0)
        a.ymax = a.ymin + 10.0;

    fprintf(out, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%.0f\" "
                 "height=\"%.0f\" viewBox=\"0 0 %.0f %.0f\">\n",
            W, H, W, H);
    fprintf(out, "<rect width=\"%.0f\" height=\"%.0f\" fill=\"white\"/>\n", W, H);
    fprintf(out, "<text x=\"%.0f\" y=\"28\" font-family=\"sans-serif\" "
                 "font-size=\"17\" text-anchor=\"middle\">S-parameters (dB) "
                 "vs frequency</text>\n",
            W / 2.0);

    /* Horizontal gridlines + y labels, every 5 dB. */
    for (double yv = a.ymin; yv <= a.ymax + 1e-9; yv += 5.0) {
        double y = ax_y(&a, yv);
        fprintf(out, "<line x1=\"%.1f\" y1=\"%.1f\" x2=\"%.1f\" y2=\"%.1f\" "
                     "stroke=\"#cccccc\" stroke-width=\"0.7\"/>\n",
                a.px, y, a.px + a.pw, y);
        fprintf(out, "<text x=\"%.1f\" y=\"%.1f\" font-family=\"sans-serif\" "
                     "font-size=\"11\" text-anchor=\"end\">%.0f</text>\n",
                a.px - 6.0, y + 4.0, yv);
    }
    /* Vertical gridlines + x labels. */
    if (logx) {
        double e0 = ceil(log10(a.xmin)), e1 = floor(log10(a.xmax));
        for (double e = e0; e <= e1; e += 1.0) {
            double xv = pow(10.0, e);
            double x = ax_x(&a, xv, 1);
            fprintf(out, "<line x1=\"%.1f\" y1=\"%.1f\" x2=\"%.1f\" y2=\"%.1f\" "
                         "stroke=\"#cccccc\" stroke-width=\"0.7\"/>\n",
                    x, a.py, x, a.py + a.ph);
            fprintf(out, "<text x=\"%.1f\" y=\"%.1f\" font-family=\"sans-serif\" "
                         "font-size=\"11\" text-anchor=\"middle\">%.3g Hz</text>\n",
                    x, a.py + a.ph + 18.0, xv);
        }
    } else {
        for (int i = 0; i <= 5; i++) {
            double xv = a.xmin + (a.xmax - a.xmin) * i / 5.0;
            double x = ax_x(&a, xv, 0);
            fprintf(out, "<line x1=\"%.1f\" y1=\"%.1f\" x2=\"%.1f\" y2=\"%.1f\" "
                         "stroke=\"#cccccc\" stroke-width=\"0.7\"/>\n",
                    x, a.py, x, a.py + a.ph);
            fprintf(out, "<text x=\"%.1f\" y=\"%.1f\" font-family=\"sans-serif\" "
                         "font-size=\"11\" text-anchor=\"middle\">%.3g Hz</text>\n",
                    x, a.py + a.ph + 18.0, xv);
        }
    }
    /* Frame. */
    fprintf(out, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" "
                 "fill=\"none\" stroke=\"black\"/>\n",
            a.px, a.py, a.pw, a.ph);

    plot_series(sp, &a, logx, sp->s11, "#c00000", out);
    if (sp->nports == 2)
        plot_series(sp, &a, logx, sp->s21, "#0040c0", out);

    /* Legend. */
    double lx = a.px + a.pw - 170.0, ly = a.py + 12.0;
    fprintf(out, "<rect x=\"%.1f\" y=\"%.1f\" width=\"160\" height=\"%d\" "
                 "fill=\"white\" stroke=\"#888888\"/>\n",
            lx - 8.0, ly - 12.0, sp->nports == 2 ? 44 : 26);
    fprintf(out, "<line x1=\"%.1f\" y1=\"%.1f\" x2=\"%.1f\" y2=\"%.1f\" "
                 "stroke=\"#c00000\" stroke-width=\"2\"/>\n",
            lx, ly, lx + 26.0, ly);
    fprintf(out, "<text x=\"%.1f\" y=\"%.1f\" font-family=\"sans-serif\" "
                 "font-size=\"12\">S11 dB</text>\n",
            lx + 32.0, ly + 4.0);
    if (sp->nports == 2) {
        fprintf(out, "<line x1=\"%.1f\" y1=\"%.1f\" x2=\"%.1f\" y2=\"%.1f\" "
                     "stroke=\"#0040c0\" stroke-width=\"2\"/>\n",
                lx, ly + 18.0, lx + 26.0, ly + 18.0);
        fprintf(out, "<text x=\"%.1f\" y=\"%.1f\" font-family=\"sans-serif\" "
                     "font-size=\"12\">S21 dB</text>\n",
                lx + 32.0, ly + 22.0);
    }
    fprintf(out, "</svg>\n");
    return 0;
}
