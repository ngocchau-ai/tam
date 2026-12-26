# The `.z3` file format

All numbers are little-endian. There are three versions. The first 8 bytes tell them apart: `ZTAB3`, `ZTAB4` or `ZTAB5`, followed by zero bytes. The 5.3x and 6.1x tables of Qwen4-35B-A3B use the first one, its 6.4x table the second. The third is for tables whose rows the model normalises after lookup, such as those of Hy4.1-flash.

# First format, `ZTAB3`

[`src/codec.h`](../src/codec.h) is the reference decoder.

## Layout

| Offset | Size | Content |
|---|---|---|
| 0 | 8 | `ZTAB3` followed by zero bytes |
| 8 | 4 | `S`, bytes of coded symbols per block (46 in the 5.3x table, 40 in the 6.1x table) |
| 12 | 4 | `G`, size of the GGUF header that follows |
| 16 | 8 | number of blocks |
| 24 | 248 | symbol frequencies, `uint16[4][31]`; each group of 31 sums to 16384 |
| 272 | `G` | header of the GGUF file that the table stands for, padding included |
| 272 + `G` | blocks × (`S` + 2) | the blocks |

One block holds 128 consecutive values. A table row that is wider than 128 takes several blocks, in order. Every block has the same size, so any block can be found and decoded on its own. With `S` = 46 a block is 48 bytes, or 3 bits per value.

The virtual file is the GGUF header followed by all blocks decoded to BF16, 256 bytes each.

## Decoding a block

A block is a half-precision scale (2 bytes) followed by `S` bytes of range-coded symbols.

1. **Start.** `code` is the first 8 symbol bytes, most significant first. `range` = 2^64 - 1. `state` = 0. Bytes past the end count as zero.
2. **For each of the 128 positions:**
   - `r = range >> 14`, `v = min(code / r, 16383)`. Find the symbol `i` with `cum[state][i] <= v < cum[state][i+1]`, where `cum` is the running sum of the frequencies of that state.
   - `code -= r * cum[state][i]`, `range = r * freq[state][i]`. While `range < 2^56`, shift the next byte into `code` and multiply `range` by 256.
   - `k = i - 15`. The value is `2k` in states 0 and 1, and `2k - sign(k)` in states 2 and 3.
   - The next state is `NEXT[state][k & 1]` with `NEXT = {{0,2},{2,0},{1,3},{3,1}}`.
3. **Transform.** Apply an orthonormal 64-point Walsh-Hadamard transform (natural order, factor 1/8) to each half.
4. **Scale.** Multiply value `j` by `scale * SIGN[j]`. `SIGN` is a fixed pattern in `codec.h`.
5. **BF16.** Round to nearest, ties to even.

Steps 1 and 2 use integers only. Steps 3 to 5 use additions and multiplications that must not be fused or reordered if you want bit-exact output.

# Second format, `ZTAB4`

[`src/codec4.h`](../src/codec4.h) is the reference decoder. Blocks still hold 128 values and are still independent. What changed: the trellis has 256 states instead of 4, and the scale takes 4 bits instead of 16.

## Layout

| Offset | Size | Content |
|---|---|---|
| 0 | 8 | `ZTAB4` followed by zero bytes |
| 8 | 4 | number of groups, 1 or 2 |
| 12 | 4 | `G`, size of the GGUF header that follows |
| 16 | 8 | number of blocks |
| 24 | 2 × 208 | the group records; the second one is unused if there is only one group |
| 440 | `G` | header of the GGUF file that the table stands for, padding included |
| 440 + `G` | | the blocks of group 1, then those of group 2 |

A group is a run of consecutive blocks with the same size. Its record holds:

| Offset | Size | Content |
|---|---|---|
| 0 | 8 | number of blocks in the group |
| 8 | 4 | `S`, bytes per block (40 in the 6.4x table) |
| 12 | 4 | unused, zero |
| 16 | 64 | `float32[16]`, the scales |
| 80 | 128 | symbol frequencies, `uint16[2][32]`; each group of 32 sums to 16384 |

## Decoding a block

A block is `S` bytes of range-coded data; the scale is part of it.

1. **Start.** `code` is the first 8 bytes, most significant first. The top 4 bits of `code` are the scale index; clear them. `range` = 2^60. `state` = 0. Bytes past the end count as zero.
2. **For each of the 128 positions:** let `q = state & 1`. Decode a symbol `i` exactly as in the first format, using the frequencies of `q`. The value is `2 * (i - 16) + q`. The next state is `(state >> 1) ^ (0xA6 if state & 1) ^ (0x79 if i & 1)`.
3. **Transform, scale, BF16.** As in the first format, with the scale taken from the group record.

# Third format, `ZTAB5`

[`src/codec5.h`](../src/codec5.h) is the reference decoder. A block is one table row of any width up to 128, and there is no transform and no scale: the decoded row is only proportional to the original one. Use it only when the model normalises each row after lookup.

| Offset | Size | Content |
|---|---|---|
| 0 | 8 | `ZTAB5` followed by zero bytes |
| 8 | 4 | `W`, values per row (96 for Hy4.1-flash) |
| 12 | 4 | `S`, bytes per row (24 at 8x) |
| 16 | 4 | `G`, size of the GGUF header that follows |
| 20 | 4 | zero |
| 24 | 8 | number of rows |
| 32 | 128 | symbol frequencies, `uint16[2][32]`; each group of 32 sums to 16384 |
| 160 | `G` | header of the GGUF file that the table stands for, padding included |
| 160 + `G` | rows × `S` | the rows |

A row is decoded like a block of the second format, with two differences: `code` keeps all of its 64 bits and `range` starts at 2^64 - 1, because there is no scale index, and only `W` positions are read. The symbol values are the result. They are small integers, so BF16 holds them exactly.

# Checking a decoder

`tests/small.z3` holds the first 4,096 blocks of the Qwen4-35B-A3B table. Its fingerprint is `ad5dabcafd358c2c`. The full table in [Qwen4-35b-NC-z3](https://huggingface.co/ngocchau-ai/Qwen4-35b-NC-z3) has fingerprint `04641588df158ebb`. For the second format, `tests/small4.z3` holds the first 4,096 blocks of the 6.4x table, with fingerprint `64d43f9dbc90df84`; the full 6.4x table has fingerprint `0fd836375e661af4`. For the third format, `tests/small5.z3` holds 4,096 rows of random numbers, with fingerprint `87b30b892a50dd79`; the full table in [Hy4.1-flash-NC-z3](https://huggingface.co/ngocchau-ai/Hy4.1-flash-NC-z3) has fingerprint `4be1e15461afe66d`. The fingerprint is defined by `ZTable::check` in [`src/ztab.h`](../src/ztab.h). `z3check table.z3 out.gguf` writes the decoded file if you want to compare values.
