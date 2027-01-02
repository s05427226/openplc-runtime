# Third-Party and Derived Component Notices

This file lists third-party and derived components present in this worktree.
It does not replace the license texts or copyright notices in the referenced
files. The openplc-runtime project's own code is covered by the placeholder
[LICENSE](LICENSE); that placeholder does not alter third-party terms.

## MatiEC-derived IEC 61131-3 library (`lib/`)

The following files under `lib/` are derived from or distributed with MatiEC
and the IEC 61131-3 standard library. Their source headers contain the
applicable GNU GPL/LGPL notices and warranty text; the full GNU LGPL v3 text
is in `lib/COPYING.LESSER`.

| Path | License / notice | Notice location |
|------|------------------|-----------------|
| `lib/COPYING.LESSER` | GNU LGPL v3 license text | full text in file |
| `lib/C/iec_std_functions.h` | GNU LGPL v2 or later; copyright 2011 Mario de Sousa | top comment |
| `lib/C/iec_std_lib.h` | GNU LGPL v2 or later; copyright 2011 Mario de Sousa | top comment |
| `lib/C/iec_types_all.h` | GNU LGPL v3 or later; references COPYING and COPYING.LESSER | top comment |
| `lib/bistable.txt` | GNU LGPL v3 or later; copyright 2011 Mario de Sousa; See COPYING and COPYING.LESSER | header comment |
| `lib/timer.txt` | GNU LGPL v3 or later; copyright 2011 Mario de Sousa; See COPYING and COPYING.LESSER | header comment |
| `lib/ieclib.txt` | GNU GPL v3 or later; copyright 2003-2011 Mario de Sousa | header comment |
| `lib/standard_FB.txt` | GNU GPL v3 or later; copyright 2003-2011 Mario de Sousa | header comment |
| `lib/create_standard_function_txt.sh` | GNU LGPL v2 or later; copyright 2011 Mario de Sousa | top comment |
| `lib/C/iec_std_FB.h`, `lib/C/iec_std_FB_no_ENENO.h`, `lib/C/accessor.h`, `lib/C/iec_types.h` | MatiEC-generated / MatiEC-derived library files; no separate license header in file | source files; see MatiEC notices above |
| `lib/counter.txt`, `lib/derivative_st.txt`, `lib/edge_detection.txt`, `lib/hysteresis_st.txt`, `lib/integral_st.txt`, `lib/pid_st.txt`, `lib/ramp_st.txt`, `lib/rtc.txt`, `lib/standard_functions.txt`, `lib/sema.txt` | IEC 61131-3 standard library data / MatiEC-derived; no separate license header in file | source files; see MatiEC notices above |

Note: this worktree does not contain a separate `COPYING` file for the GNU
GPL v3 text; the GPL v3 notices in `lib/ieclib.txt` and `lib/standard_FB.txt`
point to <http://www.gnu.org/licenses/>. The GNU LGPL v3 text is provided in
`lib/COPYING.LESSER`. The project owner should confirm whether an additional
GPL text copy is required for distribution.

## nanopb (`3rdparty/nanopb/` and generated `proto/` files)

`3rdparty/nanopb/` contains nanopb 0.4.1 (`NANOPB_VERSION` in
`3rdparty/nanopb/pb.h:58`) source files: `pb.h`, `pb_common.c`, `pb_common.h`,
`pb_decode.c`, `pb_decode.h`, `pb_encode.c`, and `pb_encode.h`.
`3rdparty/nanopb/pb_common.c:277-279` contains UTF-8 validation code derived
from Markus Kuhn under the "Short code license", which allows use under the
MIT license or a compatible license.

No separate nanopb license file or other license header was found in
`3rdparty/nanopb/` in this worktree. `proto/config.pb.c` and
`proto/config.pb.h` are generated nanopb-0.4.1 sources and carry no separate
license header. Before redistribution, confirm the upstream nanopb license
text and add it here if required.

## Other components and absent components

- `3rdparty/` contains only the `nanopb/` component; no other third-party
  component was found in this worktree.
- open62541 (MPL-2.0): no `open62541` directory, file, or license text was
  found in this worktree. 本工作树未发现 open62541，需 owner 决定在产品集成时追加声明。
- BACnet, CanFestival, and other GPL third-party stacks: no such directories
  or license files were found in this worktree; no notices are listed for
  absent components.
