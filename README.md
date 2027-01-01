# Filesystem-FOS

## Offline engineering handbook

The [Smaky FOS handbook](docs/Fosfat.pdf) explores **Logical blocks after the boot area**. Its 38 pages include a worked image, annotated source, field tables, I/O traces, recovery exercises and a linked index.

The lab pins the provider source at [0ee729a7f286](https://github.com/Infiltrator-Projects/Filesystem-FOS/tree/0ee729a7f2860e3ed6ff876081a506b714c8ba42). It exercises the stated geometry. The project’s qualification limits still apply.

Save the original PDF and extract the attached `workshop.zip`. With the Linux development tools listed in the lab, run these commands from the checkout root using a fresh study directory.

```sh
mkdir study
pdfdetach -save 1 -o study/workshop.zip docs/Fosfat.pdf
cd study
unzip -q workshop.zip
sh run.sh
python3 construct.py empty
python3 construct.py example
cmp example.img specimen.img
```

The Python constructors use the recorded sector placements for this example. The separate compiled exercise calculates the layout through the formatter. Both work on new regular files without network access. See `START.txt` and `ORIGIN` in the attachment for prerequisites and source revisions.

## Mandatory original operating-system compatibility

**Modern implementation; original filesystem behaviour; complete native compatibility.** This is a binding engineering requirement for this provider, not a claim that qualification is already complete.

- The authoritative target is the original on-disk format and the original operating system(s) for each supported historical version and variant. Use original specifications, manuals, reference implementations and observed original-system behaviour; a modern driver or utility is an independent oracle, not a substitute for the original system.
- Media created or modified by the Common V2 provider must be recognised and usable by the original system, and original-system media must be usable by the provider. Verify bidirectional creation, reading, writing, modification, remounting and native checking/repair wherever applicable. For non-file formats, apply the equivalent native lifecycle and semantics.
- Preserve native signatures, structures, allocation rules, metadata, names, limits, feature flags, ordering, recovery semantics and variant boundaries. Implement every applicable original feature; do not invent unsupported features or silently substitute another format. Default to the original-compatible profile; later legitimate native variants must be explicitly selected where necessary.
- Better algorithms, caching, memory management, indexing, allocation and defragmentation are encouraged only when their externally observable behaviour and resulting media remain fully compatible. No private on-disk journals, reserved-field markers, proprietary extensions or modernised format semantics. Do not consume reserved space contrary to original rules.
- The production implementation remains the canonical Common V2 shared object; no kernel VFS/FUSE, external formatter or alternate production engine may substitute for it. External implementations may be used as independent test oracles only.
- Qualification must include original-system interoperability on genuine hardware or an authentic original OS running in emulation/virtualisation, including both media origins, native limits and variants, and applicable native recovery/maintenance. Record OS/version, geometry, exact source revision, operations, evidence and limitations. Modern-tool exchange, internal tests, packaging, and publication are separate evidence; none alone establishes original-system parity. Never weaken tests or report unsupported operations as successful.
- Treat any discovered incompatibility as a defect, even after a stable release. Keep implementation completion, original-system interoperability and release status distinct; explicitly record unverified scope and do not claim full compatibility before it is demonstrated.


> **Canonical naming — Smaky FOS.** This repository is named Filesystem-FOS after the native filesystem; Fosfat/libfosfat is the historical decoder/source reference, not the filesystem name. The existing code and build still use legacy `fosfat` / `FOSFAT.so` identifiers and the Fosfat documentation paths. These are retained as accurate references to current source and historical artifacts until code, package and consumer identities are migrated.

## Native Common V2 hard disk profile

The standalone `FOSFAT.so` keeps the consumer ID `fosfat`. It reads Smaky FOS floppy and hard disk directories, multi-descriptor files and fragmented tranches. Read-only foreign media retain the historic name presentation. The writer requires exclusive access to the indexed hard disk layout below. Unknown geometries, encoded payloads, links and foreign catalogues cannot be modified.

The format operation creates a single 16 MiB to 2 GiB hard disk in 4 KiB increments, with a 32-sector boot area and 256-byte Smaky sectors. Data allocations start on 512-byte pairs. The final tranche occupies exactly the native sectors needed. SYS_LIST uses 31 hash groups with four slots per group and 62 list blocks. Two system records occupy one slot each in their groups. The 122 ordinary slots are available subject to each hash group’s capacity. ASCII names use up to 16 bytes. File size depends on the space available for data and copy-on-write updates. The 1,280 description blocks are shared by all files. Each block holds up to 42 spans of up to 255 sectors. Run storage grows as needed. Lookup folds ASCII case and enumeration preserves the spelling on creation.

The module supports create, rename, overwrite, truncate, remove, explicit sync, readback, volume and allocation queries, consistency checking, relocation and recovery. It buffers up to 2 MiB of sequential writes. Flush or unmount to commit them. Directory creation, original-machine boot, writing arbitrary historic media and recovery from torn sectors or interruption between the two catalogue writes of a cross-group rename remain unqualified.

The installed files are `/System/Libraries/Filesystems/Fosfat.so` and `/System/Resources/Manuals/Filesystems/Fosfat.pdf`. See the [current format notes](docs/Fosfat-TECHNICAL-REFERENCE.md) for the allocation rules.

## Evidence

- `make check` tests the original parser and the offline writer. Each transfer size (512 and 4096 bytes) runs both relocation policies with five injected flush failures each, followed by clean reopens, byte comparisons and a second recovery pass.
- The original-image test compares payloads from the Smaky 400 boot floppy and HF24 disk. CI pins and verifies both archives.
- `tests/exchange.sh` runs Fosfat's independent `fosread` on each created hard disk and compares all 16,515,075 bytes after edits and interrupted relocations. The reader is only a test dependency.
- The package workflow runs the Defragmenter media worker against the extracted module. It checks fragmentation, every payload, deliberate corruption, free space, both relocation policies and fresh-process recovery.

The native images and independent extraction provide exchange evidence. Testing a Smaky OS mounting and changing these new volumes remains outstanding.

## Technical references and provenance

- [Technical reference (PDF)](docs/Fosfat.pdf) — original-format technical reference as one integrated manual and [PDF stream source](docs/Fosfat.pdfstreams); not an operational manual.

- [Pinned central source baseline](https://github.com/Infiltrator-Projects/Filesystems/tree/101026021d9088d80b7f0f472d9061f0e2c688a3/native/filesystems/fosfat)
- [Native design](native/filesystems/fosfat/DESIGN.md)
- [Migration and qualification plan](MIGRATION_STATUS.md)
- [Earlier compact edition drawing source](docs/Fosfat.pdfstreams) and [PDF](docs/Fosfat.pdf)
- [Project philosophy](docs/PHILOSOPHY.md)
- [Common ABI](https://github.com/Infiltrator-Projects/Libraries)

Preserve inherited notices and licences on source extraction; new project-authored code uses GPL-3.0-or-later. The [technical reference](docs/Fosfat-TECHNICAL-REFERENCE.md) expands original-format research. The PDF preserves both older documents as historical appendices; published runtime and additional qualification are recorded separately. Central code or test results are not evidence of an independent provider.
