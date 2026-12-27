# Tam: Kén Tằm

[Announcement](blog/introducing-tam.md) · [File format](docs/FORMAT.md) · [Contributing](CONTRIBUTING.md)

**Run language models with huge embedding tables from a table stored at 2 to 3 bits per value, with unmodified llama.cpp.**

**About the name.** *Kén Tằm* is Vietnamese for "silkworm cocoon", and *Tam* is its short form, written without accents. A silkworm wraps itself in a small, tight cocoon and later comes out with wings. The project follows the same idea: pack a model tightly now, so that it can open up into something brighter later.

> **Experimental.** Tam is a test project of NgocChau-AI's asymmetric compression process: packing is slow and done once, unpacking is quick and done on demand. It is meant for trying out and evaluating, not for production use.

## What it does

Some recent models keep a very large lookup table next to the network (`per_layer_token_embd` in GGUF files). In Qwen4-35B-A3B that table alone is 40.96 GB in BF16. Only a few rows are needed for each token.

Tam stores the table in a `.z3` file at 2 to 3 bits per value. The `z3run` program shows it to llama.cpp as an ordinary read-only GGUF file and decodes only the rows that are read. llama.cpp is not patched, and nothing is unpacked to disk.

| | Table before | Table with Tam | Whole model before | Whole model with Tam |
|---|---|---|---|---|
| Qwen4-35B-A3B (own Q4 core) | 40.96 GB (BF16) | **6.40 GB** | 61.51 GB | **26.95 GB** |
| Qwen4-35B-A3B (Unsloth UD-IQ1_S core) | 11.52 GB (IQ4_NL) | **7.68 GB** | 21.27 GB | **17.43 GB** |
| Hy4.1-flash (own Q2 core) | 126.72 GB (BF16) | **15.84 GB** | 182.2 GB | **71.3 GB** |
| Gemma 4 E2B (Unsloth Q4_K_M core) | 1.61 GB (Q5_K) | **0.88 GB** | 3.11 GB | **2.37 GB** |

**Download.** Each repository holds everything its models need: the core, the table and the program that reads it. No model files from another repository are required.

- [ngocchau-ai/Qwen4-35b-NC-z3](https://huggingface.co/ngocchau-ai/Qwen4-35b-NC-z3): both Qwen builds above, 26.95 GB or 17.43 GB.
- [ngocchau-ai/Hy4.1-flash-NC-z3](https://huggingface.co/ngocchau-ai/Hy4.1-flash-NC-z3): Hy4.1-flash, 71.3 GB.
- [ngocchau-ai/Qwen4-35b-BEN-12x-archive](https://huggingface.co/ngocchau-ai/Qwen4-35b-BEN-12x-archive): an experiment with the whole Qwen model, core included, in **9.28 GB** (12x smaller than BF16). It clearly loses quality (perplexity +40% against our Q4 core with the original table). It uses a different format that `z3run` does not read, so it comes with its own llama.cpp programs for Windows and Linux (CPU with AVX2 only).

The Gemma table was made for testing and is not published.

## Results

Perplexity change against the "before" model above, same core. Lower is better. CPU, context 256, 32 windows per text, official llama.cpp `d5805a3` on Linux.

| | Math | Vietnamese | Code | Wikitext | Geometric mean |
|---|---|---|---|---|---|
| Qwen4-35B-A3B, 6.40 GB table | +3.40% | +1.58% | +0.92% | -1.10% | **+1.19%** |
| Qwen4-35B-A3B, 7.68 GB table | +0.62% | -0.01% | +0.72% | +0.62% | **+0.49%** |
| Gemma 4 E2B | +0.55% | +1.14% | -1.02% | -2.90% | **-0.57%** |

Qwen generation speed with the 6.40 GB table, 8 threads: 9.40 → 9.28 tok/s on a Linux VM. With the 7.68 GB table, 4 threads: 5.53 → 5.44 tok/s on a Linux VM, 11.42 → 11.04 tok/s on a Windows mini PC (i5-12450H). The two tables were measured with different cores and different "before" tables, so their rows cannot be compared with each other.

### On a GPU (Google Colab, Tesla T4)

Published Qwen files read through `z3run`, official CUDA build of llama.cpp b13683, eight texts of 32 windows, against the same core with Qwen's original BF16 table. The core runs on the GPU; the table is decoded on the CPU.

| Table | Perplexity | Prompt | Generation |
|---|---|---|---|
| 6.40 GB (Q4 core, `-ngl 99 -ncmoe 14`) | **+0.67%** | 90.9 → 95.5 tok/s | 15.46 → 15.88 tok/s |
| 7.68 GB (Unsloth UD-IQ1_S core, `-ngl 99`) | **+0.33%** | 147.0 → **133.1 tok/s** | 43.45 → 42.90 tok/s |

The worst single text is math: +2.96% with the 6.40 GB table, +0.87% with the 7.68 GB table. The 7.68 GB table slows prompt reading by 9.5%. The small gains of the 6.40 GB table should be read as run-to-run variation, not as a speed-up. Intervals and the 6.1x build are on the [model page](https://huggingface.co/ngocchau-ai/Qwen4-35b-NC-z3).

**Hy4.1-flash, 15.84 GB table**, same machine and method, own 2-bit core with the experts read from disk (`-ngl 99 -cmoe -lzm on`): perplexity **+1.16%** against Tencent's original BF16 rows (95% interval +0.08% to +2.28%, worst single text +3.06%). The 55 GB core does not fit into the memory there, so generation is very slow: 0.17 tok/s. Details are on the [model page](https://huggingface.co/ngocchau-ai/Hy4.1-flash-NC-z3).

What these numbers do not show: they measure the change caused by the table, not the loss of the core against the original model. The texts are short (8,192 tokens each), and no task benchmarks were run. The Gemma result is noisy (the 95% interval is 1.6 to 3.1 points either way for each text), so read it as "no measurable loss", not as an improvement.

## Status

| Platform | Decoder | Running llama.cpp |
|---|---|---|
| Linux x86-64 | works | works, tested with the full models |
| Windows x86-64 | works | works, tested with the full Qwen model (7.68 GB table) |
| Linux ARM64 | tested in CI | mounting tested in CI; not tried with a real model |
| macOS (Apple silicon) | tested in CI | **not available, help wanted** |
| GPU decoding | **not available, help wanted** | works with the core on an NVIDIA GPU and the table decoded on the CPU; tested on a Tesla T4 |

## Use

You need a llama.cpp build with the `--ple` option and support for your model.

**Linux** (package `fuse3`):

```bash
git clone https://github.com/ngocchau-ai/tam && cd tam && make
./z3run table.z3 -- /path/to/llama-server -m core.gguf -c 4096
```

**Windows** (needs the [Dokan 2](https://github.com/dokan-dev/dokany/releases) driver; the build command is for MinGW-w64):

```powershell
g++ -O3 -s -static -std=c++17 -mavx2 -mfma -mf16c src/z3run_windows.cpp -o z3run.exe -lshell32
.\z3run.exe table.z3 -- C:\path\to\llama-server.exe -m core.gguf -c 4096
```

`z3run` adds `--ple <table>` to the command and cleans up when the program exits. `--mount` only shows the table, for programs you start yourself. `--check` decodes the whole table and prints its fingerprint. Ready-made programs are in the Hugging Face repositories; the ones in the Hy4.1-flash repository read all three table formats.

llama.cpp reads tables of 4 GiB or less into memory in full. Add `--lazy-mode on` to read them row by row.

## Engines

Tam is independent of any engine. It works with unmodified llama.cpp today.

We also invite you to try the compressed models on [Cautreo](https://github.com/ngocchau-ai/Cautreo), our open-source engine for machines with little memory, and to contribute there. Its support for `.z3` tables is at an early stage: it is on the branch `feat/qwen4-iq1s-final3-20261225`, reads the first table format only, and takes token numbers instead of text for Qwen4. The [public discussion](https://huggingface.co/ngocchau-ai/Qwen4-35b-NC-z3/discussions/1) has the steps and the open tasks.

## What is open

The decoder, the readers and the file format are open under Apache-2.0. The compressor that makes `.z3` files is not published. If you would like a model packed, open an issue; it needs a BF16, F16 or F32 table whose width is a multiple of 128.

## Help wanted

We are looking for people to bring Tam to **macOS, ARM and GPUs**. [CONTRIBUTING.md](CONTRIBUTING.md) lists the tasks and how to check your work. Results from your machine, good or bad, are welcome in the [discussion](https://huggingface.co/ngocchau-ai/Qwen4-35b-NC-z3/discussions/1).

## Licence and credits

Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Tam builds on well-known ideas: Hadamard transforms, trellis-coded quantization and range coding. It depends on [llama.cpp](https://github.com/ggml-org/llama.cpp) and its option for external embedding tables. The tests use models by the Qwen team, Google and [Unsloth](https://huggingface.co/unsloth); this project is not affiliated with them.
