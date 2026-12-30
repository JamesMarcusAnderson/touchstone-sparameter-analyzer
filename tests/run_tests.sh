#!/bin/sh
# Test harness for touchstone-sparameter-analyzer.
#
# 1. Generate a synthetic .s2p from an analytic ABCD model (50-ohm line,
#    shunt 2 pF capacitor 0.30 m from port 1, 50-ohm load).
# 2. Metrics check: the analyzer's values at the test frequency must
#    match the generator's analytic values within tolerance. The two
#    come from independent code paths (ABCD model vs Touchstone parse).
# 3. TDR check: the impedance minimum (the capacitive dip) must sit at
#    the capacitor's distance within tolerance.
# 4. Plot check: an SVG file is produced.
set -e
cd "$(dirname "$0")/.."

GEN=build/gen_fixture
TSA=build/tsa
FIX=tests/fixture.s2p
EXP=tests/expected.txt

"$GEN" "$FIX" "$EXP"
"$TSA" metrics "$FIX" > tests/metrics.csv
"$TSA" tdr "$FIX" --vf 0.66 > tests/tdr.csv
"$TSA" plot "$FIX" --out tests/plot.svg

# --- metrics check -------------------------------------------------------
# Read expected values into shell variables.
get() { awk -F= -v k="$1" '$1==k {print $2}' "$EXP"; }
F_TEST=$(get f_test_hz); E_S11=$(get s11_db); E_S21=$(get s21_db)
E_VSWR=$(get vswr); E_ZRE=$(get zin_re); E_ZIM=$(get zin_im)
E_D=$(get disc_d_m)

awk -F, -v f="$F_TEST" -v e_s11="$E_S11" -v e_s21="$E_S21" \
    -v e_vswr="$E_VSWR" -v e_zre="$E_ZRE" -v e_zim="$E_ZIM" '
    NR == 1 { next }
    {
        d = ($1 - f); if (d < 0) d = -d
        if (best == "" || d < best) {
            best = d; s11 = $2; s21 = $4; vswr = $5; zre = $6; zim = $7
        }
    }
    END {
        fail = 0
        if (best == "") { print "FAIL: no metrics rows"; exit 1 }
        if ((s11 - e_s11 > 0.1) || (e_s11 - s11 > 0.1)) {
            printf "FAIL: S11 dB: got %.4f, expected %.4f (tol 0.1 dB)\n", s11, e_s11; fail = 1
        }
        if ((s21 - e_s21 > 0.1) || (e_s21 - s21 > 0.1)) {
            printf "FAIL: S21 dB: got %.4f, expected %.4f (tol 0.1 dB)\n", s21, e_s21; fail = 1
        }
        if ((vswr - e_vswr > 0.02) || (e_vswr - vswr > 0.02)) {
            printf "FAIL: VSWR: got %.4f, expected %.4f (tol 0.02)\n", vswr, e_vswr; fail = 1
        }
        if ((zre - e_zre > 0.5) || (e_zre - zre > 0.5)) {
            printf "FAIL: Zin real: got %.4f, expected %.4f (tol 0.5 ohm)\n", zre, e_zre; fail = 1
        }
        if ((zim - e_zim > 0.5) || (e_zim - zim > 0.5)) {
            printf "FAIL: Zin imag: got %.4f, expected %.4f (tol 0.5 ohm)\n", zim, e_zim; fail = 1
        }
        if (fail) exit 1
        printf "metrics check OK at %.6g Hz: S11 %.3f dB, S21 %.3f dB, VSWR %.3f, Zin %.2f %+.2fj ohm\n", \
            f, s11, s21, vswr, zre, zim
    }
' tests/metrics.csv

# --- TDR check ------------------------------------------------------------
awk -F, -v d_exp="$E_D" '
    NR == 1 { next }
    $1 >= 0.03 && $1 <= 1.5 {
        if (min == "" || $2 < min) { min = $2; dmin = $1 }
    }
    END {
        if (min == "") { print "FAIL: no TDR rows in range"; exit 1 }
        dev = dmin - d_exp; if (dev < 0) dev = -dev
        printf "TDR check: impedance dip %.2f ohm at %.4f m; expected discontinuity at %.4f m (deviation %.4f m, tol 0.05 m)\n", \
            min, dmin, d_exp, dev
        if (dev > 0.05) { print "FAIL: TDR discontinuity outside tolerance"; exit 1 }
        if (min > 49.0) { print "FAIL: TDR dip too shallow to be the capacitor"; exit 1 }
    }
' tests/tdr.csv

# --- plot check ------------------------------------------------------------
grep -q "<svg" tests/plot.svg || { echo "FAIL: plot.svg is not an SVG"; exit 1; }
grep -q "polyline" tests/plot.svg || { echo "FAIL: plot.svg has no data polyline"; exit 1; }
echo "plot check OK"

echo "PASS"
