# nullGC

An experimental Nintendo GameCube emulator for Windows, written in C++ in August–September 2006 by drk||Raziel during nullDC's closed-source years. It comes with a small C# tool that generates the Gekko (PowerPC) opcode tables. It is a GameCube side branch of the nullDC family and reuses nullDC's infrastructure: `stdclass` ("modified from nullDC", in the 4th commit) and the `_vmem` virtual memory code.

## Where it fits

drk||Raziel's emulators, oldest first:

| Project | Years | What it is |
|---|---|---|
| dctest | before 2003 | The first Dreamcast emulator attempt. |
| dc4ever | 2003–2005 | The second Dreamcast emulator, in C#. nullDC took ideas from it, and one of its 2005 lines still survives in nullDC 3. |
| nullDC | 2005–2013 | The plugin-based x86 Windows Dreamcast emulator. Closed source until May 2010. |
| **nullGC** | **2006** | **This repo: a GameCube emulator built on nullDC's base code. It was never finished.** |
| nullDC/e (nullDCe) | late 2008– | A fork of the nullDC core for PSP, Wii and PS3. |
| reicast | 2013–2021 | The newdc / nullDC-Android rewrite, with about 40% of its lines from nullDC. It was later forked as flycast. |
| nulldc-rust | –2025 | A Rust Dreamcast emulator (package `nullDC` 2.0.0-pre), with a WebSocket debugger backend. |
| nullDC 3 | 2023– | Built on reicast as of December 2021, and the reference for the fpgadc hardware work. |

nullGC has no descendants. None of its code is known to have gone back into the Dreamcast lines. What it shares with them is the nullDC 2006 groundwork it started from, and an approach it tried first: opcode decoders generated from a table, and a block-based dynarec with an IL in front of the backend.

## Layout

- `nullGC/` is the emulator (`nullGC.sln`, a console application).
  - `nullGC/gc/gekko/`: the Gekko CPU. It has interpreter opcodes, SPRs, and an opcode decoder generated from `opcode_list.txt`.
  - `nullGC/gc/gekko/rec_v1/`: the start of a dynarec, with a block manager, basic blocks and an opcode analyser.
  - `nullGC/il/`: an intermediate language for the dynarec, with a stub compiler.
  - `nullGC/gc/{ai,cp,di,exi,pe,pi,si,streamif,vi}/`: the hardware register blocks, mostly skeletons.
  - `nullGC/gc/mem/`: the memory map and virtual memory helpers.
  - `nullGC/gc/bootrom/`: a fake boot that sets up Dolphin OS low memory instead of running a boot ROM.
- `nullGC_ohv/` is the "nullGC opcode helper/verifyer". This Windows Forms app reads the opcode description and generates four things:
  - the opcode list
  - the ID enum
  - empty opcode handlers
  - the decoder code, mixing lookup tables and mask + key matching, whichever is faster

## Features

- Loads a `.dol` executable into memory, fake-boots it and runs it on a separate emulation thread.
- Interprets the integer and basic floating-point Gekko opcodes.
- Draws to an SDL framebuffer (640x480) on vertical blank. According to the commit log, a homebrew Pong demo runs.

## Notes

- This is an unfinished, early-stage emulator. Most hardware blocks are empty or minimal. The dynarec and IL were still being designed when work stopped, and the last commit reads "god , im sooo bored".
- The program to run is hardcoded in `nullGC.cpp`: `optipong.dol`, loaded from the working directory. The CPU core is also set to the dynarec there.
- `nullGC_ohv/nullGC_ohv.suo` is a Visual Studio user options file that was committed by mistake.
- There is no license file.

## Building

- `nullGC/nullGC.sln`: Visual Studio 2005 (Format Version 9.00). It needs the SDL 1.2 headers and `sdl.lib`.
- `nullGC_ohv/nullGC_ohv.sln`: Visual Studio 2005, C# / .NET 2.0.

## History

Imported from the original SVN repository (`svn://www.emudev.org/nullGC`, r1–r23, August–September 2006). All commits are by drk||Raziel.

See also [dc4ever lineage](https://nulldc.emudev.org/lineage/), a 3D fly-through of how the Dreamcast lines' source changed over time.
