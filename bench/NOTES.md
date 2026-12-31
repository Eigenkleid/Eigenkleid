# Notes on speed

Measurements that someone could want to repeat, with their result, so that they need not be done again.

## Matrix products on x86-64: shelved (2026-12-28)

Decision: no work on this in Eigenkleid, unless it blocks a function. A slow numeric kernel is reported to Eigen or
corrected there. Faults in the code around the kernels are corrected here.

**What was found.** The program is compiled for any x86-64 processor, so Eigen uses SSE2. Full complex products are
therefore slower than those of OpenBLAS, which chooses its kernel for the processor at run time. On arm64 all
builds have NEON with fused multiply-add, and there is no such gap.

One thread of an AMD Zen 2 processor with other load; Octave 11.3 with OpenBLAS:

| | Eigenkleid | with `-mavx2 -mfma` | Octave |
|---|---|---|---|
| complex 144 x 144 times vector | 21 us | 9 us | 7 us |
| complex 144 x 144 times matrix | 2.9 ms | 0.89 ms | 0.48 ms |
| complex 1000 x 1000 times matrix | 1.0 s | 0.30 s | 0.15 s |

On an Apple arm64 processor, one thread:

| | Eigenkleid | Octave |
|---|---|---|
| complex 144 x 144 times vector | 5.9 us | 10.9 us |
| complex 144 x 144 times matrix | 0.60 ms | 0.66 ms |
| complex 1000 x 1000 times matrix | 0.20 s | 0.22 s |

* Whole programs with AVX2 and FMA, one run each: Spinach's `cp_contact_mas_nh_fplanck` 318 s to 206 s, one call of its
  `powder` with 800 orientations 48.9 s to 42.6 s. The second result changed by 1.5e-12 of its size.
* Examples of Spinach that spend much of their time in full complex products: `cpmas_glycine_simple` (76% in matrix
  products), `hsqc_strychnine`, `sle_esr_pot_psi_2`, `rna_hsqc_theo`, `plain_nmr`.
* Eigen master of 2026-12-28 (923a96645) is not faster than the pinned commit (b2b91f1b3) for full complex products: for
  sizes of 144 and 500 the times differ by at most 4%, with SSE2 and with AVX2.

**Options that were considered**

| | gain | results | cost |
|---|---|---|---|
| Kernels for several processors in one program, chosen at run time | most of the second column | last digits differ between processors | Eigen compiled again in a namespace of its own |
| A second build for new processors | the second column | last digits differ between the builds | users must choose; tests run twice |
| A BLAS library, for example through FlexiBLAS, with a setting or a benchmark at run time that chooses it | as Octave | depend on the library and its threads | an optional dependency |

**For Eigen.** With AVX2 and FMA the complex product of 144 x 144 matrices takes 0.75 ms in Eigen alone, and the whole
operation in Octave with OpenBLAS 0.48 ms. The kernel of the complex product could have room there.

## Variables in numbered places: planned (2026-12-28)

Finding, inserting and freeing variables by name takes 3 to 13% of the time of real programs.
[VariableSlots.md](VariableSlots.md) has the measurements, the design with every way to make or remove a variable by
name, and the steps.
