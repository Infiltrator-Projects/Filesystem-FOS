# Smaky FOS development qualification

## Native Common V2 hard disk profile

The standalone `FOSFAT.so` keeps the consumer ID `fosfat`. It reads Smaky FOS floppy and hard disk directories, multi-descriptor files and fragmented tranches. Read-only foreign media retain the historic name presentation. The writer requires exclusive access to the indexed hard disk layout below. Unknown geometries, encoded payloads, links and foreign catalogues cannot be modified.

The format operation creates a single 16 MiB to 2 GiB hard disk in 4 KiB increments, with a 32-sector boot area and 256-byte Smaky sectors. Data allocations start on 512-byte pairs. The final tranche occupies exactly the native sectors needed. SYS_LIST uses 31 hash groups with four slots per group and 62 list blocks. Two system records occupy one slot each in their groups. There is room for 20 ordinary root files, subject to hash group capacity, with ASCII names up to 16 bytes, 64 MiB per file, 96 runs and 32 description blocks per file. Lookup folds ASCII case and enumeration preserves the spelling on creation.

The module supports create, rename, overwrite, truncate, remove, explicit sync, readback, volume and allocation queries, consistency checking, relocation and recovery. It buffers up to 2 MiB of sequential writes. Flush or unmount to commit them. Directory creation, original-machine boot, writing arbitrary historic media and recovery from torn sectors or interruption between the two catalogue writes of a cross-group rename remain unqualified.

## Evidence

- `make check` tests the original parser and the offline writer. Each transfer size (512 and 4096 bytes) runs both relocation policies with five injected flush failures each, followed by clean reopens, byte comparisons and a second recovery pass.
- The original-image test compares payloads from the Smaky 400 boot floppy and HF24 disk. CI pins and verifies both archives.
- `tests/exchange.sh` runs Fosfat's independent `fosread` on each created hard disk and compares all 16,515,075 bytes after edits and interrupted relocations. The reader is only a test dependency.
- The package workflow runs the Defragmenter media worker against the extracted module. It checks fragmentation, every payload, deliberate corruption, free space, both relocation policies and fresh-process recovery.

The native images and independent extraction provide exchange evidence. Testing a Smaky OS mounting and changing these new volumes remains outstanding.

[Original reader CI](https://github.com/Infiltrator-Projects/Filesystem-FOS/actions/runs/45972231768) at `4ece8bed7cdb39da35c8761ef23b5297ab0d39ca`.
