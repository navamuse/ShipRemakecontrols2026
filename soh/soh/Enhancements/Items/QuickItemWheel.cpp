#include "QuickItemWheel.h"

#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <fast/Fast3dGui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/SohGui/ImGuiUtils.h"
#include "soh/util.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
#include "functions.h"
extern PlayState* gPlayState;
}

#define CVAR_REMAKE_HUD_VALUE CVarGetInteger(CVAR_ENHANCEMENT("RemakeHud"), 0)
#define CVAR_QUICK_WHEEL_NAME CVAR_ENHANCEMENT("QuickItemWheel")
#define CVAR_QUICK_WHEEL_VALUE CVarGetInteger(CVAR_QUICK_WHEEL_NAME, 0)
// 0 = C-Izquierda, 1 = C-Abajo, 2 = C-Derecha
#define CVAR_QUICK_WHEEL_TARGET_VALUE CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelTarget"), 1)

namespace {

constexpr int kAgeReqNone = 9;
constexpr int kSlotCount = 24;
constexpr float kStickThreshold = 30.0f;

struct WheelEntry {
    uint8_t slot;
    uint8_t item;
};

bool sWheelOpen = false;
bool sCancelled = false;
int sSelected = 0;
int sLastStickDir = 0;
float sRepeatTimer = 0.0f;
float sScroll = 0.0f;
// Valor real del stick derecho: mientras el selector está abierto se pone a cero para el juego (la cámara no se
// mueve) y esta copia es la que lee el selector.
float sRawRightX = 0.0f;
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

// Munición que se muestra sobre el objeto (-1 si el objeto no usa munición).
static int GetAmmo(uint8_t item) {
    switch (item) {
        case ITEM_STICK:
        case ITEM_NUT:
        case ITEM_BOMB:
        case ITEM_BOW:
        case ITEM_SLINGSHOT:
        case ITEM_BOMBCHU:
        case ITEM_BEAN:
            return AMMO(item);
        case ITEM_ARROW_FIRE:
        case ITEM_ARROW_ICE:
        case ITEM_ARROW_LIGHT:
        case ITEM_BOW_ARROW_FIRE:
        case ITEM_BOW_ARROW_ICE:
        case ITEM_BOW_ARROW_LIGHT:
            return AMMO(ITEM_BOW);
        default:
            return -1;
    }
}

static void DrawShadowedText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const char* text) {
    dl->AddText(font, size, ImVec2(pos.x + size * 0.06f, pos.y + size * 0.06f), IM_COL32(0, 0, 0, 220), text);
    dl->AddText(font, size, pos, color, text);
}

static void DrawCenteredText(ImDrawList* dl, ImFont* font, float size, ImVec2 center, ImU32 color, const char* text) {
    ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
    DrawShadowedText(dl, font, size, ImVec2(center.x - textSize.x * 0.5f, center.y), color, text);
}

// Recuadro del objeto equipado arriba a la derecha, como en el HUD del remake: el objeto con su munición,
// una pestaña "R" encima y la etiqueta "ZR" debajo. Reemplaza a los botones C, que se ocultan.
static void DrawHudItemSlot(PlayState* play) {
    if (play == nullptr || gSaveContext.gameMode != 0 || play->pauseCtx.state != 0) {
        return;
    }
    // Sigue la transparencia del HUD del juego (se oculta en cinemáticas y menús).
    const float alpha = std::clamp(static_cast<float>(play->interfaceCtx.cDownAlpha) / 255.0f, 0.0f, 1.0f);
    if (alpha <= 0.0f) {
        return;
    }

    const int target = std::clamp(CVAR_QUICK_WHEEL_TARGET_VALUE, 0, 2);
    uint8_t item = gSaveContext.equips.buttonItems[target + 1];
    if (item == ITEM_NONE) {
        return;
    }
    uint8_t iconItem = item;
    if (iconItem >= ITEM_BOW_ARROW_FIRE && iconItem <= ITEM_BOW_ARROW_LIGHT) {
        iconItem = static_cast<uint8_t>(ITEM_ARROW_FIRE + (iconItem - ITEM_BOW_ARROW_FIRE));
    }
    auto it = itemMapping.find(iconItem);
    if (it == itemMapping.end()) {
        return;
    }

    auto gui = std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui());
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();

    const float minSide = std::min(vp->Size.x, vp->Size.y);
    const float box = minSide * 0.12f;
    const float margin = minSide * 0.035f;
    const ImVec2 mn(vp->Pos.x + vp->Size.x - margin - box, vp->Pos.y + margin + box * 0.30f);
    const ImVec2 mx(mn.x + box, mn.y + box);
    const int a = static_cast<int>(alpha * 255.0f);

    dl->AddRectFilled(mn, mx, IM_COL32(24, 20, 16, static_cast<int>(alpha * 215.0f)), box * 0.08f);
    dl->AddRect(mn, mx, IM_COL32(210, 200, 180, a), box * 0.08f, 0, box * 0.03f);

    const float pad = box * 0.12f;
    dl->AddImage(gui->GetTextureByName(it->second.name), ImVec2(mn.x + pad, mn.y + pad),
                 ImVec2(mx.x - pad, mx.y - pad), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, a));

    const int ammo = GetAmmo(item);
    if (ammo >= 0) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d", ammo);
        const float fs = box * 0.36f;
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, buf);
        DrawShadowedText(dl, font, fs, ImVec2(mx.x - ts.x - box * 0.06f, mx.y - ts.y - box * 0.04f),
                         IM_COL32(255, 255, 255, a), buf);
    }

    // Pestaña "R" arriba: recuerda que L/R eligen el objeto.
    const float tab = box * 0.26f;
    const ImVec2 tabMin(mn.x + box * 0.5f - tab * 0.5f, mn.y - tab * 1.15f);
    dl->AddRectFilled(tabMin, ImVec2(tabMin.x + tab, tabMin.y + tab), IM_COL32(235, 230, 220, a), tab * 0.25f);
    DrawCenteredText(dl, font, tab * 0.8f, ImVec2(tabMin.x + tab * 0.5f, tabMin.y + tab * 0.08f),
                     IM_COL32(40, 36, 30, a), "R");

    // Etiqueta "ZR" abajo: el botón que usa el objeto.
    const float lw = box * 0.46f;
    const float lh = box * 0.26f;
    const ImVec2 lblMin(mn.x + box * 0.5f - lw * 0.5f, mx.y + box * 0.10f);
    dl->AddRectFilled(lblMin, ImVec2(lblMin.x + lw, lblMin.y + lh), IM_COL32(235, 230, 220, a), lh * 0.25f);
    DrawCenteredText(dl, font, lh * 0.82f, ImVec2(lblMin.x + lw * 0.5f, lblMin.y + lh * 0.06f),
                     IM_COL32(40, 36, 30, a), "ZR");
}

void Window::Draw() {
    PlayState* play = gPlayState;
    if (CVAR_REMAKE_HUD_VALUE) {
        DrawHudItemSlot(play);
    }
    if (!CVAR_QUICK_WHEEL_VALUE || !CanOpenWheel(play)) {
        sWheelOpen = false;
        return;
    }

    Input* input = &play->state.input[0];
    const bool held = CHECK_BTN_ALL(input->cur.button, BTN_L);
    const int target = std::clamp(CVAR_QUICK_WHEEL_TARGET_VALUE, 0, 2);
    const float dt = ImGui::GetIO().DeltaTime;

    if (held && !sWheelOpen && !sCancelled) {
        BuildEntries();
        if (sEntries.empty()) {
            return;
        }
        sWheelOpen = true;
        sSelected = 0;
        sLastStickDir = 0;
        sRepeatTimer = 0.0f;
        const uint8_t equippedSlot = gSaveContext.equips.cButtonSlots[target];
        for (size_t i = 0; i < sEntries.size(); i++) {
            if (sEntries[i].slot == equippedSlot) {
                sSelected = static_cast<int>(i);
            }
        }
        sScroll = static_cast<float>(sSelected);
    }

    if (!held) {
        sCancelled = false;
    }

    if (!sWheelOpen) {
        return;
    }

    const int count = static_cast<int>(sEntries.size());

    // B cancela sin equipar.
    if (CHECK_BTN_ALL(input->press.button, BTN_B)) {
        sCancelled = true;
        sWheelOpen = false;
        PlayChime(NA_SE_SY_CANCEL);
        return;
    }

    // Soltar L confirma.
    if (!held) {
        if (sSelected >= 0 && sSelected < count) {
            const WheelEntry& entry = sEntries[sSelected];
            if (entry.slot != gSaveContext.equips.cButtonSlots[target]) {
                EquipToButton(play, entry.item, entry.slot, target);
                PlayChime(NA_SE_SY_DECIDE);
            }
        }
        sWheelOpen = false;
        return;
    }

    // Mover con el stick izquierdo o el derecho (el que esté más inclinado); al mantenerlo repite.
    const float leftX = input->cur.stick_x;
    const float rightX = sRawRightX;
    const float stickX = std::fabs(rightX) > std::fabs(leftX) ? rightX : leftX;
    const int dir = stickX > kStickThreshold ? 1 : (stickX < -kStickThreshold ? -1 : 0);
    int step = 0;
    if (dir == 0) {
        sLastStickDir = 0;
    } else if (dir != sLastStickDir) {
        sLastStickDir = dir;
        sRepeatTimer = 0.35f;
        step = dir;
    } else {
        sRepeatTimer -= dt;
        if (sRepeatTimer <= 0.0f) {
            sRepeatTimer = 0.12f;
            step = dir;
        }
    }
    if (step != 0) {
        const int next = std::clamp(sSelected + step, 0, count - 1);
        if (next != sSelected) {
            sSelected = next;
            PlayChime(NA_SE_SY_CURSOR);
        }
    }

    // Desplazamiento suave hacia el objeto elegido.
    sScroll += (static_cast<float>(sSelected) - sScroll) * (1.0f - std::exp(-dt * 18.0f));

    auto gui = std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui());
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();

    const float minSide = std::min(vp->Size.x, vp->Size.y);
    const float box = minSide * 0.14f;
    const float gap = box * 0.22f;
    const ImVec2 center(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f);

    dl->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), IM_COL32(0, 0, 0, 170));

    for (int i = 0; i < count; i++) {
        const float offset = static_cast<float>(i) - sScroll;
        const float px = center.x + offset * (box + gap);
        if (px < vp->Pos.x - box || px > vp->Pos.x + vp->Size.x + box) {
            continue;
        }

        const float closeness = std::max(0.0f, 1.0f - std::fabs(offset));
        const float half = box * 0.5f * (1.0f + 0.22f * closeness);
        const ImVec2 mn(px - half, center.y - half);
        const ImVec2 mx(px + half, center.y + half);
        const bool selected = (i == sSelected);

        dl->AddRectFilled(mn, mx, selected ? IM_COL32(120, 88, 40, 245) : IM_COL32(58, 44, 30, 235), box * 0.06f);
        dl->AddRect(mn, mx, selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(0, 0, 0, 170), box * 0.06f, 0,
                    selected ? box * 0.045f : box * 0.02f);

        const float pad = half * 0.14f;
        dl->AddImage(gui->GetTextureByName(itemMapping[sEntries[i].item].name), ImVec2(mn.x + pad, mn.y + pad),
                     ImVec2(mx.x - pad, mx.y - pad), ImVec2(0, 0), ImVec2(1, 1),
                     selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 255, 255, 190));

        const int ammo = GetAmmo(sEntries[i].item);
        if (ammo >= 0) {
            char buf[8];
            snprintf(buf, sizeof(buf), "%d", ammo);
            const float fs = half * 0.62f;
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, buf);
            DrawShadowedText(dl, font, fs, ImVec2(mx.x - ts.x - half * 0.1f, mx.y - ts.y - half * 0.05f),
                             IM_COL32(255, 255, 255, 255), buf);
        }
    }

    // Nombre del objeto elegido.
    if (sSelected >= 0 && sSelected < count) {
        const std::string& name = SohUtils::GetItemName(sEntries[sSelected].item);
        DrawCenteredText(dl, font, minSide * 0.075f, ImVec2(center.x, center.y + box * 0.95f),
                         IM_COL32(255, 255, 255, 255), name.c_str());
    }

    // Ayuda de controles.
    DrawCenteredText(dl, font, minSide * 0.034f, ImVec2(center.x, vp->Pos.y + vp->Size.y * 0.88f),
                     IM_COL32(230, 230, 230, 255), "Stick: Seleccionar     Soltar L o R: Equipar     B: Atras");
}

} // namespace QuickItemWheel

static void RegisterQuickItemWheel() {
    // Mientras la fila está abierta el juego queda en pausa: ningún actor se actualiza.
    COND_HOOK(ShouldActorUpdate, CVAR_QUICK_WHEEL_VALUE, [](void*, bool* result) {
        if (sWheelOpen) {
            *result = false;
        }
    });
    // El stick derecho elige objetos: se guarda su valor real y el juego lo recibe en cero mientras está abierta,
    // así la cámara no se mueve detrás del selector.
    COND_HOOK(OnGameStateMainStart, CVAR_QUICK_WHEEL_VALUE, []() {
        PlayState* play = gPlayState;
        if (play == nullptr) {
            return;
        }
        Input* input = &play->state.input[0];
        sRawRightX = static_cast<float>(input->cur.right_stick_x);
        if (sWheelOpen) {
            input->cur.right_stick_x = 0;
            input->cur.right_stick_y = 0;
            input->press.right_stick_x = 0;
            input->press.right_stick_y = 0;
        }
    });
    // Por seguridad el stick tampoco mueve a Link mientras está abierta.
    COND_VB_SHOULD(VB_PLAYER_USE_CONTROL_STICK, CVAR_QUICK_WHEEL_VALUE, {
        if (sWheelOpen) {
            *should = false;
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterQuickItemWheel, { CVAR_QUICK_WHEEL_NAME });
