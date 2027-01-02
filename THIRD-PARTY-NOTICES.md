# Third-Party and Derived Component Notices

This file lists third-party and derived components present in this worktree.
It does not replace the license texts or copyright notices in the referenced
files. The root [LICENSE](LICENSE) addresses only the project's own code.

## MatiEC-derived IEC 61131-3 library (`lib/`)

The full GNU GPL v3 text is in [lib/COPYING](lib/COPYING).
`lib/C/iec_std_functions.h` and `lib/C/iec_std_lib.h` are licensed under
GNU LGPL v2 or later. The "or later" option allows you to use these files
under GNU LGPL v3. The full GNU LGPL v3 text is in
[lib/COPYING.LESSER](lib/COPYING.LESSER).

| Path | License / notice | Notice location |
|------|------------------|-----------------|
| `lib/C/iec_std_functions.h` | GNU LGPL v2 or later | Header credits Edouard Tisserant (2008) and Mario de Sousa (2011) |
| `lib/C/iec_std_lib.h` | GNU LGPL v2 or later | Header credits Edouard Tisserant (2008) and Mario de Sousa (2011) |
| `lib/C/iec_types_all.h` | GNU LGPL v3 or later | Header credits Edouard Tisserant and Laurent Bessard (2007-2011) and references COPYING and COPYING.LESSER |
| `lib/bistable.txt` | GNU LGPL v3 or later; copyright 2011 Mario de Sousa; See COPYING and COPYING.LESSER | header comment |
| `lib/timer.txt` | GNU LGPL v3 or later; copyright 2011 Mario de Sousa; See COPYING and COPYING.LESSER | header comment |
| `lib/ieclib.txt` | GNU GPL v3 or later; copyright 2003-2011 Mario de Sousa | header comment |
| `lib/standard_FB.txt` | GNU GPL v3 or later; copyright 2003-2011 Mario de Sousa | header comment |
| `lib/create_standard_function_txt.sh` | GNU LGPL v2 or later; copyright 2011 Mario de Sousa | top comment |
| `lib/C/iec_std_FB.h`, `lib/C/iec_std_FB_no_ENENO.h`, `lib/C/accessor.h`, `lib/C/iec_types.h` | MatiEC-generated / MatiEC-derived library files; no separate license header in file | source files; see MatiEC notices above |
| `lib/counter.txt`, `lib/derivative_st.txt`, `lib/edge_detection.txt`, `lib/hysteresis_st.txt`, `lib/integral_st.txt`, `lib/pid_st.txt`, `lib/ramp_st.txt`, `lib/rtc.txt`, `lib/standard_functions.txt` | IEC 61131-3 standard library data / MatiEC-derived; no separate license header in file | source files; see MatiEC notices above |
| `lib/sema.txt` | No explicit license terms in the file. Confirm the applicable terms with the project owner or upstream MatiEC. | Line 2 credits Edouard Tisserant (2011) |

### Modification and license notices (GNU GPL v3 §5(a) and §5(b), where applicable)

On 2027-01-02, commit `38ceefb` in PR #1 removed the copyright lines below.
Commit `b99a76a` documented the removals. This revision restores each line
verbatim. All four files now match `db6f6da` byte for byte.

| File | Restored line 2 |
|------|-----------------|
| `lib/C/iec_std_functions.h` | ` * copyright 2008 Edouard TISSERANT` |
| `lib/C/iec_std_lib.h` | ` * copyright 2008 Edouard TISSERANT` |
| `lib/C/iec_types_all.h` | ` * Copyright (C) 2007-2011: Edouard TISSERANT and Laurent BESSARD` |
| `lib/sema.txt` | ` * (c) 2011 Edouard Tisserant` |

The GNU license and warranty notices remain unchanged. The GNU-licensed
files are distributed under the terms specified in their source headers.
This project adds no conditions under GNU GPL v3 §7.

## nanopb (`3rdparty/nanopb/` and generated `proto/` files)

The nanopb 0.4.1 runtime sources and headers in `3rdparty/nanopb/` are
distributed under the [zlib license](3rdparty/nanopb/LICENSE.txt).
The [upstream notice](https://github.com/nanopb/nanopb/blob/0.4.1/LICENSE.txt)
states Copyright (c) 2011 Petteri Aimonen.

`3rdparty/nanopb/pb.h:58` identifies the version. The source files credit
Petteri Aimonen in `3rdparty/nanopb/pb_common.c:3` (2014),
`3rdparty/nanopb/pb_decode.c:3` (2011) and `3rdparty/nanopb/pb_encode.c:3`
(2011).

`3rdparty/nanopb/pb_common.c:277-279` contains UTF-8 validation code derived
from Markus Kuhn under the "Short code license", which allows use under the
MIT license or a compatible license.

`proto/config.pb.c:2` and `proto/config.pb.h:2` identify nanopb 0.4.1 as
their generator.

## Other components and absent components

- `3rdparty/` contains only the `nanopb/` component; no other third-party
  component was found in this worktree.
- This tree does not include open62541 (MPL-2.0). If a product integrates
  it, the product owner should review the applicable notices.
- BACnet, CanFestival, and other GPL third-party stacks: no such directories
  or license files were found in this worktree; no notices are listed for
  absent components.
