#include "QuickItemWheel.h"

#include <libultraship/bridge/consolevariablebridge.h>
#include <SDL2/SDL.h>
#include <ship/Context.h>
#include <fast/Fast3dGui.h>
#include <fast/resource/type/Texture.h>
#include <ship/resource/ResourceManager.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <map>
#include <vector>

#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/Enhancements/cosmetics/cosmeticsTypes.h"
#include "soh/cvar_prefixes.h"
#include "soh/SohGui/ImGuiUtils.h"
#include "soh/util.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
#include "functions.h"
extern PlayState* gPlayState;
extern u8 gPlayerNearLadder;
extern u8 gPlayerPutAwayRequest;
extern u8 gPlayerAttackWhileTargeting;
extern u8 gPlayerImpulseTimer;
extern u8 gPlayerImpulseKick;
extern u8 gPlayerImpulseHeld;
extern void Inventory_ChangeEquipment(s16, u16);
extern void Player_SetEquipmentData(PlayState*, Player*);
extern void func_808328EC(Player*, u16);
}

#define CVAR_REMAKE_HUD_VALUE CVarGetInteger(CVAR_ENHANCEMENT("RemakeHud"), 0)
#define CVAR_QUICK_WHEEL_NAME CVAR_ENHANCEMENT("QuickItemWheel")
#define CVAR_QUICK_WHEEL_VALUE CVarGetInteger(CVAR_QUICK_WHEEL_NAME, 0)
// 0 = C-Izquierda, 1 = C-Abajo, 2 = C-Derecha
#define CVAR_QUICK_WHEEL_TARGET_VALUE CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelTarget"), 1)

namespace {

// Devuelve la textura de un icono de objeto. Los iconos normales de SoH se cargan con "loadExact" y se saltan los
// reemplazos de los paquetes de texturas (por eso se veian borrosos); aqui se cargan una vez permitiendo el paquete
// y, si no se puede, se usa el icono original.
ImTextureID ItemIconTexture(const ItemMapEntry& entry) {
    auto gui = std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui());
    static std::map<uint32_t, bool> sTried;
    const std::string hdName = "QIW_" + entry.name;
    if (!sTried[entry.id]) {
        sTried[entry.id] = true;
        auto res = Ship::Context::GetRawInstance()->GetResourceManager()->LoadResource(entry.texturePath, false);
        if (res != nullptr) {
            auto tex = std::static_pointer_cast<Fast::Texture>(res);
            if (tex->ImageData != nullptr) {
                gui->LoadGuiTexture(hdName, *tex, "", ImVec4(1, 1, 1, 1));
            }
        }
    }
    if (gui->HasTextureByName(hdName)) {
        return gui->GetTextureByName(hdName);
    }
    return gui->GetTextureByName(entry.name);
}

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

// Objetos que no van en el selector: la Lupa, las máscaras y las ocarinas (como en el remake, van en la cruceta).
bool IsAccessory(uint8_t item) {
    return item == ITEM_LENS || item == ITEM_OCARINA_FAIRY || item == ITEM_OCARINA_TIME ||
           (item >= ITEM_MASK_KEATON && item <= ITEM_MASK_TRUTH);
}

// A caballo el juego desactiva los botones C y solo deja el arco (en la B temporal): el selector muestra solo eso.
bool IsOnHorse() {
    if (gPlayState == nullptr) {
        return false;
    }
    Player* player = GET_PLAYER(gPlayState);
    return player != nullptr && (player->stateFlags1 & PLAYER_STATE1_ON_HORSE);
}

void BuildEntries() {
    sEntries.clear();
    const bool onHorse = IsOnHorse();
    for (int slot = 0; slot < kSlotCount; slot++) {
        uint8_t item = gSaveContext.inventory.items[slot];
        if (item == ITEM_NONE || item == ITEM_SOLD_OUT) {
            continue;
        }
        if (onHorse && slot != SLOT_BOW) {
            continue;
        }
        if (!SlotMeetsAge(slot)) {
            continue;
        }
        // Lupa de la Verdad y máscaras no van en el selector: se asignan a la cruceta desde el menú de objetos.
        if (IsAccessory(item)) {
            continue;
        }
        if (itemMapping.find(item) == itemMapping.end()) {
            continue;
        }
        sEntries.push_back({ static_cast<uint8_t>(slot), item });
    }
}

// Cuántos objetos hay en el selector y en qué posición está el equipado (para los cuadraditos del HUD).
uint8_t ButtonItemFor(uint8_t item);
uint8_t EquippedSlotFor(const WheelEntry& entry);

void CountSelectable(uint8_t equippedSlot, uint8_t equippedButtonItem, int* count, int* index) {
    *count = 0;
    *index = 0;
    const bool onHorse = IsOnHorse();
    for (int slot = 0; slot < kSlotCount; slot++) {
        const uint8_t item = gSaveContext.inventory.items[slot];
        if (onHorse && slot != SLOT_BOW) {
            continue;
        }
        if (item == ITEM_NONE || item == ITEM_SOLD_OUT || !SlotMeetsAge(slot) || IsAccessory(item) ||
            itemMapping.find(item) == itemMapping.end()) {
            continue;
        }
        const WheelEntry entry = { static_cast<uint8_t>(slot), item };
        if (EquippedSlotFor(entry) == equippedSlot && ButtonItemFor(item) == equippedButtonItem) {
            *index = *count;
        }
        (*count)++;
    }
}

// Objeto que queda en el botón al equipar este: las flechas mágicas se guardan como "arco con flecha" y comparten la
// ranura del arco, así que la ranura sola no basta para saber si algo ya está equipado.
uint8_t ButtonItemFor(uint8_t item) {
    switch (item) {
        case ITEM_ARROW_FIRE:
            return ITEM_BOW_ARROW_FIRE;
        case ITEM_ARROW_ICE:
            return ITEM_BOW_ARROW_ICE;
        case ITEM_ARROW_LIGHT:
            return ITEM_BOW_ARROW_LIGHT;
        default:
            return item;
    }
}

// Ranura que queda guardada en el botón C para esta entrada: las flechas mágicas, sin "flechas separadas", se guardan
// en la ranura del arco aunque en el selector tengan su propia ranura.
uint8_t EquippedSlotFor(const WheelEntry& entry) {
    if ((entry.item == ITEM_ARROW_FIRE || entry.item == ITEM_ARROW_ICE || entry.item == ITEM_ARROW_LIGHT) &&
        !CVarGetInteger(CVAR_ENHANCEMENT("SeparateArrows"), 0)) {
        return SLOT_BOW;
    }
    return entry.slot;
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

// Nombres en español para el selector (sin acentos: la fuente del menú no los garantiza).
const char* ItemNameEs(uint8_t item) {
    switch (item) {
        case ITEM_STICK: return "Palo Deku";
        case ITEM_NUT: return "Nuez Deku";
        case ITEM_BOMB: return "Bombas";
        case ITEM_BOW: return "Arco de Hadas";
        case ITEM_ARROW_FIRE: return "Flecha de Fuego";
        case ITEM_ARROW_ICE: return "Flecha de Hielo";
        case ITEM_ARROW_LIGHT: return "Flecha de Luz";
        case ITEM_DINS_FIRE: return "Fuego de Din";
        case ITEM_SLINGSHOT: return "Honda de Hadas";
        case ITEM_OCARINA_FAIRY: return "Ocarina de las Hadas";
        case ITEM_OCARINA_TIME: return "Ocarina del Tiempo";
        case ITEM_BOMBCHU: return "Bombchus";
        case ITEM_HOOKSHOT: return "Gancho";
        case ITEM_LONGSHOT: return "Gancho Largo";
        case ITEM_FARORES_WIND: return "Viento de Farore";
        case ITEM_BOOMERANG: return "Bumeran";
        case ITEM_LENS: return "Lupa de la Verdad";
        case ITEM_BEAN: return "Frijol Magico";
        case ITEM_HAMMER: return "Martillo Megaton";
        case ITEM_NAYRUS_LOVE: return "Amor de Nayru";
        case ITEM_MASK_KEATON: return "Mascara de Keaton";
        case ITEM_MASK_SKULL: return "Mascara de Calavera";
        case ITEM_MASK_SPOOKY: return "Mascara de Terror";
        case ITEM_MASK_BUNNY: return "Capucha de Conejo";
        case ITEM_MASK_GORON: return "Mascara de Goron";
        case ITEM_MASK_ZORA: return "Mascara de Zora";
        case ITEM_MASK_GERUDO: return "Mascara de Gerudo";
        case ITEM_MASK_TRUTH: return "Mascara de la Verdad";
        default: return nullptr;
    }
}

const char* DisplayName(uint8_t item) {
    if (CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelSpanish"), 0)) {
        if (const char* name = ItemNameEs(item)) {
            return name;
        }
    }
    return SohUtils::GetItemName(item).c_str();
}

void PlayChime(uint16_t sfx) {
    Audio_PlaySfxGeneral(sfx, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale, &gSfxDefaultFreqAndVolScale,
                         &gSfxDefaultReverb);
}

// Accesorio de la cruz arriba, como el hueco de accesorio del remake: la Lupa de la Verdad si la tienes y, si no, la
// máscara que tengas elegida en el menú de objetos.
struct DpadAccessory {
    uint8_t item = ITEM_NONE;
    uint8_t slot = SLOT_LENS;
};

DpadAccessory GetDpadAccessory() {
    DpadAccessory acc;
    const uint8_t trade = gSaveContext.inventory.items[SLOT_TRADE_CHILD];
    const bool hasMask = trade >= ITEM_MASK_KEATON && trade <= ITEM_MASK_TRUTH && SlotMeetsAge(SLOT_TRADE_CHILD);
    const bool hasLens = gSaveContext.inventory.items[SLOT_LENS] == ITEM_LENS;
    // Se elige en el menú de objetos con la A sobre la Lupa o sobre la máscara; sin elección, la Lupa.
    const bool wantsMask = CVarGetInteger(CVAR_ENHANCEMENT("RemakeAccessory"), 0) != 0;
    if (hasMask && (wantsMask || !hasLens)) {
        acc.item = trade;
        acc.slot = SLOT_TRADE_CHILD;
    } else if (hasLens) {
        acc.item = ITEM_LENS;
        acc.slot = SLOT_LENS;
    }
    return acc;
}

// Botas de la cruz abajo: las de hierro o las voladoras. Son las últimas que te pusiste en el menú de equipo.
int GetDpadBoots() {
    const bool iron = CHECK_OWNED_EQUIP(EQUIP_TYPE_BOOTS, EQUIP_VALUE_BOOTS_IRON - 1);
    const bool hover = CHECK_OWNED_EQUIP(EQUIP_TYPE_BOOTS, EQUIP_VALUE_BOOTS_HOVER - 1);
    const bool wantsHover = CVarGetInteger(CVAR_ENHANCEMENT("RemakeBoots"), 0) != 0;
    if (hover && (wantsHover || !iron)) {
        return EQUIP_VALUE_BOOTS_HOVER;
    }
    return iron ? EQUIP_VALUE_BOOTS_IRON : 0;
}

// Asigna sola la cruceta del remake usando la asignación nativa de "Equip Items on Dpad": arriba el accesorio,
// izquierda la ocarina. Abajo (botas) y derecha (Navi) no llevan objeto: las botas se cambian con un toque aparte.
void AutoAssignDpad() {
    const DpadAccessory acc = GetDpadAccessory();
    gSaveContext.equips.buttonItems[4] = acc.item;
    gSaveContext.equips.cButtonSlots[3] = acc.slot;

    const uint8_t ocarina = gSaveContext.inventory.items[SLOT_OCARINA];
    const bool hasOcarina = ocarina == ITEM_OCARINA_FAIRY || ocarina == ITEM_OCARINA_TIME;
    gSaveContext.equips.buttonItems[6] = hasOcarina ? ocarina : static_cast<uint8_t>(ITEM_NONE);
    gSaveContext.equips.cButtonSlots[5] = SLOT_OCARINA;

    gSaveContext.equips.buttonItems[5] = ITEM_NONE;
    gSaveContext.equips.buttonItems[7] = ITEM_NONE;
}

// Cruz abajo: un toque pone las botas de hierro y otro las quita (vuelven las Kokiri). Solo para Link adulto.
void ToggleDpadBoots(PlayState* play) {
    if (play == nullptr || gSaveContext.gameMode != 0 || play->pauseCtx.state != 0 || play->msgCtx.msgMode != 0 ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->csCtx.state != CS_STATE_IDLE || LINK_IS_CHILD ||
        GetDpadBoots() == 0) {
        return;
    }
    Player* player = GET_PLAYER(play);
    if (player->stateFlags1 & (PLAYER_STATE1_INPUT_DISABLED | PLAYER_STATE1_IN_ITEM_CS | PLAYER_STATE1_IN_CUTSCENE |
                               PLAYER_STATE1_TALKING | PLAYER_STATE1_DEAD) ||
        player->stateFlags2 & PLAYER_STATE2_OCARINA_PLAYING) {
        return;
    }
    const int chosen = GetDpadBoots();
    const int next = CUR_EQUIP_VALUE(EQUIP_TYPE_BOOTS) == chosen ? EQUIP_VALUE_BOOTS_KOKIRI : chosen;
    Inventory_ChangeEquipment(EQUIP_TYPE_BOOTS, next);
    Player_SetEquipmentData(play, player);
    func_808328EC(player, next == EQUIP_VALUE_BOOTS_IRON ? NA_SE_PL_WALK_HEAVYBOOTS : NA_SE_PL_CHANGE_ARMS);
}

// Con el HUD del remake activo se ocultan los botones A/B/C y la cruceta de fábrica (el mod dibuja los suyos), aunque
// el preset se haya aplicado con una versión anterior.
void EnsureHidden(const char* cvar) {
    if (CVarGetInteger(cvar, 0) != HIDDEN) {
        CVarSetInteger(cvar, HIDDEN);
    }
}

void EnsureRemakeHudHidden() {
    // Mismo criterio para los ajustes que el preset activa: el stick derecho toca las notas de la ocarina.
    if (CVarGetInteger(CVAR_SETTING("CustomOcarina.RightStick"), 0) == 0) {
        CVarSetInteger(CVAR_SETTING("CustomOcarina.RightStick"), 1);
    }
    EnsureHidden(CVAR_COSMETIC("HUD.AButton.PosType"));
    EnsureHidden(CVAR_COSMETIC("HUD.BButton.PosType"));
    EnsureHidden(CVAR_COSMETIC("HUD.StartButton.PosType"));
    EnsureHidden(CVAR_COSMETIC("HUD.CLeftButton.PosType"));
    EnsureHidden(CVAR_COSMETIC("HUD.CDownButton.PosType"));
    EnsureHidden(CVAR_COSMETIC("HUD.CRightButton.PosType"));
    EnsureHidden(CVAR_COSMETIC("HUD.CUpButton.PosType"));
    if (CVarGetInteger(CVAR_ENHANCEMENT("DpadEquips"), 0) != 0) {
        EnsureHidden(CVAR_COSMETIC("HUD.Dpad.PosType"));
    }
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

// Texto de la acción de la A (lo que el juego original muestra sobre el botón azul).
static const char* ActionLabel(u16 action) {
    static const char* const kEs[] = { "Atacar",  "Examinar", "Entrar",    "Volver",   "Abrir",   "Saltar",  "Aceptar",
                                       "Bucear",  "Acelerar", "Lanzar",    nullptr,    "Escalar", "Soltar",  "Bajar",
                                       "Guardar", "Hablar",   "Siguiente", "Agarrar",  "Detener", "Guardar", "Enrollar" };
    static const char* const kEn[] = { "Attack", "Check", "Enter", "Return", "Open",    "Jump",  "Decide",
                                       "Dive",   "Faster", "Throw", nullptr, "Climb",   "Drop",  "Down",
                                       "Save",   "Speak", "Next",  "Grab",   "Stop",    "Put Away", "Reel" };
    if (action >= sizeof(kEs) / sizeof(kEs[0])) {
        return nullptr;
    }
    return CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelSpanish"), 0) ? kEs[action] : kEn[action];
}

// Acción de la A en el estilo del remake: la A es un círculo crema con aro negro, a su derecha la acción sobre una
// franja oscura translúcida, y X / Y / B quedan como letras grises tenues alrededor. Solo aparece cuando hay una
// acción (examinar, hablar, abrir...) y sigue la transparencia del HUD.
// Aviso del impulso (X de Nintendo): al nadar y al trepar escaleras o enredaderas, arriba del rombo de botones.
static void DrawImpulsePrompt(PlayState* play) {
    if (play == nullptr || gSaveContext.gameMode != 0 || play->pauseCtx.state != 0 || play->msgCtx.msgMode != 0 ||
        !CVarGetInteger(CVAR_ENHANCEMENT("RemakeImpulse"), 0)) {
        return;
    }
    Player* p = GET_PLAYER(play);
    if (p == nullptr || !(p->stateFlags1 & (PLAYER_STATE1_IN_WATER | PLAYER_STATE1_CLIMBING_LADDER))) {
        return;
    }
    const float alpha = std::clamp(static_cast<float>(play->interfaceCtx.aAlpha) / 255.0f, 0.0f, 1.0f);
    if (alpha <= 0.0f) {
        return;
    }
    const bool es = CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelSpanish"), 0) != 0;
    const char* label = es ? "Sprint (Mantener)" : "Sprint (Hold)";
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    const float minSide = std::min(vp->Size.x, vp->Size.y);
    const int a = static_cast<int>(alpha * 255.0f);
    const float r = minSide * 0.026f; // botones un poco más chicos
    const float d = minSide * 0.046f; // separación del rombo (igual o mayor que antes, para que no se toquen)
    const ImVec2 mid(vp->Pos.x + vp->Size.x * 0.575f, vp->Pos.y + vp->Size.y * 0.80f);
    const ImVec2 pos(mid.x, mid.y - d);

    const float fs = r * 0.95f;
    const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
    const float padX = r * 0.45f;
    const ImVec2 pillMin(pos.x, pos.y - r * 0.62f);
    const ImVec2 pillMax(pos.x + r + ts.x + padX * 2.0f + r * 0.4f, pos.y + r * 0.62f);
    dl->AddRectFilled(pillMin, pillMax, IM_COL32(8, 8, 8, a * 6 / 10), r * 0.62f);
    DrawShadowedText(dl, font, fs, ImVec2(pos.x + r * 1.25f, pos.y - ts.y * 0.5f), IM_COL32(255, 255, 255, a), label);
    dl->AddCircleFilled(pos, r * 1.08f, IM_COL32(10, 10, 10, a), 32);
    dl->AddCircleFilled(pos, r * 0.90f, IM_COL32(245, 240, 228, a), 32);
    const ImVec2 xsz = font->CalcTextSizeA(r * 1.15f, FLT_MAX, 0.0f, "X");
    dl->AddText(font, r * 1.15f, ImVec2(pos.x - xsz.x * 0.5f, pos.y - xsz.y * 0.5f), IM_COL32(20, 20, 20, a), "X");
}

static void DrawActionPrompt(PlayState* play) {
    if (play == nullptr || gSaveContext.gameMode != 0 || play->pauseCtx.state != 0 || play->msgCtx.msgMode != 0) {
        return;
    }
    // Se muestran todas las acciones del juego salvo "Atacar" al caminar; con un enemigo fijado sí aparece.
    const u16 action = play->interfaceCtx.unk_1F0;
    const char* label = ActionLabel(action);
    if (action == DO_ACTION_ATTACK && GET_PLAYER(play)->focusActor == nullptr) {
        label = nullptr;
    }
    // Bucear se hace manteniendo la A: el aviso lo dice.
    static char sDiveLabel[40];
    if (label != nullptr && action == DO_ACTION_DIVE) {
        snprintf(sDiveLabel, sizeof(sDiveLabel), "%s (%s)", label,
                 CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelSpanish"), 0) ? "Mantener" : "Hold");
        label = sDiveLabel;
    }
    // Bajo el agua el juego cambia la acción de la A por un número (1 a 8): lo que falta para llegar al fondo que
    // permite la escama. El original lo muestra dentro del botón azul; aquí va en el círculo de la A.
    static char sDiveCountKey[4];
    const bool diveCount = action >= DO_ACTION_1 && action <= DO_ACTION_8;
    if (diveCount) {
        snprintf(sDiveCountKey, sizeof(sDiveCountKey), "%d", action - DO_ACTION_1 + 1);
        label = CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelSpanish"), 0) ? "Bucear" : "Dive";
    }
    float alpha = std::clamp(static_cast<float>(play->interfaceCtx.aAlpha) / 255.0f, 0.0f, 1.0f);
    // Escaleras y paredes trepables: el juego original no muestra acción, el remake sí.
    if (label == nullptr && gPlayerNearLadder && !(GET_PLAYER(play)->stateFlags1 & PLAYER_STATE1_CLIMBING_LADDER)) {
        label = ActionLabel(DO_ACTION_CLIMB);
        alpha = std::clamp(static_cast<float>(play->interfaceCtx.cDownAlpha) / 255.0f, 0.0f, 1.0f);
    }
    if (alpha <= 0.0f || label == nullptr) {
        return;
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    const float minSide = std::min(vp->Size.x, vp->Size.y);
    const int a = static_cast<int>(alpha * 255.0f);

    const float r = minSide * 0.026f;                   // radio de la A (un poco más chico que antes)
    const float d = minSide * 0.046f;                   // distancia de X / Y / B al centro del rombo
    const ImVec2 mid(vp->Pos.x + vp->Size.x * 0.575f, vp->Pos.y + vp->Size.y * 0.80f);
    // Guardar el arma y salir del apuntado van en la B (la A de Xbox); el resto de acciones, en la A.
    const bool isB = action == DO_ACTION_PUTAWAY || action == DO_ACTION_RETURN;
    const ImVec2 aPos = isB ? ImVec2(mid.x, mid.y + d) : ImVec2(mid.x + r * 1.30f, mid.y);
    const char* key = diveCount ? sDiveCountKey : (isB ? "B" : "A");

    // Fondo circular oscuro muy sutil detrás del rombo.
    dl->AddCircleFilled(mid, d + r * 0.55f, IM_COL32(0, 0, 0, a / 6), 32);

    // Franja de la acción: sale del botón activo hacia la derecha.
    const float fs = r * 0.95f;
    const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
    const float padX = r * 0.45f;
    const ImVec2 pillMin(aPos.x, aPos.y - r * 0.62f);
    const ImVec2 pillMax(aPos.x + r + ts.x + padX * 2.0f + r * 0.4f, aPos.y + r * 0.62f);
    dl->AddRectFilled(pillMin, pillMax, IM_COL32(8, 8, 8, a * 6 / 10), r * 0.62f);
    DrawShadowedText(dl, font, fs, ImVec2(aPos.x + r * 1.25f, aPos.y - ts.y * 0.5f), IM_COL32(255, 255, 255, a), label);

    // Los otros tres botones quedan como letras grises tenues: X arriba, Y izquierda y B abajo (o A a la derecha
    // cuando la acción es de la B).
    const float lf = r * 0.72f;
    const ImU32 grey = IM_COL32(190, 190, 190, a * 55 / 100);
    const struct { const char* t; float dx; float dy; } others[3] = { { "X", 0.0f, -d },
                                                                      { "Y", -d, 0.0f },
                                                                      { isB ? "A" : "B", isB ? d : 0.0f, isB ? 0.0f : d } };
    for (const auto& o : others) {
        const ImVec2 sz = font->CalcTextSizeA(lf, FLT_MAX, 0.0f, o.t);
        dl->AddText(font, lf, ImVec2(mid.x + o.dx - sz.x * 0.5f, mid.y + o.dy - sz.y * 0.5f), grey, o.t);
    }

    // Botón activo: círculo crema con aro negro grueso y letra negra.
    dl->AddCircleFilled(aPos, r * 1.08f, IM_COL32(10, 10, 10, a), 32);
    dl->AddCircleFilled(aPos, r * 0.90f, IM_COL32(245, 240, 228, a), 32);
    const ImVec2 asz = font->CalcTextSizeA(r * 1.15f, FLT_MAX, 0.0f, key);
    dl->AddText(font, r * 1.15f, ImVec2(aPos.x - asz.x * 0.5f, aPos.y - asz.y * 0.5f), IM_COL32(20, 20, 20, a), key);
}

static void DrawHexSlot(ImDrawList* dl, ImVec2 c, float r, bool lit, int a) {
    ImVec2 pts[6];
    for (int i = 0; i < 6; i++) {
        const float ang = (60.0f * i - 90.0f) * 3.14159265f / 180.0f;
        pts[i] = ImVec2(c.x + r * std::cos(ang), c.y + r * std::sin(ang));
    }
    dl->AddConvexPolyFilled(pts, 6, IM_COL32(18, 16, 14, static_cast<int>(a * 0.88f)));
    dl->AddPolyline(pts, 6, lit ? IM_COL32(255, 232, 150, a) : IM_COL32(170, 135, 70, a), ImDrawFlags_Closed,
                    r * (lit ? 0.08f : 0.06f));
}

static void DrawDpadCluster(PlayState* play) {
    if (play == nullptr || gSaveContext.gameMode != 0 || play->pauseCtx.state != 0 ||
        CVarGetInteger(CVAR_ENHANCEMENT("DpadEquips"), 0) == 0) {
        return;
    }
    const float alpha = std::clamp(static_cast<float>(play->interfaceCtx.cDownAlpha) / 255.0f, 0.0f, 1.0f);
    if (alpha <= 0.0f) {
        return;
    }
    const int a = static_cast<int>(alpha * 255.0f);

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float u = std::min(vp->Size.x, vp->Size.y);
    // Con más de 10 corazones el juego baja la barra de magia (segunda fila de corazones): la cruceta baja con ella
    // para no quedar tapada.
    const float rowShift = gSaveContext.healthCapacity > 0xA0 ? u * 0.045f : 0.0f;
    const ImVec2 acc(vp->Pos.x + u * 0.140f, vp->Pos.y + u * 0.265f + rowShift);

    // Accesorio (cruz arriba): Lupa de la Verdad o máscara.
    {
        const float r = u * 0.050f;
        const uint8_t item = gSaveContext.equips.buttonItems[4];
        // Como en el remake, el hexágono del accesorio solo aparece cuando hay un accesorio.
        const bool lit = (item == ITEM_LENS && play->actorCtx.lensActive) ||
                         (item != ITEM_LENS && item != ITEM_NONE && GET_PLAYER(play)->currentMask != PLAYER_MASK_NONE);
        auto it = itemMapping.find(item);
        if (item != ITEM_NONE && it != itemMapping.end()) {
            DrawHexSlot(dl, acc, r, lit, a);
            const float h = r * 0.78f;
            dl->AddImage(ItemIconTexture(it->second), ImVec2(acc.x - h, acc.y - h), ImVec2(acc.x + h, acc.y + h),
                         ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, a));
        }
    }

    // Fila: ocarina (cruz izquierda), icono de cruz y Navi (cruz derecha).
    {
        const float y = acc.y + u * 0.080f;
        const float h = u * 0.0255f;
        const float dx = u * 0.058f;   // ocarina a la izquierda de la cruz
        const float dxNavi = u * 0.052f; // Navi a la derecha
        const uint8_t oc = gSaveContext.equips.buttonItems[6];
        auto it = itemMapping.find(oc);
        if (oc != ITEM_NONE && it != itemMapping.end()) {
            const float oh = h * 1.10f;
            dl->AddImage(ItemIconTexture(it->second), ImVec2(acc.x - dx - oh, y - oh), ImVec2(acc.x - dx + oh, y + oh),
                         ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, a));
        }
        // Cruz: cuatro puntos blancos.
        const float pr = h * 0.30f;
        const float po = h * 0.52f;
        const ImVec2 dots[4] = { ImVec2(acc.x, y - po), ImVec2(acc.x, y + po), ImVec2(acc.x - po, y),
                                 ImVec2(acc.x + po, y) };
        for (int di = 0; di < 4; di++) {
            const ImVec2& d = dots[di];
            dl->AddCircleFilled(ImVec2(d.x + pr * 0.15f, d.y + pr * 0.2f), pr, IM_COL32(0, 0, 0, a / 2), 16);
            dl->AddCircleFilled(d, pr, IM_COL32(245, 240, 228, a), 16);
            // Pequeña flecha oscura dentro de cada punto, apuntando hacia fuera.
            const float ax = (di == 2) ? -1.0f : (di == 3) ? 1.0f : 0.0f;
            const float ay = (di == 0) ? -1.0f : (di == 1) ? 1.0f : 0.0f;
            const float t = pr * 0.55f;
            dl->AddTriangleFilled(ImVec2(d.x + ax * t, d.y + ay * t),
                                  ImVec2(d.x - ax * t * 0.2f + ay * t * 0.7f, d.y - ay * t * 0.2f + ax * t * 0.7f),
                                  ImVec2(d.x - ax * t * 0.2f - ay * t * 0.7f, d.y - ay * t * 0.2f - ax * t * 0.7f),
                                  IM_COL32(60, 56, 50, a));
        }
        // Navi como en el remake: cuatro alas redondeadas (dos grandes arriba, dos pequeñas abajo) y un cuerpo
        // redondo al centro; gris tenue en reposo y blanca cuando te llama.
        const bool naviCalls = play->interfaceCtx.naviCalling != 0;
        const ImVec2 nc(acc.x + dxNavi, y);
        const ImU32 wing = naviCalls ? IM_COL32(255, 255, 255, a) : IM_COL32(205, 205, 205, a * 85 / 100);
        const ImU32 body = naviCalls ? IM_COL32(255, 255, 255, a) : IM_COL32(150, 150, 150, a);
        auto ellipse = [&](ImVec2 c, float rx, float ry, float rot, ImU32 col) {
            ImVec2 pts[16];
            const float cr = std::cos(rot);
            const float sr = std::sin(rot);
            for (int i = 0; i < 16; i++) {
                const float ang = 6.2831853f * i / 16.0f;
                const float ex = rx * std::cos(ang);
                const float ey = ry * std::sin(ang);
                pts[i] = ImVec2(c.x + ex * cr - ey * sr, c.y + ex * sr + ey * cr);
            }
            dl->AddConvexPolyFilled(pts, 16, col);
        };
        ellipse(ImVec2(nc.x - h * 0.62f, nc.y - h * 0.34f), h * 0.74f, h * 0.36f, 0.61f, wing);
        ellipse(ImVec2(nc.x + h * 0.62f, nc.y - h * 0.34f), h * 0.74f, h * 0.36f, -0.61f, wing);
        ellipse(ImVec2(nc.x - h * 0.46f, nc.y + h * 0.30f), h * 0.50f, h * 0.27f, -0.45f, wing);
        ellipse(ImVec2(nc.x + h * 0.46f, nc.y + h * 0.30f), h * 0.50f, h * 0.27f, 0.45f, wing);
        dl->AddCircleFilled(nc, h * 0.30f, body, 16);
    }

    // Botas (cruz abajo): interruptor para ponérselas y quitárselas. Solo las usa el adulto y el hexágono aparece una
    // vez que tienes unas; se ilumina mientras las llevas puestas.
    const int dpadBoots = GetDpadBoots();
    if (!LINK_IS_CHILD && dpadBoots != 0) {
        auto it = itemMapping.find(dpadBoots == EQUIP_VALUE_BOOTS_HOVER ? ITEM_BOOTS_HOVER : ITEM_BOOTS_IRON);
        if (it != itemMapping.end()) {
            const float r = u * 0.050f;
            const ImVec2 bc(acc.x, acc.y + u * 0.080f + u * 0.082f);
            const bool lit = CUR_EQUIP_VALUE(EQUIP_TYPE_BOOTS) == dpadBoots;
            DrawHexSlot(dl, bc, r, lit, a);
            const float h = r * 0.78f;
            dl->AddImage(ItemIconTexture(it->second), ImVec2(bc.x - h, bc.y - h), ImVec2(bc.x + h, bc.y + h),
                         ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, a));
        }
    }
}

// Barra de aire como en el remake: junto a Link mientras estás sumergido, con seis tramos azules que se vacían de
// arriba abajo. Solo lee el tiempo bajo el agua que el juego ya cuenta (300 cuadros hasta ahogarse).
// Marco oscuro con borde fino y esquinas adornadas: el mismo estilo del recuadro de objeto del HUD (ZR).
static void DrawRemakeSlotFrame(ImDrawList* dl, ImVec2 mn, ImVec2 mx, float box, int a, bool selected) {
    dl->AddRectFilled(mn, mx, IM_COL32(14, 13, 12, static_cast<int>(a * 0.92f)), box * 0.05f);
    dl->AddRect(mn, mx, selected ? IM_COL32(255, 255, 255, a) : IM_COL32(190, 186, 176, static_cast<int>(a * 0.75f)),
                box * 0.05f, 0, selected ? box * 0.04f : box * 0.022f);
    for (int i = 0; i < 4; i++) {
        const float sx = (i & 1) ? -1.0f : 1.0f;
        const float sy = (i & 2) ? -1.0f : 1.0f;
        const ImVec2 corner((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y);
        const float o = box * 0.07f;
        const float l = box * 0.10f;
        dl->AddLine(ImVec2(corner.x + sx * o, corner.y + sy * (o + l)), ImVec2(corner.x + sx * o, corner.y + sy * o),
                    IM_COL32(70, 68, 64, a), box * 0.016f);
        dl->AddLine(ImVec2(corner.x + sx * o, corner.y + sy * o), ImVec2(corner.x + sx * (o + l), corner.y + sy * o),
                    IM_COL32(70, 68, 64, a), box * 0.016f);
    }
}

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
    // Las flechas mágicas del inventario no están seguidas en la tabla de objetos (fuego 0x04, hielo 0x0C, luz 0x12),
    // así que no se puede sumar un desplazamiento: se traduce una por una.
    if (iconItem == ITEM_BOW_ARROW_FIRE) {
        iconItem = ITEM_ARROW_FIRE;
    } else if (iconItem == ITEM_BOW_ARROW_ICE) {
        iconItem = ITEM_ARROW_ICE;
    } else if (iconItem == ITEM_BOW_ARROW_LIGHT) {
        iconItem = ITEM_ARROW_LIGHT;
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

    dl->AddRectFilled(mn, mx, IM_COL32(14, 13, 12, static_cast<int>(alpha * 235.0f)), box * 0.05f);
    dl->AddRect(mn, mx, IM_COL32(190, 186, 176, a), box * 0.05f, 0, box * 0.022f);
    // Esquinas adornadas muy sutiles, como el marco del remake.
    for (int i = 0; i < 4; i++) {
        const float sx = (i & 1) ? -1.0f : 1.0f;
        const float sy = (i & 2) ? -1.0f : 1.0f;
        const ImVec2 corner((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y);
        const float o = box * 0.07f;
        const float l = box * 0.10f;
        dl->AddLine(ImVec2(corner.x + sx * o, corner.y + sy * (o + l)), ImVec2(corner.x + sx * o, corner.y + sy * o),
                    IM_COL32(70, 68, 64, a), box * 0.016f);
        dl->AddLine(ImVec2(corner.x + sx * o, corner.y + sy * o), ImVec2(corner.x + sx * (o + l), corner.y + sy * o),
                    IM_COL32(70, 68, 64, a), box * 0.016f);
    }

    const float pad = box * 0.12f;
    // El objeto se ve apagado cuando el juego lo marca como no usable ahora (por ejemplo en el agua o en ciertas zonas)
    // y con su color normal cuando sí se puede usar.
    const bool usable = gSaveContext.buttonStatus[target + 1] != BTN_DISABLED;
    const int tint = usable ? 255 : 90;
    dl->AddImage(ItemIconTexture(it->second), ImVec2(mn.x + pad, mn.y + pad),
                 ImVec2(mx.x - pad, mx.y - pad), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(tint, tint, tint, a));

    const int ammo = GetAmmo(item);
    if (ammo >= 0) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d", ammo);
        const float fs = box * 0.36f;
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, buf);
        DrawShadowedText(dl, font, fs, ImVec2(mx.x - ts.x - box * 0.06f, mx.y - ts.y - box * 0.04f),
                         IM_COL32(255, 255, 255, a), buf);
    }

    // Fila de cuadraditos con la pestaña "R" al centro: la posición del objeto equipado entre los del selector.
    const float tab = box * 0.26f;
    {
        int count = 0;
        int index = 0;
        CountSelectable(gSaveContext.equips.cButtonSlots[target], gSaveContext.equips.buttonItems[target + 1], &count,
                        &index);
        const float sq = tab * 0.32f;
        const float step = tab * 0.62f;
        const float cy = mn.y - tab * 0.62f;
        for (int k = -2; k <= 2; k++) {
            if (k == 0 || count < 2) {
                continue;
            }
            const int neighbour = index + k;
            if (neighbour < 0 || neighbour >= count) {
                continue;
            }
            const float cx = mn.x + box * 0.5f + k * step * 1.35f;
            dl->AddRectFilled(ImVec2(cx - sq, cy - sq), ImVec2(cx + sq, cy + sq), IM_COL32(120, 132, 150, a * 3 / 4),
                              sq * 0.25f);
        }
    }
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

// Guía de botones del menú de pausa, abajo a la derecha como en el remake: A seleccionar, Y guardar, B volver.
static void DrawPauseHints(PlayState* play) {
    if (play == nullptr) {
        return;
    }
    // Con la ocarina en las manos no hay nada en pantalla que explique cómo guardarla: solo se muestra "Volver" (B).
    const Player* ocarinaPlayer = GET_PLAYER(play);
    const bool ocarinaOut = play->pauseCtx.state == 0 && ocarinaPlayer != nullptr &&
                            (ocarinaPlayer->stateFlags2 & PLAYER_STATE2_OCARINA_PLAYING);
    if (!ocarinaOut && (play->pauseCtx.state != 6 || play->pauseCtx.unk_1E4 != 0)) {
        return;
    }
    const bool es = CVarGetInteger(CVAR_ENHANCEMENT("QuickItemWheelSpanish"), 0) != 0;
    const bool selectPage = !ocarinaOut && (play->pauseCtx.pageIndex == PAUSE_ITEM || play->pauseCtx.pageIndex == PAUSE_EQUIP);
    struct Hint { const char* key; const char* label; };
    const Hint hints[3] = { { "A", es ? "Seleccionar" : "Select" },
                            { "Y", es ? "Guardar" : "Save" },
                            { "B", es ? "Volver" : "Back" } };
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    const float minSide = std::min(vp->Size.x, vp->Size.y);
    const float r = minSide * 0.026f;
    const float fs = r * 0.95f;
    const int a = 255;
    float x = vp->Pos.x + vp->Size.x * 0.975f;
    const float y = vp->Pos.y + vp->Size.y * 0.935f;
    for (int i = 2; i >= 0; i--) {
        if ((i == 0 && !selectPage) || (i == 1 && ocarinaOut)) {
            continue;
        }
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, hints[i].label);
        const float padX = r * 0.45f;
        const float w = r * 2.2f + ts.x + padX;
        const ImVec2 pillMin(x - w, y - r * 0.62f);
        const ImVec2 pillMax(x, y + r * 0.62f);
        dl->AddRectFilled(pillMin, pillMax, IM_COL32(8, 8, 8, a * 6 / 10), r * 0.62f);
        const ImVec2 c(pillMin.x + r, y);
        dl->AddCircleFilled(c, r * 1.08f, IM_COL32(10, 10, 10, a), 32);
        dl->AddCircleFilled(c, r * 0.90f, IM_COL32(245, 240, 228, a), 32);
        const ImVec2 ks = font->CalcTextSizeA(r * 1.15f, FLT_MAX, 0.0f, hints[i].key);
        dl->AddText(font, r * 1.15f, ImVec2(c.x - ks.x * 0.5f, c.y - ks.y * 0.5f), IM_COL32(20, 20, 20, a),
                    hints[i].key);
        DrawShadowedText(dl, font, fs, ImVec2(c.x + r * 1.4f, y - ts.y * 0.5f), IM_COL32(255, 255, 255, a),
                         hints[i].label);
        x -= w + r * 0.6f;
    }
    if (ocarinaOut) {
        // Aviso de las notas: icono de cruceta y el texto "Notas: Cruceta / Stick der.".
        const char* label = es ? "Notas: Cruceta / Stick der." : "Notes: D-pad / Right stick";
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
        const float padX = r * 0.45f;
        const float w = r * 2.2f + ts.x + padX;
        const ImVec2 pillMin(x - w, y - r * 0.62f);
        const ImVec2 pillMax(x, y + r * 0.62f);
        dl->AddRectFilled(pillMin, pillMax, IM_COL32(8, 8, 8, a * 6 / 10), r * 0.62f);
        const ImVec2 c(pillMin.x + r, y);
        dl->AddCircleFilled(c, r * 1.08f, IM_COL32(10, 10, 10, a), 32);
        dl->AddCircleFilled(c, r * 0.90f, IM_COL32(245, 240, 228, a), 32);
        const float arm = r * 0.22f;
        const float len = r * 0.62f;
        dl->AddRectFilled(ImVec2(c.x - arm, c.y - len), ImVec2(c.x + arm, c.y + len), IM_COL32(20, 20, 20, a));
        dl->AddRectFilled(ImVec2(c.x - len, c.y - arm), ImVec2(c.x + len, c.y + arm), IM_COL32(20, 20, 20, a));
        DrawShadowedText(dl, font, fs, ImVec2(c.x + r * 1.4f, y - ts.y * 0.5f), IM_COL32(255, 255, 255, a), label);
    }
}

// Mira en cruz al centro de la pantalla para el apuntado en tercera persona.
static void DrawAimCrosshair(PlayState* play) {
    if (play == nullptr || !CVarGetInteger(CVAR_ENHANCEMENT("RemakeThirdPersonAim"), 0)) {
        return;
    }
    Camera* cam = play->cameraPtrs[CAM_ID_MAIN];
    Player* player = GET_PLAYER(play);
    if (cam == nullptr || player == nullptr || player->unk_6AD != 2 ||
        !(cam->mode == CAM_MODE_AIM_ADULT || cam->mode == CAM_MODE_AIM_CHILD || cam->mode == CAM_MODE_AIM_BOOMERANG)) {
        return;
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    const float minSide = std::min(vp->Size.x, vp->Size.y);
    const ImVec2 c(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f);
    const float arm = minSide * 0.035f;
    const float gapIn = minSide * 0.008f;
    const float th = std::max(2.0f, minSide * 0.003f);
    const ImU32 white = IM_COL32(255, 255, 255, 235);
    const ImU32 shadow = IM_COL32(0, 0, 0, 160);

    // Cuatro brazos punteados (dos segmentos cada uno).
    const float dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (const auto& d : dirs) {
        for (int k = 0; k < 2; k++) {
            const float a0 = gapIn + k * (arm * 0.55f);
            const float a1 = a0 + arm * 0.35f;
            ImVec2 p0(c.x + d[0] * a0, c.y + d[1] * a0);
            ImVec2 p1(c.x + d[0] * a1, c.y + d[1] * a1);
            dl->AddLine(ImVec2(p0.x + 1, p0.y + 1), ImVec2(p1.x + 1, p1.y + 1), shadow, th + 1.0f);
            dl->AddLine(p0, p1, white, th);
        }
    }
    dl->AddCircleFilled(ImVec2(c.x + 1, c.y + 1), th * 0.9f, shadow);
    dl->AddCircleFilled(c, th * 0.9f, white);

    // Municion junto a la mira (arco y honda).
    int ammo = -1;
    if (player->heldItemAction >= PLAYER_IA_BOW && player->heldItemAction <= PLAYER_IA_BOW_LIGHT) {
        ammo = AMMO(ITEM_BOW);
    } else if (player->heldItemAction == PLAYER_IA_SLINGSHOT) {
        ammo = AMMO(ITEM_SLINGSHOT);
    }
    if (ammo >= 0) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d", ammo);
        const float fs = minSide * 0.04f;
        DrawShadowedText(dl, font, fs, ImVec2(c.x + arm * 1.4f, c.y - fs * 1.1f), white, buf);
    }
}

void Window::Draw() {
    PlayState* play = gPlayState;
    // El HUD propio no se dibuja encima del menú de Ship.
    const bool shipMenuOpen = Ship::Context::GetRawInstance()->GetWindow()->GetGui()->GetMenuOrMenubarVisible();
    if (CVAR_REMAKE_HUD_VALUE && !shipMenuOpen) {
        DrawHudItemSlot(play);
        DrawActionPrompt(play);
        DrawImpulsePrompt(play);
        DrawPauseHints(play);
        DrawDpadCluster(play);
    }
    if (!shipMenuOpen) {
        DrawAimCrosshair(play);
    }
    if (!CVAR_QUICK_WHEEL_VALUE || !CanOpenWheel(play)) {
        sWheelOpen = false;
        return;
    }

    Input* input = &play->state.input[0];
    const bool lHeld = CHECK_BTN_ALL(input->cur.button, BTN_L);
    const int itemTarget = std::clamp(CVAR_QUICK_WHEEL_TARGET_VALUE, 0, 2);
    const float dt = ImGui::GetIO().DeltaTime;

    // L o R abren el selector de objetos.
    if (!sWheelOpen && !sCancelled && lHeld) {
        BuildEntries();
        if (sEntries.empty()) {
            return;
        }
        sWheelOpen = true;
        sSelected = 0;
        sLastStickDir = 0;
        sRepeatTimer = 0.0f;
        const uint8_t equippedSlot = gSaveContext.equips.cButtonSlots[itemTarget];
        for (size_t i = 0; i < sEntries.size(); i++) {
            if (EquippedSlotFor(sEntries[i]) == equippedSlot &&
                ButtonItemFor(sEntries[i].item) == gSaveContext.equips.buttonItems[itemTarget + 1]) {
                sSelected = static_cast<int>(i);
            }
        }
        sScroll = static_cast<float>(sSelected);
    }

    if (!lHeld) {
        sCancelled = false;
    }

    if (!sWheelOpen) {
        return;
    }
    const int target = itemTarget;

    const int count = static_cast<int>(sEntries.size());

    // B cancela sin equipar.
    if (CHECK_BTN_ALL(input->press.button, BTN_B)) {
        sCancelled = true;
        sWheelOpen = false;
        PlayChime(NA_SE_SY_CANCEL);
        return;
    }

    // Soltar L confirma.
    if (!lHeld) {
        if (sSelected >= 0 && sSelected < count) {
            const WheelEntry& entry = sEntries[sSelected];
            if (EquippedSlotFor(entry) != gSaveContext.equips.cButtonSlots[target] ||
                ButtonItemFor(entry.item) != gSaveContext.equips.buttonItems[target + 1]) {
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

        DrawRemakeSlotFrame(dl, mn, mx, half * 2.0f, 255, selected);

        const float pad = half * 0.24f;
        dl->AddImage(ItemIconTexture(itemMapping[sEntries[i].item]), ImVec2(mn.x + pad, mn.y + pad),
                     ImVec2(mx.x - pad, mx.y - pad), ImVec2(0, 0), ImVec2(1, 1),
                     selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 255, 255, 170));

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
        DrawCenteredText(dl, font, minSide * 0.075f, ImVec2(center.x, center.y + box * 0.95f),
                         IM_COL32(255, 255, 255, 255), DisplayName(sEntries[sSelected].item));
    }

    // Ayuda de controles.
    DrawCenteredText(dl, font, minSide * 0.034f, ImVec2(center.x, vp->Pos.y + vp->Size.y * 0.88f),
                     IM_COL32(230, 230, 230, 255), "Stick: Seleccionar     Soltar L o R: Equipar     B: Atras");
}

} // namespace QuickItemWheel

// En el menú de pausa LB / RB cambian de pestaña (izquierda / derecha). Ambos llegan al juego como L, así que se leen
// directo del mando; Z y R (el gatillo izquierdo) se quitan para que no cambien de pestaña por su cuenta.
static bool sPrevLB = false;
static bool sPrevRB = false;

static void UpdatePauseTabButtons(PlayState* play, Input* input) {
    bool lb = false;
    bool rb = false;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i)) {
            continue;
        }
        SDL_GameController* pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (pad != nullptr) {
            lb = lb || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0;
            rb = rb || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0;
        }
    }
    const bool lbPress = lb && !sPrevLB;
    const bool rbPress = rb && !sPrevRB;
    sPrevLB = lb;
    sPrevRB = rb;
    if (play->pauseCtx.state == 0) {
        return;
    }
    input->cur.button &= ~(BTN_L | BTN_Z | BTN_R);
    input->press.button &= ~(BTN_L | BTN_Z | BTN_R);
    // La cruceta mueve el cursor como el stick. La cruz derecha llega como C-Arriba (es Navi fuera del menú) y el
    // menú de pausa espera D-Derecha, así que se traduce aquí. Se hace antes de dejar pasar L/R.
    if (CVarGetInteger(CVAR_SETTING("DPadOnPause"), 0) == 0) {
        CVarSetInteger(CVAR_SETTING("DPadOnPause"), 1);
    }
    if (input->cur.button & BTN_CUP) {
        input->cur.button |= BTN_DRIGHT;
    }
    if (input->press.button & BTN_CUP) {
        input->press.button |= BTN_DRIGHT;
    }
    input->cur.button &= ~BTN_CUP;
    input->press.button &= ~BTN_CUP;
    if (lbPress) {
        input->cur.button |= BTN_Z;
        input->press.button |= BTN_Z;
    }
    if (rbPress) {
        input->cur.button |= BTN_R;
        input->press.button |= BTN_R;
    }
}

static bool sPrevR3 = false;
static bool sTargetLatched = false;

// Menos/Back abre el mapa y R3 centra la cámara detrás de Link (como el remake). La cámara se centra con el mismo
// gesto del juego que al fijar objetivo sin enemigo (Z), mientras R3 está apretado.
static void UpdateMapAndCameraButtons(PlayState* play, Input* input) {
    bool r3 = false;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i)) {
            continue;
        }
        SDL_GameController* pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (pad != nullptr) {
            r3 = r3 || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK) != 0;
        }
    }
    const bool r3Press = r3 && !sPrevR3;
    sPrevR3 = r3;
    // Modo "Dark Souls": R3 deja el objetivo fijado (un toque fija, otro suelta) en vez de mantenerse.
    const bool latchMode = CVarGetInteger(CVAR_ENHANCEMENT("RemakeTargetMode"), 0) == 1;
    if (play->pauseCtx.state != 0 || sWheelOpen || play->msgCtx.msgMode != 0) {
        sTargetLatched = false;
        return;
    }
    if (latchMode) {
        if (r3Press) {
            sTargetLatched = !sTargetLatched;
        }
        if (sTargetLatched) {
            input->cur.button |= BTN_Z;
            if (r3Press) {
                input->press.button |= BTN_Z;
            }
        }
        return;
    }
    sTargetLatched = false;
    if (r3) {
        input->cur.button |= BTN_Z;
        if (r3Press) {
            input->press.button |= BTN_Z;
        }
    }
}

static bool sPrevImpulse = false;

// Impulso del remake: la X de Nintendo (Y de Xbox) no tiene función en el juego, así que se lee directo del mando.
// Al nadar da una racha de velocidad; al trepar escaleras o enredaderas acelera mientras se mantiene.
static void UpdateImpulse(PlayState* play) {
    bool y = false;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i)) {
            continue;
        }
        SDL_GameController* pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (pad != nullptr) {
            y = y || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_Y) != 0;
        }
    }
    const bool press = y && !sPrevImpulse;
    sPrevImpulse = y;
    gPlayerImpulseKick = 0;
    gPlayerImpulseHeld = 0;
    Player* p = GET_PLAYER(play);
    if (!CVarGetInteger(CVAR_ENHANCEMENT("RemakeImpulse"), 0) || p == nullptr || play->pauseCtx.state != 0 ||
        play->msgCtx.msgMode != 0 || sWheelOpen) {
        gPlayerImpulseTimer = 0;
        return;
    }
    const bool swimming = (p->stateFlags1 & PLAYER_STATE1_IN_WATER) != 0;
    const bool climbing = (p->stateFlags1 & PLAYER_STATE1_CLIMBING_LADDER) != 0;
    if (!swimming && !climbing) {
        gPlayerImpulseTimer = 0;
    } else {
        // Sprint: se mantiene el botón; mientras está apretado la velocidad sube, al soltarlo vuelve a la normal.
        gPlayerImpulseTimer = y ? 20 : 0;
    }
    (void)press;
}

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
        if (CVAR_REMAKE_HUD_VALUE) {
            EnsureRemakeHudHidden();
        }
        // Apuntando (honda, arco, bumerán...) el juego sale del apuntado con A, B o R. Aquí solo debe cancelar la B
        // del remake (A de Xbox, que llega como D-Derecha): se quitan A y B de Xbox y se da B al juego solo con esa.
        // Como en el remake, al cancelar el apuntado el gatillo de objeto se ignora hasta que se suelta; si no, el juego
        // volvería a apuntar enseguida porque sigue pulsado.
        static u16 sIgnoredItemButtons = 0;
        const u16 itemButtonsHeld = input->cur.button & (BTN_CLEFT | BTN_CDOWN | BTN_CRIGHT);
        // El gatillo analógico puede rebotar cerca del umbral: la máscara solo se da por terminada tras varios cuadros
        // seguidos con el botón realmente suelto.
        static u8 sReleasedFrames = 0;
        if ((sIgnoredItemButtons & itemButtonsHeld) == 0) {
            if (++sReleasedFrames >= 4) {
                sIgnoredItemButtons = 0;
            }
        } else {
            sReleasedFrames = 0;
        }
        u16 newlyIgnored = 0;
        gPlayerPutAwayRequest = 0;
        if (!sWheelOpen) {
            Player* player = GET_PLAYER(play);
            if (player != nullptr && (player->stateFlags1 & PLAYER_STATE1_FIRST_PERSON)) {
                const bool cancel = CHECK_BTN_ALL(input->press.button, BTN_DRIGHT);
                if (cancel) {
                    newlyIgnored = itemButtonsHeld;
                }
                input->cur.button &= ~(BTN_A | BTN_B);
                input->press.button &= ~(BTN_A | BTN_B);
                // Se cancela con la A del juego: con la B el juego daba un espadazo al salir del apuntado.
                if (cancel) {
                    input->cur.button |= BTN_A;
                    input->press.button |= BTN_A;
                    // A caballo la A del juego es el acelerón y no siempre llega a la salida del apuntado: se sale
                    // igual que lo hace el juego (mismos dos cambios que su rama de cancelar con A).
                    if (player->stateFlags1 & PLAYER_STATE1_ON_HORSE) {
                        player->unk_6AD = 0;
                        player->stateFlags1 &= ~PLAYER_STATE1_FIRST_PERSON;
                    }
                }
            } else {
                // Guardar el arma: el remake lo hace con la B (la A de Xbox), también caminando.
                gPlayerPutAwayRequest = CHECK_BTN_ALL(input->press.button, BTN_DRIGHT) ? 1 : 0;
            }
        }
        // También en el mismo cuadro del cancelar, para que el juego no vea el gatillo apretado junto con A.
        sIgnoredItemButtons |= newlyIgnored;
        if (newlyIgnored != 0) {
            sReleasedFrames = 0;
        }
        input->cur.button &= ~sIgnoredItemButtons;
        input->press.button &= ~sIgnoredItemButtons;
        if (CVarGetInteger(CVAR_SETTING("DpadInText"), 0) == 0) {
            CVarSetInteger(CVAR_SETTING("DpadInText"), 1);
        }
        // Fuera del juego normal (menús, cuadros de texto, ocarina) la B del remake (A de Xbox) es "atrás": llega como
        // D-Derecha y se traduce a la B del juego; sin esto la ocarina no se podía guardar.
        {
            Player* backPlayer = GET_PLAYER(play);
            const bool backContext =
                play->pauseCtx.state != 0 || play->msgCtx.msgMode != 0 ||
                (backPlayer != nullptr && (backPlayer->stateFlags2 & PLAYER_STATE2_OCARINA_PLAYING));
            if (backContext) {
                // En el menú de pausa normal la B de Nintendo cierra el menú (como Start) y la Y (la B del juego)
                // abre el guardado; en el resto de contextos es "atrás" y llega como la B del juego.
                const bool pauseMain = play->pauseCtx.state == 6 && play->pauseCtx.unk_1E4 == 0;
                // En las preguntas de dos o tres opciones (teletransportarse, guardar...) el juego confirma con la B;
                // aquí la B del remake cancela: se elige la última opción ("No") y se confirma con la A.
                const bool choiceBox = play->pauseCtx.state == 0 && play->msgCtx.msgMode == MSGMODE_TEXT_DONE &&
                                       (play->msgCtx.textboxEndType == TEXTBOX_ENDTYPE_2_CHOICE ||
                                        play->msgCtx.textboxEndType == TEXTBOX_ENDTYPE_3_CHOICE);
                const u16 backBtn = pauseMain ? BTN_START : (choiceBox ? BTN_A : BTN_B);
                if (choiceBox && (input->press.button & BTN_DRIGHT)) {
                    play->msgCtx.choiceIndex = play->msgCtx.textboxEndType == TEXTBOX_ENDTYPE_2_CHOICE ? 1 : 2;
                }
                if (input->cur.button & BTN_DRIGHT) {
                    input->cur.button |= backBtn;
                }
                if (input->press.button & BTN_DRIGHT) {
                    input->press.button |= backBtn;
                }
            }
        }
        input->cur.button &= ~BTN_DRIGHT;
        input->press.button &= ~BTN_DRIGHT;
        // A caballo el juego pone el arco (u otro objeto) en el botón B de forma temporal. Como en el remake, el gatillo
        // de objeto (RT) lo usa: se traduce a B mientras ese objeto temporal esté en el botón B.
        if (!sWheelOpen && play->pauseCtx.state == 0) {
            Player* rider = GET_PLAYER(play);
            const uint8_t bItem = gSaveContext.equips.buttonItems[0];
            if (rider != nullptr && (rider->stateFlags1 & PLAYER_STATE1_ON_HORSE) &&
                (bItem == ITEM_BOW || bItem == ITEM_SLINGSHOT || bItem == ITEM_BOMBCHU)) {
                if (input->cur.button & BTN_CDOWN) {
                    input->cur.button |= BTN_B;
                }
                if (input->press.button & BTN_CDOWN) {
                    input->press.button |= BTN_B;
                }
                input->cur.button &= ~BTN_CDOWN;
                input->press.button &= ~BTN_CDOWN;
            }
        }
        // LT fija el blanco y levanta el escudo a la vez, y con el escudo arriba el juego no deja atacar ni usar objetos.
        // Como en el remake (apuntado mantenido), al atacar o usar un objeto con LT apretado el escudo se baja mientras
        // se aprieta ese botón (y unos cuadros más) y se deja pasar la acción; el blanco sigue fijado.
        {
            static int sShieldDropFrames = 0;
            gPlayerAttackWhileTargeting = 0;
            Player* attacker = GET_PLAYER(play);
            const bool normalPlay = !sWheelOpen && play->pauseCtx.state == 0 && play->msgCtx.msgMode == 0 &&
                                    attacker != nullptr &&
                                    !(attacker->stateFlags1 & (PLAYER_STATE1_FIRST_PERSON | PLAYER_STATE1_ON_HORSE));
            // Con el escudo (LT) o el objetivo fijado (R3) apretados, atacar o usar un objeto suelta el escudo un momento.
            const bool zHeld = (input->cur.button & (BTN_Z | BTN_R)) != 0;
            const u16 actionButtons = BTN_B | BTN_CLEFT | BTN_CRIGHT | BTN_CDOWN | BTN_DUP | BTN_DLEFT | BTN_DDOWN;
            if (normalPlay && zHeld) {
                if (input->press.button & actionButtons) {
                    gPlayerAttackWhileTargeting = 1;
                }
                if (input->cur.button & actionButtons) {
                    sShieldDropFrames = 12;
                }
                if (sShieldDropFrames > 0) {
                    sShieldDropFrames--;
                    input->cur.button &= ~BTN_R;
                    input->press.button &= ~BTN_R;
                }
            } else {
                sShieldDropFrames = 0;
            }
        }
        UpdatePauseTabButtons(play, input);
        UpdateMapAndCameraButtons(play, input);
        UpdateImpulse(play);
        // Cruceta del remake: se asigna sola y la cruz abajo alterna las botas de hierro.
        if (gSaveContext.gameMode == 0 && CVarGetInteger(CVAR_ENHANCEMENT("DpadEquips"), 0) != 0) {
            AutoAssignDpad();
            if (!sWheelOpen && CHECK_BTN_ALL(input->press.button, BTN_DDOWN)) {
                ToggleDpadBoots(play);
            }
        }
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
