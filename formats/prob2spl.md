# prob2spl - "Machine Probe to Points - Rev 6" (Mastercam 2017 C-hook; 2026-11-23, branch probe-impl)

Independent of the Renishaw Probe toolpath (formats/probe.md): a small C-hook (`chooks\\prob2spl.dll`, 59 KB, `m_main` / `m_version`, UI in Resources\\Prob2splRes.dll dialog 3070). Binaries from the
2017 media (Data1.cab); Ghidra project ~/mastercam-re/ghidra_probe (project `probe`: prob2spl.dll, mcprobe.dll); decompile dump decomp/prob2spl_all.c (168 functions, local only).
Source file names in its asserts: p2spldlg.cpp. Host imports: MCCore.dll (`freadln`, `m_fopen`, `m_win_open_file`, `message_box`, `chook_prefix`, `geo_prefix`), Mastercam.dll.

## Interface (from strings and the resource DLL - everything below is KNOWN from those; the arithmetic is NOT yet read)
- Dialog "Machine Probe to Points - Rev 6": Input File, Output File, "Origin to A" / "Origin to B" (the A and B axis offsets, 3 numbers each), Probe Data group: Probe Diameter, "Compensate Probe",
  "Negative A", "Negative B"; Data Format radio: **3 D (X Y Z)**, **5 D (X Y Z A B)**, **8 D (X Y Z A B U V W)**, and "3 D - Axis Positions"; Machine Type radio: **A Table on B Table**,
  **A Table / B Head (BD)**, **A Head on B Head**, **Horizontal B on A (Haas ES5)**, **Vertical A on B Trunion (Haas VS5)**; "Pivot Length" (the head gage length); "Ignore Axis Sign (+/-)";
  buttons Execute, OK, Cancel, Help. Messages: "No Input File", "No Output File", "File is Done", "Not Done", "File not Processed"; sounds topfuel.wav / explos2.wav on completion / failure.
- Settings file `prob2spl.prm` (text, one value per line, `%0.4lf` etc.): A Offset (3), B Offset (3), Probe Diameter, Compensate Probe (0/1), Negative A Direction, Negative B Direction, Last Input File,
  Last Output File, Data Format, "3D A Angle" (2 numbers), Machine Type, Head Gage Length, Ignore Axis Sign.
- Input: a text file read line by line (`freadln`), each line parsed with `%lf` formats of 3, 5 or 8-9 numbers by the data format (strings: `%lf %lf %lf`, `%lf %lf`, `%lf %lf %lf %lf %lf %lf %lf %lf %lf`).
- Output: points / a point-and-spline text file written through `m_fopen` (the exact lines NOT YET READ).
- The transform (machine kinematics per machine type, probe-radius compensation along the probe direction) is the long function FUN_1800014b0 (decomp/prob2spl_all.c l.209-935, ~730 lines of double arithmetic)
  with helpers FUN_180003380 / FUN_1800040c0 / FUN_180004850 ...; NOT YET DECODED.

## Why this was not ported yet
No sample input file or reference output exists on this machine (the survey found none anywhere), the hook cannot run without Mastercam's host (m_fopen / dialog), so a port of the 730-line
transform has no oracle: it could only be checked by reading. Plan: decode the transform per machine type into a pure function (core), a CLI `prob2spl IN OUT --format ... --machine ...` and a Qt dialog,
and generate test inputs from known kinematics (a probe touching a sphere / plane on each machine type) to check the inverse mapping.

## 2026-11-23 later: the pipeline (decoded from decomp/prob2spl_all.c; the transform's arithmetic is still NOT ported)
- **Run** = `FUN_180003380(dialog)` (Execute): copies the dialog's six edit values into globals - B offset xyz (dialog +0x2168 / +0x2f60 / +0x3d58) -> `DAT_18000e9b8 / e9c0 / e9c8`, A offset xyz
  (+0x4b50 / +0x5948 / +0x6740) -> `e9d0 / e9d8 / e9e0` - opens the input (`r`) and output (`w`) with `m_fopen`, then per line: `freadln` (max 0x78), **every ASCII letter replaced by a space**
  (so "X1.0 Y2.0" parses), `sscanf_s("%lf" x9)` into the global block starting at `DAT_18000e970` (x `e970`, y `e978`, z `e980`, ... - the exact target list of the varargs is NOT visible in the decompile; read it
  from the call-site disassembly), 9 values -> shifted to 8 (z -= e988; e988 = e990; e990 = e998; e998 = 0), "Ignore Axis Sign" (dialog +0xa130) -> |e9e8|, |e9f0| (A, B angles), then the dialog's
  virtual slot +0x380 (`FUN_1800014b0`, param = value count 3 / 5 / 8); a true return writes `"%lf %lf %lf"` from `e9a0 / e9a8 / e9b0` (the output point x y z), always followed by a newline.
- **The transform** `FUN_1800014b0(dialog, n)`: n = 3 takes A and B from the dialog (+0x8340, +0x9138; swapped when machine type +0x9330 == 3), n = 5 / 8 from the line; degrees -> radians (0.01745329251994329);
  "Negative A / B" (+0x1560 / +0x1564) negate them; machine type (+0x9330, 0..4: A on B table, A table / B head, A head on B head, Horizontal B on A, Vertical A on B trunnion) selects rotation-matrix
  products built with inlined 3x3 / vector helpers (`FUN_180006520` multiply, `FUN_1800064b0`, `FUN_180007230`, `FUN_1800071b0`); probe radius from dialog +0x6938 / +0x7540 (strings), Pivot Length = head gauge length.
- **Oracle plan (not built):** the DLL's code can be driven directly: a 64-bit PE harness (clang --target=x86_64-pc-windows-msvc, lld-link, llvm-dlltool for the import libraries - all installed) run under
  Wine 10 loads prob2spl.dll against stub MCCore.dll / Mastercam.dll (exports `freadln`, `m_fopen`, `m_fclose`, `m_win_open_file`, `message_box`, `chook_prefix`, `geo_prefix`), writes the globals
  at image RVA 0xe970-0xe9f8 and a fake dialog block (>= 0x9338 bytes), calls RVA 0x14b0, reads the output globals - thousands of random inputs per machine type as the reference for a clean C port.
