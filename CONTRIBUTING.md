# Contributing to Tam

Issues and pull requests are welcome in English or Vietnamese. / Bạn có thể viết bằng tiếng Việt hoặc tiếng Anh.

## Where help is needed most

### macOS

The decoder already builds and passes its tests on Apple silicon (`make z3check && sh tests/run.sh ./z3check`). What is missing is a way to show the table to llama.cpp as a file. `src/z3run_linux.cpp` speaks the Linux FUSE protocol directly, so it does not carry over as it is. A reader based on macFUSE or FUSE-T would be a good start, and other ideas are welcome.

*Done when:* `z3run table.z3 -- llama-completion ...` works on a Mac, the mounted file matches the output of `z3check`, it cannot be written to, and it is unmounted when the program ends or is killed.

### ARM

`z3run` builds on 64-bit ARM Linux and its mount test passes in CI. Nobody has run a real model with it yet.

- Try a full model on an ARM board, server or laptop, and report the speed with and without Tam.
- Speed up the decoder with NEON. The Hadamard transform is the easy part; the range decoder is the slow part.

### GPU

The table is decoded on the CPU today. A CUDA, Vulkan or Metal decoder could unpack the rows of a whole batch at once. Every block has a fixed size and is independent of the others, which suits a GPU; inside a block the symbols must be decoded one after another.

- First step: a stand-alone kernel that decodes `tests/small.z3`, `tests/small4.z3` and `tests/small5.z3` bit-exactly, with a speed measurement.
- Next step: a proposal for how llama.cpp could use it. Please open an issue before starting on this part.
- Also useful: reports on running the core on a GPU (`-ngl`) while the table stays on the CPU. We have only tested `-ngl 0`.

### Testing

Reports from machines with 16 GB of memory, other Windows versions and other llama.cpp builds help a lot.

## How to work on it

```bash
make && make test
```

- `src/codec.h`, `src/codec4.h` and `src/codec5.h` decode one block of the first, second and third format, `src/ztab.h` turns blocks into a file, `src/z3run_*.cpp` show that file to other programs, and `src/z3check.cpp` is a portable test program.
- **Decoder output must stay bit-exact.** `make test` checks this. A faster decoder that changes the fingerprint cannot be merged.
- Give measurements with the machine, the command and the number of runs. Report slower results too.
- For anything larger than a fix, open an issue first so that two people do not do the same work.

## The compressor

The program that makes `.z3` files is not public, and it is not needed for any of the tasks above. The published test tables are enough to develop and check a port. If you need another test table, ask in an issue.

## Licence

Contributions are accepted under Apache-2.0, the licence of this project. Only submit code you have the right to share.
