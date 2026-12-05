#include "patches.h"
#include "game/menu/course_select/course_select_menu.h"
#include "game/menu/course_select/course_select_ui.h"
#include "game/menu/main_menu/controller_main_menu_flow.h"
#include "game/menu/renderer/menu_render_utils.h"
#include "game/engine/asset_manager.h"
#include "game/engine/relocatable_heap.h"
#include "game/race/player/race_player_input.h"

// @recomp Only JP's wider foreground bounds expose the hidden board-level list.
#if defined(VERSION_JP)
RECOMP_PATCH void drawCourseSelectExtraCourseIconList(CourseSelectExtraCourseIconListActor *arg0) {
    s32 overlayTile;
    s32 iconAlpha;
    s32 playerIndex;
    s32 iconIndex;
    // @recomp Share the inset left clip between the level icons and their highlight.
    s32 clipLeft;

    for (playerIndex = 0; playerIndex < gPlayerCount; playerIndex++) {
        if (gMenuChoicePromptState[playerIndex] != 0) {
            if (gMenuChoicePromptState[playerIndex] != 9) {
                overlayTile = (playerIndex >= 2) * 0x8C;
                // @recomp Keep the hidden list out of the native 16-pixel left margin,
                // while preserving any narrower actor-specific clipping bounds.
                clipLeft = arg0->clipLeft - overlayTile;
                if (clipLeft > 144) {
                    clipLeft = 144;
                }
                for (iconIndex = arg0->itemCounts[playerIndex] - 1; iconIndex >= 0; iconIndex--) {
                    if (gMenuChoicePromptState[playerIndex] == 1) {
                        iconAlpha = 0x100;
                    } else if ((iconIndex + 2) == gMenuChoicePromptState[playerIndex]) {
                        iconAlpha = 0x100;
                    } else {
                        iconAlpha = 0x60;
                    }
                    drawMenuSpriteWithAlphaClipped(
                        arg0->iconX[playerIndex][iconIndex],
                        arg0->iconY[playerIndex][iconIndex],
                        getRelocatableHeapBlockBase(gAssetHandles[0x21]),
                        arg0->tileIndices[playerIndex][iconIndex],
                        0x20,
                        0x20,
                        0,
                        iconAlpha,
                        0,
                        clipLeft, // @recomp Apply the inset clip to the level icons.
                        arg0->clipTop,
                        arg0->clipRight,
                        arg0->clipBottom
                    );
                }
                if (gCourseSelectInputLocked == 0) {
                    if ((gMenuChoicePromptState[playerIndex] >= 2) && (gMenuChoicePromptState[playerIndex] < 5)) {
                        if (gPlayerCount == 1) {
                            overlayTile = 0xF;
                        } else {
                            overlayTile = 0x1B;
                        }
                        // @recomp Clip the highlight too: its original unclipped draw
                        // exposes a yellow border fragment at native X=0..8 in Paint.
                        drawMenuSpriteWithAlphaClipped(
                            arg0->iconX[playerIndex][0],
                            (s16)(arg0->iconY[playerIndex][0] +
                                  ((gMenuChoicePromptState[playerIndex] - 2) * arg0->rowSpacing[playerIndex])),
                            getRelocatableHeapBlockBase(gAssetHandles[0x21]),
                            overlayTile,
                            0x20,
                            0x20,
                            0,
                            ((CourseSelectExtraCourseIconListActor *)&((u8 *)&arg0->task)[playerIndex * 2])->alpha[0],
                            0,
                            clipLeft,
                            arg0->clipTop,
                            arg0->clipRight,
                            arg0->clipBottom
                        );
                    }
                }
            }
        }
    }
}

#endif
