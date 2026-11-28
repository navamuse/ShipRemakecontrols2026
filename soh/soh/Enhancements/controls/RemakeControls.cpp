#include "RemakeControls.h"

#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <libultraship/bridge/consolevariablebridge.h>
#include <libultraship/libultra/controller.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/mapping/ControllerDefaultMappings.h>

#include "soh/cvar_prefixes.h"

// Esquema del remake traducido a botones del N64, para un mando con disposición Xbox:
//
//   Remake (Switch)          Botón físico (Xbox)      Botón N64
//   Y  atacar                X  (izquierda)           B
//   A  acciones / rodar      B  (derecha)             A
//   B  guardar objeto        A  (abajo)               (reservado, sin función)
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
    auto defaults = deck->GetControllerDefaultMappings();
    auto controller = deck->GetControllerByPort(0);
    if (defaults == nullptr || controller == nullptr) {
        return;
    }

    defaults->SetDefaultSDLButtonToButtonMappings({
        { BTN_A, { SDL_CONTROLLER_BUTTON_B } },
        { BTN_B, { SDL_CONTROLLER_BUTTON_X } },
        { BTN_L, { SDL_CONTROLLER_BUTTON_LEFTSHOULDER } },
        { BTN_R, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER } },
        { BTN_START, { SDL_CONTROLLER_BUTTON_START } },
        { BTN_DUP, { SDL_CONTROLLER_BUTTON_DPAD_UP } },
        { BTN_DDOWN, { SDL_CONTROLLER_BUTTON_DPAD_DOWN } },
        { BTN_DLEFT, { SDL_CONTROLLER_BUTTON_DPAD_LEFT } },
        { BTN_CUP, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT } },
    });

    defaults->SetDefaultSDLAxisDirectionToButtonMappings({
        { BTN_Z, { { SDL_CONTROLLER_AXIS_TRIGGERLEFT, 1 } } },
        { BTN_CDOWN, { { SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1 } } },
    });

    // Solo se reemplazan los botones del mando; el teclado queda como estaba.
    controller->ClearAllMappingsForDeviceType(Ship::PhysicalDeviceType::SDLGamepad);
    controller->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);

    // El stick derecho pasa a mover la cámara y el selector rápido queda activo.
    CVarSetInteger(CVAR_SETTING("FreeLook.Enabled"), 1);
    CVarSetInteger(CVAR_ENHANCEMENT("QuickItemWheel"), 1);
    CVarSave();
}
