# src/gc/jit: nir, the dynarec IR core

Design: `docs/dynarec/DESIGN.md` (sec. 2-6, 17, 21). This directory is globbed into `ngc_core` like the rest of `src/gc/`.

## Pipeline

```
guest code --rgn_form--> G-IR (one G node per insn, aux = word) --pm_run(profile)--> M-IR --irint_run--> context
                          region.cpp                              pass.cpp: G passes, lift, M passes   irint.cpp
```

`--cpu irint` (`cpu_irint.cpp`) is the interpreter's dispatch loop with regions instead of single instructions: form at `ctx.pc`, run the profile (`NGC_IRINT_PROFILE`, default `irint`), cache by `(pc, mtag, region flags)`, run with irint. Events and interrupts are delivered between regions, which end on guest block boundaries (sec. 17), so frame CRCs and `hw_*` results match the interpreter. Every instruction no lifter covers runs as an `interp` node (one instruction by the interpreter), so everything runs under irint today.

Debug: `NGC_JIT_VALIDATE=1` validates after every pass, `NGC_JIT_DUMP=form,lift,...` (or `all`) prints the region after those passes.

## Files and owners

| file | owner | what |
|---|---|---|
| `nir.h`, `nir.cpp` | core | operand word, 16-byte node, op rows (`kOps`), arena, builder (`nb_*`), cfg (preds, rpo, idom) |
| `nir_ops.inc`, `ops_core.def` | core | the op row list; core rows: `nop const copy select phi ld_slot st_slot add cmpeq crbit crins gblk interp br cbr exit exit_npc exit_ind` (`add` and `cmpeq` are shared: effective addresses, update forms, CTR) |
| `nir_slot.cpp` | core | guest slots (`S_*`): names, context offsets, `slot_ld`/`slot_st` |
| `nir_print.cpp`, `nir_parse.cpp`, `nir_valid.cpp` | core | text form (round-trips), validator |
| `pass.h`, `pass.cpp` | core | pass manager, profiles (`kIrint`, `kIrintNoOpt`, `kIrintInterp`, `kIrintFull`) |
| `region.h`, `region.cpp` | core | region former (G-IR) |
| `lift.h`, `lift.cpp` | core | lifter core: drives the module lifters, interp fallback, block ends, builder API (`l_*`) |
| `cpu_irint.h`, `cpu_irint.cpp` | core | `--cpu irint` backend, code cache |
| `lift_int.*`, `ops_int.def`, `ops_int.cpp` | lift_int | integer lifters, integer M ops and their evals |
| `lift_brls.*`, `ops_brls.def`, `ops_brls.cpp` | lift_brls | branch / CR / SPR / load-store lifters, their M ops and evals |
| `ssa.*`, `passes.*`, `irint.*` | ssa/passes/irint | Braun SSA behind `l_rd`/`l_wr`, `P_gdead`/`P_ctrack`/`P_dce`/`P_ossa`, the IR interpreter |
| `ops_fp.def` | later | FP/PS rows (reserved) |

A module edits only its own files. A new op row goes in the owner's `.def`; ids are the row order of `nir_ops.inc` and nothing stores them.

## Op rows

`OP(name, level, "signature", flags, eval)`, see `nir_ops.inc`. Signature tokens: `i1 i8 i16 i32 i64 f32 f64 v2f64 cr4 ptr` (a value of that type), `*` (the node's `ty`), `#<ty>` (immediate only), `slot blk ext list`, `?` suffix for optional. At most 3 operands, 2 results. `eval` is `ev_<name>` (`void ev(u64* r, const u64* a, u32 aux)`, operands zero-extended to their types, results masked by irint) or `ev_none`. A row that doesn't parse, or a pure op with side-effect flags, fails the build (`rows_ok` in `nir.cpp`).

Types: `cr4` is a CR field nibble, lt 8 gt 4 eq 2 so 1 (`cr_pack` order); `crbit cr4, #k` reads bit k (0 lt .. 3 so). XER CA/OV/SO are `i1` slots; FPR lanes are `f64` bit patterns (`S_PS0+n`, `S_PS1+n`).

Flags that irint and the passes rely on: `OF_PURE` (folded by eval, dropped by DCE), `OF_TERM`, `OF_EXIT`, `OF_SYNC` (guest state must be in the context: call `l_sync` first), `OF_TIME` / `OF_MEMR` / `OF_MEMW` / `OF_CALL` (irint sets `sched_cyc`, `ctx.pc`, `ctx.npc` exactly for the node's instruction first; memory rows need `OF_TIME` because MMIO sees time), `OF_TRAP` (may raise a guest exception; irint exits at `ctx.npc` when `exc_taken` is set), `OF_SIDE`.

## Lifter API (`lift.h`)

A lifter is `bool f(lctx& L)`, registered in the module's `lift_*_reg(lift_tab&)` by gisa op id. `false` means "fall back to interp" and must not emit anything. `L.op`, `L.gpc`, `L.gop`, `L.gi`, `L.nid` describe the instruction; `L.f.n[L.nid].fl` carries the dead-flag bits (`NF_NORC`, `NF_NOCA`, `NF_NOOV`) and `L.f.dead[L.nid]` the masks from `P_gdead`.

- values: `l_emit(L, op, ty, a0, a1, a2, aux)` returns result 0 (`l_res1(v)` for result 1); `l_k32`, `l_k64` constants.
- guest state: `l_rd(L, slot)`, `l_wr(L, slot, value)`; never `ld_slot`/`st_slot` directly. `l_sync` before an `OF_SYNC` helper node, `l_forget` after one that may write any state.
- control: `l_taken_blk(L)` / `l_fall_blk(L)` are the in-region blocks for the G block's taken target and fall through (`NIR_NOBLK`: leave the region). `l_br`, `l_cbr`, `l_exit(pc, EK_*)`, `l_exit_ind`, `l_exit_npc`. A side exit gets its own block: `u16 x = l_newblk(L, BF_EXIT); l_cbr(L, c, x, next); l_at(L, x); l_exit(L, pc, EK_COND);`. Every block ends in exactly one terminator; a lifter ends a block only at the last instruction of its G block. If the lifters leave the block open, the core adds the fall through.
- time: irint charges a guest block's length at its `gblk` and refunds what an early exit didn't run (sec. 17); a time-observing node of insn k sees `end - (len - k)`. Lifters only give every node `L.gi` (the core does), see `irint.h`.

## SSA (`ssa.h`)

Braun et al. on lift: a read is the slot's current value across blocks (phis at merges and loop heads, `aux = SSA_PHI_HOME | slot`, trivial ones removed), the region entry's live-in loads go to a preheader that becomes block 0 (the G entry block gets a new id). Writes are stored before the block's terminator and before helpers, only the slots written since the last store, so the context is canonical at every block boundary (a `gblk` event exit needs nothing more, and out-of-SSA turns a homed phi into `ld_slot` of its slot). After a helper the block reads the context again. A branch into a block whose preds were all lifted fails the compile. Sets `P_SSA`; the call contract is in `ssa.h`.

## Testing

- `ngc_unit nir`: op rows, region former, text round trip, validator negatives, irint basics, `--cpu irint` against the interpreter on event boundaries (all four profiles).
- `ngc_unit jit_fuzz`: the differential fuzz (`tests/jit_fuzz.h`): interpreter vs lift + irint (`irint_noopt`, `irint`, `irint_interp`, `irint_full`) over every op and over straight-line sequences; it also checks that it catches a wrong lifter. Module tests (`tests/jit_<module>_test.cpp`, `UNIT_TEST(jit_<module>, ...)`) call `fz_op` / `fz_seq` on their ops with a `tweak` hook for edge values.
- `ctest -L irint`: every `hw_*` test again under `--cpu irint`, and `ngc_unit --cpu irint` (the whole unit runner, `cpu_core` included, on the irint core).
- `ctest -L jit`: those, `jit_fuzz` (`ngc_unit nir jit_fuzz jit_int jit_brls jit_ssa`) and `hb_*_irint`, every homebrew frame-CRC test on `--cpu irint` (inline, native builds only).
- The code cache's `inval` / `flush` hooks only count: the entry check re-reads the words, and libogc flash-invalidates the icache (HID0[ICFI]) many times a frame. `irint_cache_drop` is the real flush (ctrack's blacklisted seeds).
