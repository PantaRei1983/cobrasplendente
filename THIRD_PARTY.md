# Third-party work

cobrasplendente itself is under the MIT licence (`LICENSE`).

## MAME

What is known of the Cobra and NWK-TR hardware comes from MAME. These files are C ports or rewrites of parts of it:

| here | from |
|---|---|
| `src/board.c`, `src/gfx.c` | `src/mame/konami/cobra.cpp` (Ville Linde), with the Racing Jam DX work of pull request 17119 |
| `src/p403.c` | `src/devices/cpu/powerpc/ppccom.cpp` (Aaron Giles) |
| `src/psac.c` | `src/mame/konami/k001604.cpp` (Ville Linde) |
| `src/sound.c` | `src/devices/sound/rf5c400.cpp` (Ville Linde) |
| the ADC in `src/board.c` | `src/devices/machine/adc1038.cpp` (Ville Linde) |
| `src/nwk/board.c` | `src/mame/konami/nwk-tr.cpp`, `konppc.cpp` (Ville Linde), `k033906.cpp` (Fabio Priuli), `src/devices/machine/adc1213x.cpp` (smf) |
| `src/nwk/sharc.c`, `src/nwk/sharc_ops.h` | `src/devices/cpu/sharc/` (Ville Linde) |
| `src/nwk/voodoo.c`, `src/nwk/raster.c`, the shader in `src/nwk/render.c` | `src/devices/video/voodoo.cpp`, `voodoo_render.cpp` (Aaron Giles) |
| `src/nwk/lan.c` | `src/mame/konami/konami_gn676_lan.cpp` (Ville Linde, windyfairy), `src/devices/machine/x76f041.cpp` (smf) |
| `src/nwk/sound68.c` | `src/mame/konami/nwk-tr.cpp`, `src/devices/sound/k056800.cpp` (Ville Linde) |

They are under the BSD-3-Clause licence:

> Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
>
> 1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
> 2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.
> 3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.
>
> THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## The Namco System 2x engine

`engine/` (the menu, display settings, key and pad bindings, frame pacing, sound output, force feedback) comes from the MIT-licensed engine of the
Namco recompilation projects, Copyright (c) 2026 cmcrann (`engine/LICENSE`), trimmed to what this board needs.
`engine/eng_speakers.h` (5.1) starts from LuKa-86's in Polygonizer, MIT too.

## Libraries

| Library | Licence | Used for |
|---|---|---|
| `third_party/libchdr` (with the LZMA SDK, miniz and zstd in `deps/`) | BSD-3-Clause; public domain, MIT, BSD | reading the CHD and the ROM zip |
| `third_party/nuklear.h`, `nuklear_sdl_gl2.h` | MIT / public domain | the menu |
| `third_party/fonts` (Poppins) | SIL Open Font License | the menu |
| `third_party/stb_image.h` (Sean Barrett) | public domain / MIT | the logo in the launcher |
| `third_party/smaa` (Jimenez, Echevarria, Masia, Navarro, Gutierrez) | MIT | the SMAA antialiasing |
| SDL2 | zlib | window, input, sound |

The idea of a launcher that recompiles the player's own dumps on his PC is spita90's konami-viper-recomp.
