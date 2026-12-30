/*
 * main.c - command-line front end for the touchstone-sparameter-analyzer.
 *
 * Usage:
 *   tsa metrics <file.s1p|file.s2p> [--out <csv>]
 *   tsa tdr     <file.s1p|file.s2p> [--vf <factor>] [--out <csv>]
 *   tsa plot    <file.s1p|file.s2p> [--out <svg>]
 *
 * Original code, written from scratch.
 */
#include "tsa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *out)
{
    fprintf(out,
        "tsa - Touchstone S-parameter analyzer\n"
        "\n"
        "Usage:\n"
        "  tsa metrics <file.s1p|file.s2p> [--out <csv>]\n"
        "      Per-frequency CSV: S11 dB, return loss, S21 dB, VSWR,\n"
        "      input impedance from S11, S21 group delay.\n"
        "  tsa tdr <file.s1p|file.s2p> [--vf <factor>] [--out <csv>]\n"
        "      Time-domain reflectometry from S11: CSV of distance (m)\n"
        "      vs impedance (ohm). --vf is the velocity factor of the\n"
        "      line under test (default 0.66).\n"
        "  tsa plot <file.s1p|file.s2p> [--out <svg>]\n"
        "      SVG plot of S11 dB (and S21 dB for 2-port files) vs\n"
        "      frequency.\n"
        "\n"
        "Output goes to stdout unless --out names a file.\n");
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        usage(stderr);
        return 2;
    }
    const char *cmd = argv[1];
    const char *file = NULL;
    const char *outpath = NULL;
    double vf = 0.66;

    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            outpath = argv[++i];
        } else if (strcmp(argv[i], "--vf") == 0 && i + 1 < argc) {
            vf = strtod(argv[++i], NULL);
        } else if (argv[i][0] == '-' && argv[i][1] == '-') {
            fprintf(stderr, "tsa: unknown option '%s'\n", argv[i]);
            usage(stderr);
            return 2;
        } else if (!file) {
            file = argv[i];
        } else {
            fprintf(stderr, "tsa: unexpected argument '%s'\n", argv[i]);
            usage(stderr);
            return 2;
        }
    }
    if (!file) {
        usage(stderr);
        return 2;
    }
    if (vf <= 0.0 || vf > 1.0) {
        fprintf(stderr, "tsa: --vf must be in (0, 1]\n");
        return 2;
    }

    sparams_t sp;
    char err[256];
    if (ts_parse(file, &sp, err, sizeof err) != 0) {
        fprintf(stderr, "tsa: %s: %s\n", file, err);
        return 1;
    }

    FILE *out = stdout;
    if (outpath) {
        out = fopen(outpath, "wb");
        if (!out) {
            fprintf(stderr, "tsa: cannot open '%s' for writing\n", outpath);
            ts_free(&sp);
            return 1;
        }
    }

    int rc = 0;
    if (strcmp(cmd, "metrics") == 0) {
        rc = tsa_metrics_csv(&sp, out);
    } else if (strcmp(cmd, "tdr") == 0) {
        rc = tsa_tdr_csv(&sp, vf, out);
        if (rc != 0)
            fprintf(stderr, "tsa: TDR needs at least 16 uniformly spaced "
                            "frequency points\n");
    } else if (strcmp(cmd, "plot") == 0) {
        rc = tsa_plot_svg(&sp, out);
    } else {
        fprintf(stderr, "tsa: unknown command '%s'\n", cmd);
        usage(stderr);
        rc = 2;
    }

    if (outpath)
        fclose(out);
    ts_free(&sp);
    return rc == 0 ? 0 : 1;
}
