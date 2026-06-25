# Reverse Sync — Test Plan

## A. Automated unit tests

Build target: `qa_eeschema` (file `qa/tests/eeschema/test_reverse_sync_matcher.cpp`).

```
cd build
cmake --build . --target qa_eeschema
./qa/tests/eeschema/qa_eeschema --run_test=ReverseSyncMatcher
```

Covered:

| Test | Asserts |
|------|---------|
| `Normalize_StripsSeparatorsAndCase` | `/ - _ space . , : ; ( )` removed, lower-cased; Altium vs KiCad MPN forms collapse |
| `ReferencePrefix_Basic` | `R12→R`, `TP3→TP`, `U3A→U`, `R?→R`, numeric→"" |
| `Footprint_SplitParts` | item-name / nickname split with and without `:` |
| `FootprintsMatch_Tolerant` | exact, missing-nickname, normalised, negative, empty |
| `SanitizeNetLabel` | trims, whitespace→`_`, empty stays empty |
| `SwappablePassives` | R/C swappable, U not |
| `FallbackMapping` | R→Device:R, C→Device:C, TP→TestPoint, J(4)→Conn_01x04, unknown→invalid |
| `SessionKey_Stable` | `soic8\|lmc6061imnopb\|u\|8` |
| `ParsePcbNetlist_Basic` | refs, fpid, value, prefix, padCount, MPN field, per-pad nets |

## B. Manual / integration matrix

Run from the project manager (not stand-alone) so the cross-frame channel works:
**Tools → Update Schematic from PCB (Reverse Sync)…**

### B1 Basic passives
PCB with `R_0805` (R1=10k), `C_0603` (C1=100nF), `D_SOD-123` (D1).
*Expect*: `Device:R` / `Device:C` / `Device:D` placed with correct ref/value/footprint.

### B2 Altium footprints without library prefix
Footprints named `R_0805`, `C_0603`, `SOIC-8`, `SOT-23` (no nickname).
*Expect*: item-name match resolves passives; `SOIC-8` resolves via linked symbol or asks.

### B3 Explicit library links
A library with several symbols whose `Footprint` field/FP-filter = `SOIC-8`
(e.g. LM358, NE555).
*Expect*: one match → auto-place; many → candidate dialog; same fp/value again →
**no second prompt** (session cache).

### B4 Idempotency
Run the command twice without other edits.
*Expect*: 1st run creates; 2nd run reports *"Existing symbols reused"* equal to the
symbol count, **symbols created = 0**, no duplicates.

### B5 Restart persistence
Run → Save → close KiCad → reopen → run again.
*Expect*: existing symbols detected via `PCB_REF`/reference; no duplicates.

### B6 UUID safety
After a generated schematic: `Ctrl+A`, move symbols, Save, generate netlist, run ERC.
*Expect*: no crash, no UUID collision, no corruption. (Every object has a fresh KIID;
no PCB UUID is reused.)

### B7 Connectivity
PCB net joining three pads (R1.1, U1.3, C1.2).
*Expect*: identical net label on the three corresponding pins.

### B8 Missing library
Footprint references a nickname whose library is absent.
*Expect*: warning in report, no crash, manual selection still possible, other
components continue.

## C. Forbidden-behaviour checks
- grep the diff: no `const_cast<KIID`, no copying of PCB UUID into SCH objects.
- Library nickname text not shown on canvas (footprint field hidden by default).
- No random reference designators (`<prefix>?` only when unassigned).
