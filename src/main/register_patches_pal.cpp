#include "pal_symbols.h"
#include "../../RecompiledPatchesPAL/patches_bin.h"
#include "../../RecompiledPatchesPAL/recomp_overlays.inl"
#include "librecomp/overlays.hpp"

namespace sk1 {
void register_pal_patches() {
    recomp::overlays::register_patches(pal_mm_patches_bin, sizeof(pal_mm_patches_bin), section_table, ARRLEN(section_table));
    recomp::overlays::register_base_exports(export_table);
    recomp::overlays::register_base_events(event_names);
    recomp::overlays::register_manual_patch_symbols(manual_patch_symbols);
}
}
