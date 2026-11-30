# Smaky FOS development qualification

[Published v0.1.0](https://github.com/Infiltrator-Projects/Filesystem-FOS/releases/tag/v0.1.0) contains the amd64 DEB and native RUN; further capability qualification remains separate. The published package retains the historical Fosfat artifact name until the Smaky FOS identity migration is completed.

> **Canonical naming — Smaky FOS.** This repository is named Filesystem-FOS after the native filesystem; Fosfat/libfosfat is the historical decoder/source reference, not the filesystem name. The existing code and build still use legacy `fosfat` / `FOSFAT.so` identifiers and the Fosfat documentation paths. These are retained as accurate references to current source and historical artifacts until code, package and consumer identities are migrated. Renaming the repository does not expand its current read-only implementation or qualification.

Native Smaky FOS reader: floppy/hard-disk geometry, checked BD/BL chains, fragmented files, nested directories, ASCII names and volume label. Encoded entries remain enumerable but encoded reads are refused. No allocation query; zero mount free bytes is not a measured free-space count.

[Passing hosted, freestanding and sanitizer CI](https://github.com/Infiltrator-Projects/Filesystem-FOS/actions/runs/45972231768) at `4ece8bed7cdb39da35c8761ef23b5297ab0d39ca`.

Constructed media only; historical Smaky media, MOS, non-ASCII names, link target decoding, allocation accounting and signed boot remain unqualified.

No mutation, formatting, repair, defragmentation or production release is qualified. The BOOT development matrix separately tests its embedded firmware carrier and namespace reads; matrix inclusion alone is not a successful run or signed firmware boot evidence.
