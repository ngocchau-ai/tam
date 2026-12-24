# Introducing Tam: a small cocoon for very large tables

*24 December 2026 · NgocChau-AI · [Tiếng Việt](gioi-thieu-tam.md)*

A silkworm folds itself into a tight cocoon before it grows wings. In Vietnamese it is called *tằm*, and that is where this project gets its name. Tam packs a big part of a language model into a small space, so that it can open up again on an ordinary computer.

Today we are opening the decoder, the readers and the file format of Tam, and we are asking for help to bring it to Macs, ARM machines and GPUs.

## The problem: the table is bigger than the model

Some recent models keep a huge lookup table next to the network. In Qwen4-35B-A3B it has 160 million rows and 20.5 billion values. In BF16 it takes 40.96 GB. Even a 4-bit version is 11.52 GB, more than the 9.75 GB of a strongly compressed core.

The table has one helpful property: each token needs only a few rows. The whole table never has to be unpacked. It only has to be possible to reach any row quickly.

## The idea: pack slowly, unpack quickly

Tam is asymmetric. The compressor spends a lot of time looking for the best way to write each group of 128 values, and does so once. The decoder does a small, fixed amount of work, only for the rows that are read.

Every group becomes exactly 48 bytes, or 3 bits per value. Because the size is fixed, finding a row takes one multiplication. The building blocks are well known: a Hadamard transform, trellis-coded quantization and range coding.

The other half is getting it into llama.cpp without patching it. A small program, `z3run`, shows the compressed table as an ordinary read-only file. llama.cpp opens the file as usual, and the rows are decoded the moment they are read.

## What we measured

| | Whole model before | With Tam | Perplexity change |
|---|---|---|---|
| Qwen4-35B-A3B, Unsloth UD-IQ1_S core | 21.27 GB | **17.43 GB** | **+0.49%** |
| Gemma 4 E2B, Unsloth Q4_K_M core | 3.11 GB | **2.37 GB** | **-0.57%** (within the noise) |

Both comparisons use the same core with its original table as the reference. Qwen ran at 98% of its original speed on a Linux VM and at 97% on a Windows laptop.

We also asked the compressed Qwen model to write a complete web page in Vietnamese: a table with search and sorting, a chart, a form with checks and a live clock. The page worked, with a few small mistakes in the content.

## What we do not know yet

Tam is an experiment, and there are gaps:

- The perplexity texts are short, and we have not run task benchmarks.
- In 60 Vietnamese prompts, 3 answers contained a stray Chinese word. The original compressed model did this in 2 of 60. That is too few to say whether the table makes a difference.
- We have only run the models on the CPU.
- We have not tested on a computer that really has 16 GB of memory.

If your results differ from ours, please tell us.

## What is open and what is not

The decoder, the Linux and Windows readers, the file format and a test table are open under Apache-2.0. The compressor stays private for now. Everything needed to run, check or port Tam is public.

## Help Tam grow wings

There are three places where a contribution would matter most:

1. **macOS.** The decoder builds for Apple silicon but has not been run on a Mac yet. What is missing is the part that shows the table as a file.
2. **ARM.** The Linux reader builds on ARM64 and passes its tests. It needs someone to try a real model, and a faster NEON decoder.
3. **GPU.** All blocks have the same size and are independent, so a CUDA, Vulkan or Metal decoder could unpack thousands at once. Nobody has written one yet.

You do not need our compressor for any of this. The repository has a small test table, and one command tells you whether your decoder is exact. Not a programmer? Running the model on your computer and telling us how it went helps too.

- Code: [github.com/ngocchau-ai/tam](https://github.com/ngocchau-ai/tam)
- Tasks: [CONTRIBUTING.md](../CONTRIBUTING.md)
- Model: [Qwen4-35b-NC-z3 on Hugging Face](https://huggingface.co/ngocchau-ai/Qwen4-35b-NC-z3)

Tam exists thanks to the work of the llama.cpp community, the Qwen team, Google's Gemma team and Unsloth.
