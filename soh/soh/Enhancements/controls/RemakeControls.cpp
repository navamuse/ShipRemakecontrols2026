#include "RemakeControls.h"

#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <libultraship/bridge/consolevariablebridge.h>
#include <libultraship/libultra/controller.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/Controller.h>
#include <ship/controller/controldevice/controller/ControllerButton.h>
#include <ship/controller/controldevice/controller/ControllerRumble.h>
#include <ship/controller/controldevice/controller/ControllerStick.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLAxisDirectionToButtonMapping.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLButtonToButtonMapping.h>

#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/Enhancements/cosmetics/cosmeticsTypes.h"
#include "soh/cvar_prefixes.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
extern PlayState* gPlayState;
}

// Esquema del remake traducido a botones del N64, para un mando con disposición Xbox:
//
//   Remake (Switch)          Botón físico (Xbox)      Botón N64
//   Y  atacar                X  (izquierda)           B
//   A  acciones / rodar      B  (derecha)             A
//   B  atrás / guardar       A  (abajo)               "Atrás" en menús y diálogos (D-Derecha virtual -> B)
//   X  saltar                Y  (arriba)              (reservado, desactivado)
//   ZL fijar objetivo        LT                       Z
//   ZR usar objeto           RT                       C-Abajo (el único objeto equipado)
//   L  elegir objeto         LB                       L  (abre el selector rápido)
//   R  elegir objeto         RB                       R  (escudo; el selector solo usa L)
//   +  menú                  Start                    Start
//   -  mapa                  Back                     (reservado)
//   Cruceta arriba           accesorio                D-Arriba
//   Cruceta izquierda        ocarina                  D-Izquierda
//   Cruceta derecha          hablar con Navi          C-Arriba
//   Stick derecho            cámara                   (cámara libre, ya no son botones C)
void ApplyRemakeControlPreset() {
    auto deck = Ship::Context::GetRawInstance()->GetControlDeck();
    auto controller = deck->GetControllerByPort(0);
    if (controller == nullptr) {
        return;
    }

    // Solo se reemplazan los botones del mando; el teclado queda como estaba.
    controller->ClearAllMappingsForDeviceType(Ship::PhysicalDeviceType::SDLGamepad);

    auto addButton = [&](CONTROLLERBUTTONS_T bitmask, int32_t sdlButton) {
        auto button = controller->GetButton(bitmask);
        if (button == nullptr) {
            return;
        }
        auto mapping = std::make_shared<Ship::SDLButtonToButtonMapping>(0, bitmask, sdlButton);
        button->AddButtonMapping(mapping);
        mapping->SaveToConfig();
        button->SaveButtonMappingIdsToConfig();
    };
    auto addTrigger = [&](CONTROLLERBUTTONS_T bitmask, int32_t sdlAxis) {
        auto button = controller->GetButton(bitmask);
        if (button == nullptr) {
            return;
        }
        auto mapping = std::make_shared<Ship::SDLAxisDirectionToButtonMapping>(0, bitmask, sdlAxis, 1);
        button->AddButtonMapping(mapping);
        mapping->SaveToConfig();
        button->SaveButtonMappingIdsToConfig();
    };

    addButton(BTN_A, SDL_CONTROLLER_BUTTON_B);
    // Botón de abajo = "atrás" del remake. Usa el botón N64 D-Derecha como botón virtual, que RemakeBackButton
    // convierte en B dentro de los menús y diálogos.
    addButton(BTN_DRIGHT, SDL_CONTROLLER_BUTTON_A);
    addButton(BTN_B, SDL_CONTROLLER_BUTTON_X);
    addButton(BTN_L, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    addButton(BTN_R, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    addButton(BTN_START, SDL_CONTROLLER_BUTTON_START);
    addButton(BTN_DUP, SDL_CONTROLLER_BUTTON_DPAD_UP);
    addButton(BTN_DDOWN, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    addButton(BTN_DLEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    addButton(BTN_CUP, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    addTrigger(BTN_Z, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
    addTrigger(BTN_CDOWN, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);

    // Los sticks y la vibración vuelven a sus asignaciones de fábrica.
    controller->GetLeftStick()->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
    controller->GetRightStick()->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
    controller->GetRumble()->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);

    // El stick derecho pasa a mover la cámara y el selector rápido queda activo.
    CVarSetInteger(CVAR_SETTING("FreeLook.Enabled"), 1);
    CVarSetInteger(CVAR_ENHANCEMENT("QuickItemWheel"), 1);
    CVarSetInteger(CVAR_ENHANCEMENT("RemakeBackButton"), 1);

    // Sin botones amarillos: solo queda visible el botón del objeto equipado (C-Abajo).
    CVarSetInteger(CVAR_COSMETIC("HUD.CLeftButton.PosType"), HIDDEN);
    CVarSetInteger(CVAR_COSMETIC("HUD.CRightButton.PosType"), HIDDEN);
    CVarSave();
}

// Botón de atrás del remake: en menús y diálogos el botón de abajo del mando actúa como B.
static void RegisterRemakeBackButton() {
    COND_HOOK(OnGameStateMainStart, CVarGetInteger(CVAR_ENHANCEMENT("RemakeBackButton"), 0), []() {
        PlayState* play = gPlayState;
        if (play == nullptr) {
            return;
        }
        if (play->pauseCtx.state == 0 && play->msgCtx.msgMode == 0) {
            return;
        }
        Input* input = &play->state.input[0];
        if (input->cur.button & BTN_DRIGHT) {
            input->cur.button |= BTN_B;
        }
        if (input->press.button & BTN_DRIGHT) {
            input->press.button |= BTN_B;
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterRemakeBackButton, { CVAR_ENHANCEMENT("RemakeBackButton") });
