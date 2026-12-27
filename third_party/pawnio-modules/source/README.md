# PawnIO Modules source

The unmodified `AMDFamily17.p`, `IntelMSR.p`, `include/` and `COPYING` files
come from the [PawnIO.Modules 0.2.5 source tag](https://github.com/namazso/PawnIO.Modules/tree/0.2.5).
The corresponding signed binaries are from the [official 0.2.5 release](https://github.com/namazso/PawnIO.Modules/releases/tag/0.2.5).
The source files retain their upstream copyright and license notices. The modules
are licensed under LGPL-2.1-or-later. Individual include files carry their own
license notices.

The release archive SHA-256 is
`1149b87f4dc757e72654d5a402863251815ebfc8ad4e3bb030dbcffb3de74153`.
The distributed binary SHA-256 values are

| Module | SHA-256 |
| --- | --- |
| AMDFamily17.bin | 099dc01d6db97ea997fec4a461e191cc64b9d7ce47c9d2153c451c56c2adcf50 |
| IntelMSR.bin | 344cb99053883e42876ac3194fb0336b0c00795e78c46dd651f8b75625f17e78 |

With the Pawn 4.1.7152 compiler (`pawncc`) on PATH, run
`sh build.sh` from a Unix shell to compile the modules using the flags from
upstream CI. This produces unsigned compiler output. The official signed
release binaries require the upstream signing process.
