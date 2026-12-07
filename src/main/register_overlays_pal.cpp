#include "pal_symbols.h"
#include "../../RecompiledFuncsPAL/recomp_overlays.inl"
#include "librecomp/overlays.hpp"

namespace sk1 {
void register_pal_overlays() {
    recomp::overlays::register_overlays(
        {section_table, ARRLEN(section_table), num_sections},
        {overlay_sections_by_index, ARRLEN(overlay_sections_by_index)});
}
}
