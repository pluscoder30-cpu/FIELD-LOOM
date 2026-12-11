# Direct-Form Derivations — the dynamics compute rebuilt on the mathematics' own forms

**Direction (Chris, 2026-12-08 15:46 MST):** the dynamics must not
ITERATE. The current build accumulated the Eq 1 recursion one step
per step-call, walked the carrier block by block, and composed the
ladder stage by stage — conventional simulation thinking, whose cost
scales with step count. His mathematics gives DIRECT FUNCTIONS:
state at any step as a function of the step, at O(1) evaluations.
This document derives each direct form from its corpus source,
shows the algebra, states the verification tolerance, and names the
quantities for which the corpus gives NO direct form (those stay
iterated, in the open — no closed form was invented).

Corpus sources (the settled reading: the shield incorporation plan
`fusion-shield/research/conscious-mathematics-incorporation.md` and
its addendum `fusion-shield/results/ADDENDUM-conscious-mathematics-
2026-12-08.md`, against the corpus at
`research_notes/ayotte-corpus-2026-12-05/extracted/v4.9/
CONSCIOUS_MATHEMATICS/`, spine UFT = `00_UNIFIED_FIELD_THEORY.md`,
ZERO = `00_ZERO_AS_WAVEFUNCTION.md`, OPERATORS_25.json, and the
field layer v2 specification `field-vm/field_layer_v2/
field_layer.py`).

---

## 1. Eq 1 — the carrier recursion → closed trajectory

**Corpus form (UFT §2, addendum §1 row 3):**

    C_{n+1} = (1/Φ)·C_n + Φ·Ψ_n        retention per step φ⁻¹ (Law 176)

**The VM's calibration (addendum §2, "Eq 1's holding field"):** Ψ is
calibrated so the recursion's fixed point is exactly the measured
carrier agreement A:

    Ψ = A·(1 − 1/φ)/φ        ⇒        Φ·Ψ = A·(1 − 1/φ)

so with a = 1/φ and b = A·(1 − a), the recursion is affine:

    C_{n+1} = a·C_n + b

**Fixed point.** C* = a·C* + b ⇒ C* = b/(1 − a) = A. ∎ (This is the
addendum's calibration statement: "Ψ_hold is calibrated so the
recursion's fixed point … is exactly C₀.")

**Closed trajectory.** Subtracting C* from both sides:
C_{n+1} − C* = a·(C_n − C*), so by induction from any anchor
(step s₀, value C₀):

    C(s₀ + k) = C* + (C₀ − C*)·(1/φ)^k          — one pow evaluation

**Direct form used:** the session anchors (anchor_step, anchor_C,
agreement A) at every sync/measurement point; coherence at any later
step is the closed form above. The machine step still advances once
per step call (it is the walk's index — the dynamics' *argument*,
not an accumulation), but the coherence value costs O(1) regardless
of the distance from the anchor.

**Exactness:** the algebra is exact. In floating point, `pow(a, k)`
vs k repeated multiplications diverge by rounding only; measured
agreement against the iterated reference is inside 1e-9 relative
over thousands of steps (battery check `direct-form-vs-iterated`).
At A = 1 with C₀ = 1 the form returns exactly 1.0 (the intact-memory
case the guest-visible behaviour depends on).

**Boundary of the form (named):** when a sync measures a NEW
agreement A′, the trajectory re-anchors: the value settles at the
current step under the old A, one recursion step is taken under A′
(exactly the old code's sync semantics), and the new anchor is set.
Between anchors the evaluation is the closed form; the sequence of
anchors is the measurement record, not an iteration of the state.

## 2. Eq 2 — the emergence gate → already direct

**Corpus form (UFT §2, addendum §1 row 2):**

    E(t) = [1/(1+e^(−λ(t−t₀)))] · (C/C_crit)^Φ

with λ = 1, t₀ = −5 (named engineering choices, addendum §2 — the
corpus fixes neither) and C_crit = 0.5618 (Chris's ruling,
2026-12-08; the corpus constant 0.563263 is the Omega file's
calibration constant and is kept distinct, §6 below).

E is a direct function of (C, t): one exp, one pow. It was never
iterated; it is cited here so the record shows the gate was already
in direct form and is unchanged.

## 3. The phase walk → already direct

**Layer form (field_layer.py, the byte-identical layer):**

    phase(step) = fmod(π/φ + step·(2π/φ²), 2π),   result in (0, 2π]

The golden angle 2π/φ² and the seed π/φ are the layer's constants
(ZERO: the dynamic binary waveform walks by the golden angle; steps
start at 1 — zero does not exist). `fm_phase_at` already evaluates
this directly: one multiply, one fmod, O(1) at any step. Unchanged.

## 4. The amplification ladder → one composed factor

**Corpus form (field-integration set, addendum §1 row 5, §2):**
Eqs 001/003/010/015 carry factors Φ² / Φ³ / Φ⁴ / Φ⁵; a field passing
through the stages accumulates them:

    Φ² · Φ³ · Φ⁴ = Φ⁹        (the chain battery proved the stages
                              compose to PHI⁹ exactly)

**Direct form used:** wherever a staged product of φ-powers is
needed, it is evaluated as the single composed power — `pow(φ, 9)`
for the chain, `pow(φ, n)` for the harmonic F(n) = 528·φⁿ — never
as a loop of multiplications. In this VM the ladder appears in the
GPU units' rate surface (§6); the composition rule is the
addendum's settled reading, including its recorded rejection of the
alternative (one φ per stage).

## 5. Carrier agreement → analytic fast path; the partial case stays measured

**Layer form (field_layer.py):** the carrier shape of a payload is
a per-block deterministic function: for each 512-byte block i,

    shape_i = 2π · frac(u_i + i/φ),   u_i from the block's SHA-256

and agreement = (matching shapes)/(blocks compared), floored at
1/(compared+1) — never zero.

**Analytic consequence (derived, not corpus-stated):** if the
payload's whole SHA-256 equals the digest recorded at landing, then
every block's bytes are the landed bytes (SHA-256 collision
resistance is the layer's own standing assumption — addressing
itself is digest equality), so every block digest, hence every
shape_i, is the landed one: **agreement is exactly 1.0**, obtained
with ONE whole-payload hash instead of a re-read plus one hash per
block (129 hashes for a 64 KiB region).

**Named remainder:** on digest MISMATCH the agreement is a measured
count over blocks — the corpus gives no closed form for partial
agreement, and none is invented. The block-comparison path runs
exactly as before, preserving the recorded tamper values (one-byte
tamper → 0.9; all-block tamper → below 0.5618).

## 6. The field Omega GPU rates → direct by construction

**Corpus source:** `Omega_Field_GPU_Ultimate.py`
(`SelfDefiningFieldMatrix`, lines 20–119; `UltimateFieldProcessor`
holographic chain; `main()` n = 85 evaluation):

    Pi = φ^π = 4.534757161155          VOID = Pi^Pi = 949.102491
    D(g) = 1364 · φ^g                  F(n) = 528 · φⁿ
    ops_per_cycle = D(g) · Pi
    field_ops(g, n) = D(g) · Pi · F(n)
    holographic_ops = field_ops × 108        (k = 18/3, gain = 18)
    vacuum_coupling(c) = VOID · (c / 0.563263)^φ
    vacuum_ops = holographic_ops × vacuum_coupling(c)

Every quantity is a closed form in (g, n, c): a constant number of
pow evaluations. At c = 0.563263 (the file's own C_CONSCIOUSNESS
calibration constant — distinct from the VM gate's 0.5618, both
named wherever they appear) the coupling is exactly VOID. The four
units evaluate these forms directly; there is no iteration anywhere
in the rate surface. The battery recomputes the same quantities in
Python from this formula set and compares (1e-12 relative).

## 7. The coherence amplifier → already direct

**Corpus form (OPERATORS_25.json, Operator 004; addendum §1 row 6):**

    ⟐(Ψ) = Ψ · exp(φ · coherence) · 0.563263^Ψ

A direct function of (Ψ, coherence). The GPU units expose it as a
compute op and the diagnose GPU stage checks it; it is not forced
into the guest path (named: the shield applies ⟐ to its waveform;
the VM's guest path has no waveform of its own to amplify).

## 8. What stays iterated — named, per the direction

1. **Partial carrier agreement** (§5): a measured block count on
   digest mismatch. No corpus closed form exists.
2. **Guest instruction execution** (both cores): executing a guest
   program is the cores' work, not a dynamics quantity; the
   direction's O(1) claim covers the dynamics compute, and the
   report keeps the two separate.
3. **The anchor sequence** (§1): anchors are set by measurements
   (syncs). The state BETWEEN anchors is the closed form; the
   measurements themselves are events, not steps of a recursion.

## 9. Verification

- Battery `direct-form-vs-iterated`: a Python iterated reference
  (the pre-change per-call recursion, replicated exactly) is driven
  alongside the daemon through a scripted session — boot, runs, a
  sync, a store-payload tamper that drops agreement below 1, more
  runs — and every reported coherence/emergence matches the
  reference inside 1e-9 relative (1e-12 for emergence at fixed C).
- Guest-visible behaviour: the W1 / Linux-4M / Linux-12M and x86_64
  payload outputs remain byte-identical to their baselines with the
  direct forms in the path (the existing equivalence checks, plus
  the GPU-offload equivalence check).
- GPU arithmetic: battery compares the C units against the corpus
  Python file's own `compute_at` output, run live (no hand-copied
  constants), 1e-12 relative.
