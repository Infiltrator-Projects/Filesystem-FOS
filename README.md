# Filesystem-FOS

## Mandatory original operating-system compatibility

**Modern implementation; original filesystem behaviour; complete native compatibility.** This is a binding engineering requirement for this provider, not a claim that qualification is already complete.

- The authoritative target is the original on-disk format and the original operating system(s) for each supported historical version and variant. Use original specifications, manuals, reference implementations and observed original-system behaviour; a modern driver or utility is an independent oracle, not a substitute for the original system.
- Media created or modified by the Common V2 provider must be recognised and usable by the original system, and original-system media must be usable by the provider. Verify bidirectional creation, reading, writing, modification, remounting and native checking/repair wherever applicable. For non-file formats, apply the equivalent native lifecycle and semantics.
- Preserve native signatures, structures, allocation rules, metadata, names, limits, feature flags, ordering, recovery semantics and variant boundaries. Implement every applicable original feature; do not invent unsupported features or silently substitute another format. Default to the original-compatible profile; later legitimate native variants must be explicitly selected where necessary.
- Better algorithms, caching, memory management, indexing, allocation and defragmentation are encouraged only when their externally observable behaviour and resulting media remain fully compatible. No private on-disk journals, reserved-field markers, proprietary extensions or modernised format semantics. Do not consume reserved space contrary to original rules.
- The production implementation remains the canonical Common V2 shared object; no kernel VFS/FUSE, external formatter or alternate production engine may substitute for it. External implementations may be used as independent test oracles only.
- Qualification must include original-system interoperability on genuine hardware or an authentic original OS running in emulation/virtualisation, including both media origins, native limits and variants, and applicable native recovery/maintenance. Record OS/version, geometry, exact source revision, operations, evidence and limitations. Modern-tool exchange, internal tests, packaging, and publication are separate evidence; none alone establishes original-system parity. Never weaken tests or report unsupported operations as successful.
- Treat any discovered incompatibility as a defect, even after a stable release. Keep implementation completion, original-system interoperability and release status distinct; explicitly record unverified scope and do not claim full compatibility before it is demonstrated.


> **Canonical naming — Smaky FOS.** This repository is named Filesystem-FOS after the native filesystem; Fosfat/libfosfat is the historical decoder/source reference, not the filesystem name. The existing code and build still use legacy `fosfat` / `FOSFAT.so` identifiers and the Fosfat documentation paths. These are retained as accurate references to current source and historical artifacts until code, package and consumer identities are migrated. Renaming the repository does not expand its current read-only implementation or qualification.

## 1. Purpose and format scope

Smaky filesystem, using the Fosfat decoder as the central source baseline. This repository is the designated independent implementation home for InfiltratorOS. **Independent read-only Common V2 development provider. v0.1.0 runtime release published.**

## 2. On-disk architecture and invariants

Disk geometry, native directory and file records, block chains and format metadata must be decoded by the native engine. The historical FUSE adapter is not a production filesystem authority. The initial reader implements the subset described below.

## 3. Common V2 implementation and capabilities

Native Smaky FOS reader: floppy/hard-disk geometry, checked BD/BL chains, fragmented files, nested directories, ASCII names and volume label. Encoded entries remain enumerable but encoded reads are refused. No allocation query; zero mount free bytes is not a measured free-space count. Hosted and import-free freestanding builds share the native engine and export `infiltrator_filesystem_api_v2`.

## 4. Integrity, mutation, allocation and recovery

Mutation, formatting, check/repair and DEFRAG map/plan/execute/verify/recover require format-specific allocation and ordering invariants, exclusive writable host access and demonstrated interruption recovery. Until qualified, reject them before writing. Preserve native disk semantics and do not add a kernel or FUSE fallback as an alternative filesystem authority.

## 5. Build, installation and release

The target installation is `/System/Filesystems/FOSFAT.so` and `/System/Resources/Documentation/Filesystem-Fosfat.pdf`. [v0.1.0 runtime release](https://github.com/Infiltrator-Projects/Filesystem-FOS/releases/tag/v0.1.0) is published with the amd64 DEB and native RUN. Published release scope is distinct from subsequent main-branch changes and further qualification. With the pinned Common headers checked out under Libraries, use `make check` for development tests and `make carrier` for the hosted ELF containing its freestanding profile. These are development targets, not installable packages.

## 6. Qualification and limitations

[Passing exact-revision CI](https://github.com/Infiltrator-Projects/Filesystem-FOS/actions/runs/45972231768) at `4ece8bed7cdb39da35c8761ef23b5297ab0d39ca`. Constructed media only; historical Smaky media, MOS, non-ASCII names, link target decoding, allocation accounting and signed boot remain unqualified. Write, format, repair, defragmentation and additional operation and integration qualification remain outstanding.

## 7. Technical references and provenance

- [Technical reference (PDF)](docs/Fosfat.pdf) — original-format technical reference as one integrated manual and [PDF stream source](docs/Fosfat.pdfstreams); not an operational manual.

- [Pinned central source baseline](https://github.com/Infiltrator-Projects/Filesystems/tree/101026021d9088d80b7f0f472d9061f0e2c688a3/native/filesystems/fosfat)
- [Native design](native/filesystems/fosfat/DESIGN.md)
- [Migration and qualification plan](MIGRATION_STATUS.md)
- [Original-format reference source](docs/Fosfat.pdfstreams) and [PDF](docs/Fosfat.pdf)
- [Project philosophy](docs/PHILOSOPHY.md)
- [Common ABI](https://github.com/Infiltrator-Projects/Libraries)

Preserve inherited notices and licences on source extraction; new project-authored code uses GPL-3.0-or-later. The [technical reference](docs/Fosfat-TECHNICAL-REFERENCE.md) expands original-format research. The PDF preserves both older documents as historical appendices; published runtime and additional qualification are recorded separately. Central code or test results are not evidence of an independent provider.
