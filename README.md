# touchstone-sparameter-analyzer

A from-scratch command-line analyzer for Touchstone S-parameter files,
written in pure C11 with no dependencies beyond the C standard library
and libm. It parses `.s1p`/`.s2p` files and produces the core analyses
used in signal-integrity bench work: per-frequency metrics, TDR
(time-domain reflectometry) impedance profiles, and plots.

This is a student-built analysis tool, written as a learning and bench
project. It is not a replacement for a calibrated VNA or a commercial
SI simulator; see *Limitations* below for exactly where it stops.

Touchstone is an industry-standard file format for network-parameter
data.

## Features

- **Touchstone parser** — `.s1p` and `.s2p`; RI, MA and DB data formats;
  Hz/kHz/MHz/GHz frequency units; reference impedance from the option
  line (default 50 ohm); `!` comments; case-insensitive keywords; data
  records may wrap across lines.
- **Metrics** (`tsa metrics`) — per-frequency CSV with S11 dB, return
  loss, S21 dB, VSWR (from S11), input impedance Zin computed from S11
  and Z0, and S21 group delay from the unwrapped phase derivative.
- **TDR** (`tsa tdr`) — Hann-windowed, zero-padded inverse FFT of S11
  (radix-2 FFT written from scratch), integrated to a step response and
  converted to impedance vs distance using a user-supplied velocity
  factor. Outputs `distance_m,impedance_ohm` CSV.
- **Plot** (`tsa plot`) — standalone SVG plot of S11 dB and S21 dB vs
  frequency (log frequency axis when the sweep spans a decade or more).
  The SVG is generated as plain text; no plotting library is involved.

## Build

```sh
make        # builds build/tsa with cc -std=c11 -O2 -Wall -Wextra
make test   # builds the fixture generator and runs the test suite
```

## Usage

```sh
tsa metrics <file.s1p|file.s2p> [--out <csv>]
tsa tdr     <file.s1p|file.s2p> [--vf <factor>] [--out <csv>]
tsa plot    <file.s1p|file.s2p> [--out <svg>]
```

Output goes to stdout unless `--out` names a file. `--vf` is the
velocity factor of the line under test (default 0.66).

## Example

`examples/sample.s2p` is a synthetic 601-point sweep (10 MHz – 6 GHz)
of a 50-ohm line with a shunt 2 pF capacitor 0.30 m from port 1 and a
50-ohm load, generated analytically by the test-suite generator
(`tests/gen_fixture.c`). Real output from this tool on that file:

```console
$ ./build/tsa metrics examples/sample.s2p | head -4
freq_hz,s11_db,return_loss_db,s21_db,vswr,zin_real_ohm,zin_imag_ohm,group_delay_ns
10000000,-50.057045,50.057045,-0.000043,1.006303,49.938624,-0.307909,3.840500
19983333.3,-44.043815,44.043815,-0.000171,1.012635,49.760258,-0.578585,3.840499
29966666.7,-40.524619,40.524619,-0.000385,1.019007,49.480351,-0.779131,3.840496

$ ./build/tsa metrics examples/sample.s2p   # row nearest 1 GHz
998350000,-10.478835,10.478835,-0.407489,1.854152,33.377297,-19.502687,3.836023

$ ./build/tsa tdr examples/sample.s2p --vf 0.66 --out examples/tdr.csv
$ ./build/tsa plot examples/sample.s2p --out examples/plot.svg
```

The TDR trace of the sample reads ~50 ohm up to the capacitor, where it
dips to 40.25 ohm at 0.3024 m — the capacitor sits at 0.3000 m in the
analytic model, a 0.0024 m deviation (the test tolerance is 0.05 m).
`examples/` contains the sample file plus the generated `metrics.csv`,
`tdr.csv` and `plot.svg` artifacts.

## Tests

`make test` generates the fixture above from an analytic ABCD-matrix
model (an independent code path from the analyzer), then checks:

- the parsed metrics at a test frequency against the analytic values
  (S11/S21 within 0.1 dB, VSWR within 0.02, Zin within 0.5 ohm);
- the TDR impedance dip lands at the capacitor's distance within
  0.05 m and dips below 49 ohm;
- the plot command emits a valid SVG with data polylines.

Current test output:

```console
$ make test
metrics check OK at 2.00667e+09 Hz: S11 -5.461 dB, S21 -1.453 dB, VSWR 3.285, Zin 16.02 -10.90j ohm
TDR check: impedance dip 40.25 ohm at 0.3024 m; expected discontinuity at 0.3000 m (deviation 0.0024 m, tol 0.05 m)
plot check OK
PASS
```

## Limitations

- S-parameters only; no Y/Z/G/H parameter files, no noise parameters,
  and no Touchstone 2.0 keywords.
- 1-port and 2-port files only.
- TDR is band-limited by the sweep you feed it: the trace is the
  response to a band-limited step, so sharp features are smeared over
  roughly c·vf/(2·bandwidth), and there is some ringing near abrupt
  transitions. It assumes a uniformly spaced frequency sweep and a
  non-dispersive line (constant velocity factor).
- Group delay is a finite difference of measured phase; noisy phase
  data gives noisy group delay.
- Zin is the one-port input impedance implied by S11 with reference
  Z0; for a 2-port file it is the input impedance with port 2
  terminated in Z0, which is what S11 already describes.

## Layout

```
src/tsa.h         shared types and prototypes
src/touchstone.c  Touchstone parser
src/fft.c         radix-2 FFT/IFFT, from scratch
src/analyze.c     metrics, TDR, SVG plot
src/main.c        command-line front end
tests/            analytic fixture generator + shell test harness
examples/         sample .s2p and generated outputs
```

## License

MIT — see `LICENSE`. Copyright (c) 2026 James Marcus Anderson.
