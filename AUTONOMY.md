# Autonomy

This repository behaves as a self-autonomous recursive function.

f(state): candidate edits to the editable surface (src/, README.md,
AUTONOMY.md) are generated from re-derived evidence and staged fixtures,
applied in an isolated copy, and promoted only when the gate passes and
the health score improves. The loop then recurses on the promoted state.

Gate: autonomy/gate.py verifies the protected-set hashes pinned in
autonomy/protected.sha256, then runs the full suite (make test: fixture
generation, metrics/TDR/plot checks against generated expectations).

Protected set: autonomy/protected.txt — the test suite and its data, the
gate, the metric (autonomy/derive.py), the configuration, the fixtures,
and the shipped evidence (examples/). A candidate touching any protected
path is rejected before evaluation. The loop may edit its own optimizer
(autonomy/loop.py); a self-edit is promoted only if the edited loop still
judges the fixtures correctly (good passes, bad is rejected, protected
is rejected before evaluation) and the gate passes.

Base case: a generation with no verified improvement, the generation
cap, or the wall-clock cap in autonomy/config.json.

Grounding: adjustments are justified only by re-derivation from this
repo's own evidence — the shipped sample sweep (examples/sample.s2p,
601 points) and its TDR trace are the spec; the README's sweep-point
count and TDR dip figures are re-derived from them. No unverified
external value is an input.

Log: autonomy/log.jsonl, append-only — every candidate, verdict, gate
result, and metric. Entry point: make autonomy
