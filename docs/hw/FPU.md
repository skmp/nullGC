# The Gekko / Broadway FPU, as measured

What the FPU does beyond the manuals, and how it was found. `src/gc/gekko/fpu_hw.cpp` implements these rules with integer arithmetic. The fast paths in `cpu_ops_fp.*` and `cpu_ops_ps.*` do the common cases on the host FPU and give the same bits.

**Everything here was measured on a Wii (Broadway). No GameCube (Gekko) has confirmed it.** The two CPUs share the instruction set and the manual, so nullGC uses the same rules for the GameCube, which is an assumption. The rules come from our own measurements and the public manuals only.

## How it was measured

- A small monitor runs on the Wii (`hw-tests/wii`). The host sends it code and data over TCP and reads results back.
- A model was written as C and fitted to captures. Then the same C ran on the Wii next to the real instructions, on new random vectors, and compared all the result bits: ps0, ps1, both lanes as `psq_st` sees them, FPSCR and CR.
- The vectors are biased to the corners: denormals, halfway cases, cancellations, NaNs, both overflow edges, all rounding modes, NI and the enable bits.

A rule is called exact here only if it predicted vectors it was not fitted to, bit for bit:

| Check, on the Wii | Amount | Mismatches |
|---|---|---|
| Model against single instructions, 59 ops, the last five runs | 61.3 million vectors | 0 |
| Model against random programs of dependent FP/PS ops, loads and stores | 1.2 million programs, 25.9 million instructions | 0 |
| Model against loads and stores | 2.16 million vectors | 0 |
| nullGC's own results against the Wii's, arithmetic | 43,542 vectors (11 seeds) | 0 |
| nullGC's own results against the Wii's, `psq_st`/`stfs`/`psq_l` | 28,096 vectors (9 seeds) | 0 |

The single instruction runs skipped 0.07 million vectors with operands listed under "Not modelled". On the host, nullGC was also compared with the model on 207 million single ops and 143 million program instructions without a mismatch. That last check says nothing about hardware by itself.

A few hundred of these vectors, with the Wii's results, are the tests `hw-tests/tests/fp_vec.S` and `fp_mem.S`.

## Registers

- ps0 is a full double.
- ps1 has a 24 bit mantissa, the 11 bit double exponent, and the class of the value that was written. A NaN whose top 24 bits are all zero still acts as a NaN, and a nonzero value as nonzero. nullGC keeps that class in bit 0 of the lane.
- Each lane has a **denormal mark**. `lfs`, `psq_l` and single precision arithmetic set it for a value below 2^-126. `lfd`, double precision arithmetic, `ps_rsqrte` and results wrapped by UE clear it, and moves carry it along. Only `psq_st` can tell the difference. nullGC keeps it in `gc_context::fpden`.

## Arithmetic

- Operations are computed exactly and rounded once, with the manual's NaN order (a, b, c).
- **frC of a single multiply is rounded to 25 bits** before it is used, half up in every rounding mode, without setting XX. This holds for `fmuls`, `fmadds` and friends and for every ps multiply.
- **The ps1 lane cuts its operands to 24 bits** (frC to 25), without rounding.
- A **scalar single op runs the ps1 lane too**, on the cut ps0 operands, and writes that result to ps1. So ps1 differs from ps0 when the operands had more bits than a single. `frsp` does the same.
- Paired ops OR FI, FR and the exception bits over both lanes. FPRF comes from ps0, except for `ps_sum1`, where it comes from ps1. A scalar op's ps1 lane raises nothing.
- Tininess is detected before rounding. With NI set, a tiny result becomes a zero with its sign and sets UX, XX and FI, even when it was exact. The reciprocal estimates don't set XX, see below.
- With OE or UE set, the result's exponent is wrapped by 192 (single) or 1536 (double).
- FPSCR bit 20 (0x800) is reserved and always reads 0.

## Estimates

`fres`, `frsqrte`, `ps_res` and `ps_rsqrte` are table lookups with linear interpolation. Only the top 15 fraction bits of the operand count. With `k` those 15 bits:

- 1/b: 32 segments, `m = (base << 10) - slope * (k & 1023)` with segment `k >> 10`. The result has 24 bits, and FI is set from the bit below them.
- 1/sqrt(b): 16 segments for even and 16 for odd exponents, `m = (base << 11) - slope * (k & 2047)` with segment `k >> 11`. `frsqrte` returns all 26 bits. `ps_rsqrte` cuts them to 24.
- The tables are `fpu_res_tab` and `fpu_rsq_tab`.
- `fres` of an operand so small that the result overflows gives the largest single with OX, not an infinity, in every rounding mode. Its denormal results are cut, also in every rounding mode.
- A tiny `fres` or `ps_res` result with NI set is a zero with its sign and sets UX and FI, but **not XX**.
- For a double denormal operand, the ps1 lane of `fres` cuts the operand to 24 bits before normalising it.
- If that leaves no bits of a nonzero operand, ps1 of `fres` and of `ps_res` is C7EFFFFFE0000000 (the largest single, negative), or F3DFFF0000000000 with OE set. The operand's sign doesn't matter. OX is set as for any overflow.
- The ps1 lane of `ps_rsqrte` takes such an operand as negative, whatever its sign: VXSQRT and the default NaN.

## Moves

- `ps_mr`, `ps_neg`, `ps_abs`, `ps_nabs`, the merges, `ps_sel` and `ps_sum1` round the ps0 they write to 24 bits by FPSCR[RN], with the exponent left at 11 bits. No flags are set.
- `fmr`, `fneg`, `fabs`, `fnabs` and `fsel` copy ps0 as it is.

## Loads and stores

- Every FP load and store whose address isn't a multiple of 4 takes an **alignment exception**. That includes `stfiwx` and `psq_*` with the float type. Doubles on an odd word are fine, and so are the integer `psq` types at any address. rA and the target keep their values.
- DSISR follows the manual, except for `psq_*`: there it holds only the rT and rA fields.
- `stfs` of a double with a zero exponent field stores bit 23 set when the value is nonzero, and a plain zero for a zero.
- `psq_st` with the float type stores a marked denormal as 0. Without the mark, a value with exponent 2^-127 keeps its fraction bits, and smaller ones become 0.
- `psq_st` with an integer type first cuts the exponent to a single's 8 bits, then scales, truncates and saturates. NaN and infinity saturate by their sign.
- With an integer type, too, a marked denormal is stored as 0. An unmarked one isn't always: the cut exponent can land in range, so 2^-128 is stored like 1.0.
- GQR types 1 to 3 act as the float type.

## Not modelled

- A value that is nonzero but has no bits left in the ps1 lane (a double below about 2^-1045 written there), used as a divisor or added to a smaller number. The hardware's results look arbitrary.
- The class of a ps0 value whose mantissa a move has just rounded.
- ps1 read by the instruction right after one that wrote only ps0.
- HID2[PSE] and HID2[LSQE] take effect when a line enters the instruction cache, not when the instruction runs. nullGC checks them when the instruction runs. `hw-tests/tests/ps_gate.S` invalidates the lines, so it holds for both.
- An interrupt enabled by `mtmsr` can arrive one or two instructions late on the Wii. nullGC takes it at once.
