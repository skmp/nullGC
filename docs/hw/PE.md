# The PE interrupt register, as measured

The pixel engine raises two interrupts, a token (BP 0x48) and a draw done (BP 0x45). The 16 bit register at 0xCC00100A enables and acknowledges them: bits 0 and 1 enable the token and the finish, and writing 1 to bit 2 or 3 acknowledges them. `src/gc/pe` implements what is described here.

**Measured on a Wii. No GameCube has confirmed it.**

## What was measured

On 2026-12-17 a token interrupt and a draw done were sent with both enables on and nothing unmasked in the PI. Then the register was written step by step. "PI" is 0xCC003000: bit 0x200 is the token line, 0x400 the finish line. The value read back for a step was this:

| Step | 0xCC00100A | 0xCC003000 |
|---|---|---|
| both acknowledged, enables 3, nothing pending | 0x0003 | 0x00010101 |
| token and draw done arrived | 0x0003 | 0x00010701 |
| write 0 (both off) | 0x0000 | 0x00010101 |
| write 3 (both on again) | 0x0003 | 0x00010701 |
| write what is read, with bit 2 set | 0x0003 | 0x00010501 |
| write what is read, with bit 3 set | 0x0003 | 0x00010101 |

A second run without the two steps in the middle gave the same values for the others. `hw-tests/wii/pe.py` ran both again later the same day, with the same enables and PI lines at every step.

So:

- The status bits always read 0 in these runs. Only the enables read back.
- A pending interrupt shows on its PI line while it is enabled. Disabling drops the line, and the interrupt stays pending.
- Writing 1 to a status bit acknowledges that interrupt only. A handler that reads the register, sets its own bit and writes it back can't lose the other interrupt.

## Repeating it

`hw-tests/wii/pe.py` runs these two sequences, and four more that were predicted from the rules first: one enable at a time, the finish acknowledged first, acknowledging while disabled, and writing the value back unchanged. The output labels them `wii` and `rule`. All six ran on the Wii once and every step came out as predicted. ctest runs the script on nullGC (`wii_pe`).

The hw-tests `gx_fifo` and `gx_pe_irq` check the same behaviour, with the interrupts really taken. They have never passed on a Wii, see `hw-tests/README.md`.

## Open

- Whether the status bits read 0 on a GameCube too.
- How long after the drawing the finish arrives. nullGC's `--pe-finish-delay` default is a guess.
