/*
 * touchstone.c - Touchstone (.s1p/.s2p) file parser.
 *
 * Supports the Touchstone 1.x text format:
 *   - option line:  # <unit> S <MA|DB|RI> R <z0>
 *     units HZ/KHZ/MHZ/GHZ (default GHZ), default format MA, default R 50
 *   - comments start with '!' and run to end of line
 *   - data records may wrap across lines arbitrarily; the data section
 *     is therefore tokenised as one continuous stream of numbers.
 *   - 2-port record order is S11 S21 S12 S22 (Touchstone 1.0 order).
 *
 * Original code, written from scratch.
 */
#include "tsa.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int ci_starts_token(const char *s, const char *word)
{
    /* case-insensitive compare of a whitespace-delimited token */
    size_t wl = strlen(word);
    for (size_t i = 0; i < wl; i++) {
        if (s[i] == '\0' ||
            tolower((unsigned char)s[i]) != tolower((unsigned char)word[i]))
            return 0;
    }
    return s[wl] == '\0' || isspace((unsigned char)s[wl]);
}

static int fail(char *errbuf, size_t errcap, const char *msg)
{
    if (errbuf && errcap > 0)
        snprintf(errbuf, errcap, "%s", msg);
    return -1;
}

/* Read an entire file into a NUL-terminated heap buffer. */
static char *read_all(FILE *fp, size_t *out_len)
{
    size_t cap = 1 << 16, len = 0;
    char *buf = malloc(cap);
    if (!buf)
        return NULL;
    for (;;) {
        if (len + 4096 + 1 > cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) {
                free(buf);
                return NULL;
            }
            buf = nb;
        }
        size_t r = fread(buf + len, 1, 4096, fp);
        len += r;
        if (r < 4096)
            break;
    }
    buf[len] = '\0';
    if (out_len)
        *out_len = len;
    return buf;
}

enum data_format { FMT_MA, FMT_DB, FMT_RI };

/* Parse the option line (text after '#', up to end of line). */
static int parse_option_line(const char *line, double *unit_mult,
                             enum data_format *fmt, double *z0,
                             char *errbuf, size_t errcap)
{
    /* tokenise a copy of the line */
    char tmp[512];
    size_t li = 0;
    while (line[li] && line[li] != '\n' && li < sizeof(tmp) - 1) {
        tmp[li] = line[li];
        li++;
    }
    tmp[li] = '\0';

    for (char *tok = strtok(tmp, " \t\r"); tok;
         tok = strtok(NULL, " \t\r")) {
        if (ci_starts_token(tok, "HZ")) {
            *unit_mult = 1.0;
        } else if (ci_starts_token(tok, "KHZ")) {
            *unit_mult = 1e3;
        } else if (ci_starts_token(tok, "MHZ")) {
            *unit_mult = 1e6;
        } else if (ci_starts_token(tok, "GHZ")) {
            *unit_mult = 1e9;
        } else if (ci_starts_token(tok, "MA")) {
            *fmt = FMT_MA;
        } else if (ci_starts_token(tok, "DB")) {
            *fmt = FMT_DB;
        } else if (ci_starts_token(tok, "RI")) {
            *fmt = FMT_RI;
        } else if (ci_starts_token(tok, "S")) {
            /* S-parameters: the only kind this tool supports */
        } else if (ci_starts_token(tok, "R")) {
            tok = strtok(NULL, " \t\r");
            if (!tok)
                return fail(errbuf, errcap, "option line: 'R' without a value");
            *z0 = strtod(tok, NULL);
        } else {
            return fail(errbuf, errcap,
                        "option line: unsupported token (only S-parameters "
                        "in MA/DB/RI are supported)");
        }
    }
    return 0;
}

static double complex pair_to_complex(enum data_format fmt, double a, double b)
{
    switch (fmt) {
    case FMT_RI:
        return a + b * I;
    case FMT_DB: {
        double mag = pow(10.0, a / 20.0);
        double ang = b * TSA_PI / 180.0;
        return mag * cos(ang) + mag * sin(ang) * I;
    }
    case FMT_MA:
    default: {
        double ang = b * TSA_PI / 180.0;
        return a * cos(ang) + a * sin(ang) * I;
    }
    }
}

static int push_point(sparams_t *sp, size_t *cap, double f,
                      const double complex *vals)
{
    if (sp->n == *cap) {
        size_t ncap = *cap ? *cap * 2 : 256;
        double *nf = realloc(sp->freq, ncap * sizeof *nf);
        if (!nf)
            return -1;
        sp->freq = nf;
        double complex *n11 = realloc(sp->s11, ncap * sizeof *n11);
        if (!n11)
            return -1;
        sp->s11 = n11;
        if (sp->nports == 2) {
            double complex *n21 = realloc(sp->s21, ncap * sizeof *n21);
            double complex *n12 = realloc(sp->s12, ncap * sizeof *n12);
            double complex *n22 = realloc(sp->s22, ncap * sizeof *n22);
            if (!n21 || !n12 || !n22) {
                free(n21);
                free(n12);
                free(n22);
                return -1;
            }
            sp->s21 = n21;
            sp->s12 = n12;
            sp->s22 = n22;
        }
        *cap = ncap;
    }
    sp->freq[sp->n] = f;
    sp->s11[sp->n] = vals[0];
    if (sp->nports == 2) {
        sp->s21[sp->n] = vals[1];
        sp->s12[sp->n] = vals[2];
        sp->s22[sp->n] = vals[3];
    }
    sp->n++;
    return 0;
}

int ts_parse(const char *path, sparams_t *out, char *errbuf, size_t errcap)
{
    memset(out, 0, sizeof *out);

    /* Port count comes from the file extension, per the format. */
    const char *dot = strrchr(path, '.');
    if (dot && ci_starts_token(dot, ".s1p"))
        out->nports = 1;
    else if (dot && ci_starts_token(dot, ".s2p"))
        out->nports = 2;
    else
        return fail(errbuf, errcap,
                    "cannot determine port count: file name must end in "
                    ".s1p or .s2p");

    FILE *fp = fopen(path, "rb");
    if (!fp)
        return fail(errbuf, errcap, "cannot open file");
    size_t raw_len = 0;
    char *raw = read_all(fp, &raw_len);
    fclose(fp);
    if (!raw)
        return fail(errbuf, errcap, "out of memory reading file");

    double unit_mult = 1e9; /* Touchstone default: GHz */
    enum data_format fmt = FMT_MA;
    double z0 = 50.0;

    /* Build a cleaned data buffer: comments removed, option line consumed. */
    char *data = malloc(raw_len + 1);
    if (!data) {
        free(raw);
        return fail(errbuf, errcap, "out of memory");
    }
    size_t di = 0;
    int at_line_start = 1;
    for (size_t i = 0; i < raw_len;) {
        char c = raw[i];
        if (c == '!') { /* comment: skip to end of line */
            while (i < raw_len && raw[i] != '\n')
                i++;
            continue;
        }
        if (c == '#' && at_line_start) { /* option line */
            if (parse_option_line(raw + i + 1, &unit_mult, &fmt, &z0,
                                  errbuf, errcap) != 0) {
                free(raw);
                free(data);
                ts_free(out);
                return -1;
            }
            while (i < raw_len && raw[i] != '\n')
                i++;
            continue;
        }
        data[di++] = c;
        at_line_start = (c == '\n');
        if (!isspace((unsigned char)c) && c != '\n')
            at_line_start = 0;
        i++;
    }
    data[di] = '\0';
    free(raw);
    out->z0 = z0;

    /* Tokenise the data buffer as a stream of doubles. */
    const int pairs = out->nports * out->nports;
    size_t cap = 0;
    char *cursor = data;
    for (;;) {
        char *end = NULL;
        double f = strtod(cursor, &end);
        if (end == cursor)
            break; /* no more numbers: done */
        cursor = end;
        double complex vals[4];
        int ok = 1;
        for (int p = 0; p < pairs; p++) {
            double a = strtod(cursor, &end);
            if (end == cursor) {
                ok = 0;
                break;
            }
            cursor = end;
            double b = strtod(cursor, &end);
            if (end == cursor) {
                ok = 0;
                break;
            }
            cursor = end;
            vals[p] = pair_to_complex(fmt, a, b);
        }
        if (!ok) {
            free(data);
            ts_free(out);
            return fail(errbuf, errcap,
                        "truncated data record in file");
        }
        if (push_point(out, &cap, f * unit_mult, vals) != 0) {
            free(data);
            ts_free(out);
            return fail(errbuf, errcap, "out of memory");
        }
    }
    free(data);

    if (out->n == 0) {
        ts_free(out);
        return fail(errbuf, errcap, "no data points found in file");
    }
    return 0;
}

void ts_free(sparams_t *sp)
{
    if (!sp)
        return;
    free(sp->freq);
    free(sp->s11);
    free(sp->s21);
    free(sp->s12);
    free(sp->s22);
    memset(sp, 0, sizeof *sp);
}
