#include "QuickItemWheel.h"

#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <fast/Fast3dGui.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/SohGui/ImGuiUtils.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
#include "functions.h"
extern PlayState* gPlayState;
}

#define CVAR_QUICK_WHEEL_NAME CVAR_ENHANCEMENT("QuickItemWheel")
#define CVAR_QUICK_WHEEL_VALUE CVarGetInteger(CVAR_QUICK_WHEEL_NAME, 0)
// 0 = C-Izquierda, 1 = C-Abajo, 2 = C-Derecha
#define CVAR_QUICK_WHEEL_TARGET_VALUE CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelTarget"), 1)

namespace {

constexpr int kAgeReqNone = 9;
constexpr int kSlotCount = 24;
constexpr float kStickDeadzone = 40.0f;

struct WheelEntry {
    uint8_t slot;
    uint8_t item;
};

bool sWheelOpen = false;
int sSelected = -1;
std::vector<WheelEntry> sEntries;

bool SlotMeetsAge(int slot) {
    return gSlotAgeReqs[slot] == kAgeReqNone || gSlotAgeReqs[slot] == gSaveContext.linkAge;
}

void BuildEntries() {
    sEntries.clear();
    for (int slot = 0; slot < kSlotCount; slot++) {
        uint8_t item = gSaveContext.inventory.items[slot];
        if (item == ITEM_NONE || item == ITEM_SOLD_OUT) {
            continue;
        }
        if (!SlotMeetsAge(slot)) {
            continue;
        }
        if (itemMapping.find(item) == itemMapping.end()) {
            continue;
        }
        sEntries.push_back({ static_cast<uint8_t>(slot), item });
    }
}

// Misma lógica que el menú de pausa (KaleidoScope_UpdateItemEquip) para equipar a un botón C.
void EquipToButton(PlayState* play, uint8_t item, uint8_t slot, int targetC) {
    if (item == ITEM_ARROW_FIRE || item == ITEM_ARROW_ICE || item == ITEM_ARROW_LIGHT) {
        item = item == ITEM_ARROW_FIRE  ? ITEM_BOW_ARROW_FIRE
               : item == ITEM_ARROW_ICE ? ITEM_BOW_ARROW_ICE
                                        : ITEM_BOW_ARROW_LIGHT;
        if (!CVarGetInteger(CVAR_ENHANCEMENT("SeparateArrows"), 0)) {
            slot = SLOT_BOW;
        }
    }

    uint16_t targetButtonIndex = targetC + 1;
    for (uint16_t otherSlotIndex = 0; otherSlotIndex < ARRAY_COUNT(gSaveContext.equips.cButtonSlots);
         otherSlotIndex++) {
        uint16_t otherButtonIndex = otherSlotIndex + 1;
        if (otherSlotIndex == targetC) {
            continue;
        }

        if (slot == gSaveContext.equips.cButtonSlots[otherSlotIndex]) {
            if (gSaveContext.equips.buttonItems[targetButtonIndex] != ITEM_NONE) {
                gSaveContext.equips.buttonItems[otherButtonIndex] = gSaveContext.equips.buttonItems[targetButtonIndex];
                gSaveContext.equips.cButtonSlots[otherSlotIndex] = gSaveContext.equips.cButtonSlots[targetC];
                Interface_LoadItemIcon2(play, otherButtonIndex);
            } else {
                gSaveContext.equips.buttonItems[otherButtonIndex] = ITEM_NONE;
                gSaveContext.equips.cButtonSlots[otherSlotIndex] = SLOT_NONE;
            }
        }

        if (item == ITEM_BOW) {
            if (gSaveContext.equips.buttonItems[otherButtonIndex] >= ITEM_BOW_ARROW_FIRE &&
                gSaveContext.equips.buttonItems[otherButtonIndex] <= ITEM_BOW_ARROW_LIGHT &&
                !CVarGetInteger(CVAR_ENHANCEMENT("SeparateArrows"), 0)) {
                gSaveContext.equips.buttonItems[otherButtonIndex] = gSaveContext.equips.buttonItems[targetButtonIndex];
                gSaveContext.equips.cButtonSlots[otherSlotIndex] = gSaveContext.equips.cButtonSlots[targetC];
                Interface_LoadItemIcon2(play, otherButtonIndex);
            }
        }
    }

    gSaveContext.equips.buttonItems[targetButtonIndex] = item;
    gSaveContext.equips.cButtonSlots[targetC] = slot;
    Interface_LoadItemIcon1(play, targetButtonIndex);
}

bool CanOpenWheel(PlayState* play) {
    if (play == nullptr || gSaveContext.gameMode != 0) {
        return false;
    }
    if (play->pauseCtx.state != 0 || play->msgCtx.msgMode != 0 || play->transitionTrigger != TRANS_TRIGGER_OFF) {
        return false;
    }
    if (play->csCtx.state != CS_STATE_IDLE) {
        return false;
    }
    return true;
}

void PlayChime(uint16_t sfx) {
    Audio_PlaySfxGeneral(sfx, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale, &gSfxDefaultFreqAndVolScale,
                         &gSfxDefaultReverb);
}

} // namespace

namespace QuickItemWheel {

void Window::Draw() {
    PlayState* play = gPlayState;
    if (!CVAR_QUICK_WHEEL_VALUE || !CanOpenWheel(play)) {
        sWheelOpen = false;
        sSelected = -1;
        return;
    }

    Input* input = &play->state.input[0];
    const bool held = CHECK_BTN_ALL(input->cur.button, BTN_L);
    const int target = std::clamp(CVAR_QUICK_WHEEL_TARGET_VALUE, 0, 2);

    if (held && !sWheelOpen) {
        BuildEntries();
        if (sEntries.empty()) {
            return;
        }
        sWheelOpen = true;
        sSelected = -1;
        const uint8_t equippedSlot = gSaveContext.equips.cButtonSlots[target];
        for (size_t i = 0; i < sEntries.size(); i++) {
            if (sEntries[i].slot == equippedSlot) {
                sSelected = static_cast<int>(i);
            }
        }
    }

    if (!sWheelOpen) {
        return;
    }

    const int count = static_cast<int>(sEntries.size());

    if (!held) {
        if (sSelected >= 0 && sSelected < count) {
            const WheelEntry& entry = sEntries[sSelected];
            if (entry.slot != gSaveContext.equips.cButtonSlots[target]) {
                EquipToButton(play, entry.item, entry.slot, target);
                PlayChime(NA_SE_SY_DECIDE);
            }
        }
        sWheelOpen = false;
        sSelected = -1;
        return;
    }

    // Elegir con el stick: 0 = arriba, sentido horario.
    const float stickX = input->cur.stick_x;
    const float stickY = input->cur.stick_y;
    if (std::sqrt(stickX * stickX + stickY * stickY) > kStickDeadzone) {
        const float twoPi = 6.28318530718f;
        float angle = std::atan2(stickX, stickY);
        if (angle < 0.0f) {
            angle += twoPi;
        }
        const int index = static_cast<int>(std::lround(angle / (twoPi / count))) % count;
        if (index != sSelected) {
            sSelected = index;
            PlayChime(NA_SE_SY_CURSOR);
        }
    }

    auto gui = std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui());
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetForegroundDrawList();

    const float minSide = std::min(vp->Size.x, vp->Size.y);
    const float radius = minSide * 0.24f;
    const float iconSize = minSide * 0.075f;
    const ImVec2 center(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f);
    const float twoPi = 6.28318530718f;

    dl->AddCircleFilled(center, radius + iconSize * 1.2f, IM_COL32(0, 0, 0, 150), 64);

    for (int i = 0; i < count; i++) {
        const float angle = (twoPi / count) * i;
        const ImVec2 pos(center.x + std::sin(angle) * radius, center.y - std::cos(angle) * radius);
        const bool selected = (i == sSelected);
        const float half = (selected ? iconSize * 1.25f : iconSize) * 0.5f;

        if (selected) {
            dl->AddCircleFilled(pos, half * 1.35f, IM_COL32(255, 255, 255, 60), 32);
            dl->AddCircle(pos, half * 1.35f, IM_COL32(255, 255, 255, 220), 32, 3.0f);
        }

        const ImU32 tint = selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 255, 255, 170);
        dl->AddImage(gui->GetTextureByName(itemMapping[sEntries[i].item].name), ImVec2(pos.x - half, pos.y - half),
                     ImVec2(pos.x + half, pos.y + half), ImVec2(0, 0), ImVec2(1, 1), tint);
    }
}

} // namespace QuickItemWheel

static void RegisterQuickItemWheel() {
    // Mientras la rueda está abierta el stick sirve para elegir, no para mover a Link.
    COND_VB_SHOULD(VB_PLAYER_USE_CONTROL_STICK, CVAR_QUICK_WHEEL_VALUE, {
        if (sWheelOpen) {
            *should = false;
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterQuickItemWheel, { CVAR_QUICK_WHEEL_NAME });
