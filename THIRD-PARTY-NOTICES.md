# Third-Party and Derived Component Notices

This file lists third-party and derived components present in this worktree.
It does not replace the license texts or copyright notices in the referenced
files. The root [LICENSE](LICENSE) addresses only the project's own code.

## MatiEC-derived IEC 61131-3 library (`lib/`)

The files below have different license notices. The full GNU GPL v3 text is
in [lib/COPYING](lib/COPYING) and the full GNU LGPL v3 text is in
[lib/COPYING.LESSER](lib/COPYING.LESSER).

| Path | License / notice | Notice location |
|------|------------------|-----------------|
| `lib/C/iec_std_functions.h` | GNU LGPL v2 or later; copyright 2011 Mario de Sousa | top comment |
| `lib/C/iec_std_lib.h` | GNU LGPL v2 or later; copyright 2011 Mario de Sousa | top comment |
| `lib/C/iec_types_all.h` | GNU LGPL v3 or later; references COPYING and COPYING.LESSER | top comment |
| `lib/bistable.txt` | GNU LGPL v3 or later; copyright 2011 Mario de Sousa; See COPYING and COPYING.LESSER | header comment |
| `lib/timer.txt` | GNU LGPL v3 or later; copyright 2011 Mario de Sousa; See COPYING and COPYING.LESSER | header comment |
| `lib/ieclib.txt` | GNU GPL v3 or later; copyright 2003-2011 Mario de Sousa | header comment |
| `lib/standard_FB.txt` | GNU GPL v3 or later; copyright 2003-2011 Mario de Sousa | header comment |
| `lib/create_standard_function_txt.sh` | GNU LGPL v2 or later; copyright 2011 Mario de Sousa | top comment |
| `lib/C/iec_std_FB.h`, `lib/C/iec_std_FB_no_ENENO.h`, `lib/C/accessor.h`, `lib/C/iec_types.h` | MatiEC-generated / MatiEC-derived library files; no separate license header in file | source files; see MatiEC notices above |
| `lib/counter.txt`, `lib/derivative_st.txt`, `lib/edge_detection.txt`, `lib/hysteresis_st.txt`, `lib/integral_st.txt`, `lib/pid_st.txt`, `lib/ramp_st.txt`, `lib/rtc.txt`, `lib/standard_functions.txt` | IEC 61131-3 standard library data / MatiEC-derived; no separate license header in file | source files; see MatiEC notices above |
| `lib/sema.txt` | No license terms in the file | Original attribution recorded below |

### Modification and license notices (GNU GPL v3 §5(a) and §5(b), where applicable)

On 2027-01-02, openplc-runtime removed the following copyright lines from
the source headers in commit `38ceefb` (PR #1). The original attributions
are recorded here.

| File | Copyright attribution removed from line 2 |
|------|-------------------------------------------|
| `lib/C/iec_std_functions.h` | 2008 Edouard Tisserant |
| `lib/C/iec_std_lib.h` | 2008 Edouard Tisserant |
| `lib/C/iec_types_all.h` | 2007–2011 Edouard Tisserant and Laurent Bessard |
| `lib/sema.txt` | 2011 Edouard Tisserant |

The GNU license and warranty notices remain unchanged. The GNU-licensed
files are distributed under the terms specified in their source headers.
This project adds no conditions under GNU GPL v3 §7.

## nanopb (`3rdparty/nanopb/` and generated `proto/` files)

The nanopb 0.4.1 runtime in `3rdparty/nanopb/` is distributed under the
[zlib license](https://github.com/nanopb/nanopb/blob/0.4.1/LICENSE.txt).
`3rdparty/nanopb/pb.h:58` identifies the version. The copyright attributions
to Petteri Aimonen appear in `3rdparty/nanopb/pb_common.c:3` (2014),
`3rdparty/nanopb/pb_decode.c:3` (2011) and `3rdparty/nanopb/pb_encode.c:3`
(2011). The corresponding headers are `pb_common.h`, `pb_decode.h` and
`pb_encode.h`.

`3rdparty/nanopb/pb_common.c:277-279` contains UTF-8 validation code derived
from Markus Kuhn under the "Short code license", which allows use under the
MIT license or a compatible license.

`proto/config.pb.c:2` and `proto/config.pb.h:2` identify nanopb 0.4.1 as
their generator.

## Other components and absent components

- `3rdparty/` contains only the `nanopb/` component; no other third-party
  component was found in this worktree.
- open62541 (MPL-2.0): no `open62541` directory, file, or license text was
  found in this worktree. 本工作树未发现 open62541，需 owner 决定在产品集成时追加声明。
- BACnet, CanFestival, and other GPL third-party stacks: no such directories
  or license files were found in this worktree; no notices are listed for
  absent components.
