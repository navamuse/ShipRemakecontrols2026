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

#include "soh/cvar_prefixes.h"
#include "soh/ShipInit.hpp"
#include "soh/Enhancements/cosmetics/cosmeticsTypes.h"

// Esquema del remake traducido a botones del N64, para un mando con disposición Xbox:
//
//   Remake (Switch)          Botón físico (Xbox)      Botón N64
//   Y  atacar                X  (izquierda)           B
//   A  acciones / rodar      B  (derecha)             A
//   B  guardar objeto        A  (abajo)               D-Derecha interno (cancela el apuntado)
//   X  saltar                Y  (arriba)              (reservado, desactivado)
//   ZL fijar objetivo        LT                       Z + R (fija el objetivo y levanta el escudo)
//   ZR usar objeto           RT                       C-Abajo (el único objeto equipado)
//   L  elegir objeto         LB                       L  (abre el selector rápido)
//   R  elegir objeto         RB                       L  (abre el selector rápido, igual que LB)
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
    addButton(BTN_B, SDL_CONTROLLER_BUTTON_X);
    addButton(BTN_L, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    addButton(BTN_START, SDL_CONTROLLER_BUTTON_START);
    addButton(BTN_DUP, SDL_CONTROLLER_BUTTON_DPAD_UP);
    addButton(BTN_DDOWN, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    addButton(BTN_DLEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    addButton(BTN_CUP, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    // B del remake (A de Xbox): sin función propia; el selector la usa para cancelar el apuntado.
    addButton(BTN_DRIGHT, SDL_CONTROLLER_BUTTON_A);
    // Objetivo y escudo según el modo:
    //   0 remake:      LT hace Z+R (fija objetivo y levanta el escudo); R3 también fija objetivo (lo inyecta el mod al leer R3); RB abre el selector.
    //   1 Dark Souls:  LT solo levanta el escudo (R); R3 deja el objetivo fijado con un toque (lo inyecta el mod); RB abre el selector.
    //   2 clásico:     LT solo fija objetivo (Z); RB levanta el escudo (R); LB abre el selector; R3 centra la cámara (el mismo gesto que Z sin enemigo).
    const int32_t targetMode = CVarGetInteger(CVAR_ENHANCEMENT("RemakeTargetMode"), 0);
    if (targetMode == 2) {
        addTrigger(BTN_Z, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        addButton(BTN_R, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    } else {
        addButton(BTN_L, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        addTrigger(BTN_R, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        if (targetMode == 0) {
            addTrigger(BTN_Z, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        }
    }
    addTrigger(BTN_CDOWN, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);

    // Los sticks y la vibración vuelven a sus asignaciones de fábrica.
    controller->GetLeftStick()->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
    controller->GetRightStick()->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
    controller->GetRumble()->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);

    // El stick derecho pasa a mover la cámara y el selector rápido queda activo.
    CVarSetInteger(CVAR_SETTING("FreeLook.Enabled"), 1);
    // Apuntar con el stick derecho, moverse mientras se apunta, ejes sin invertir y cámara al 130 %.
    CVarSetInteger(CVAR_SETTING("Controls.RightStickAim"), 1);
    CVarSetInteger(CVAR_SETTING("MoveInFirstPerson"), 1);
    // Al tocar la ocarina, el stick derecho da las notas (arriba, izquierda, derecha, abajo).
    CVarSetInteger(CVAR_SETTING("CustomOcarina.RightStick"), 1);
    CVarSetInteger(CVAR_SETTING("Controls.InvertAimingXAxis"), 0);
    CVarSetInteger(CVAR_SETTING("Controls.InvertAimingYAxis"), 0);
    CVarSetInteger(CVAR_SETTING("Controls.InvertShieldAimingXAxis"), 0);
    CVarSetInteger(CVAR_SETTING("Controls.InvertShieldAimingYAxis"), 0);
    CVarSetInteger(CVAR_SETTING("Controls.InvertZAimingYAxis"), 0);
    CVarSetInteger(CVAR_SETTING("FreeLook.InvertXAxis"), 0);
    CVarSetInteger(CVAR_SETTING("FreeLook.InvertYAxis"), 0);
    CVarSetFloat(CVAR_SETTING("FreeLook.CameraSensitivity.X"), 1.3f);
    CVarSetFloat(CVAR_SETTING("FreeLook.CameraSensitivity.Y"), 1.3f);
    CVarSetInteger(CVAR_ENHANCEMENT("QuickItemWheel"), 1);
    // Carrera tras la voltereta, como en el remake.
    CVarSetInteger(CVAR_ENHANCEMENT("RollSprint"), 1);
    // Impulso al nadar y al trepar con la X de Nintendo (Y de Xbox).
    CVarSetInteger(CVAR_ENHANCEMENT("RemakeImpulse"), 1);

    // HUD del remake: se ocultan los botones C amarillos y el objeto equipado se dibuja en un recuadro propio.
    CVarSetInteger(CVAR_ENHANCEMENT("RemakeHud"), 1);
    CVarSetInteger(CVAR_ENHANCEMENT("RemakeMinimapAlwaysOn"), 1);
    CVarSetInteger(CVAR_ENHANCEMENT("QuickItemWheelSpanish"), 1);
    // La cruceta se asigna sola (accesorio arriba, ocarina a la izquierda) con la asignación nativa de la cruceta; su
    // HUD lo dibuja el mod, así que el de fábrica se oculta.
    CVarSetInteger(CVAR_ENHANCEMENT("DpadEquips"), 1);
    CVarSetInteger(CVAR_COSMETIC("HUD.Dpad.PosType"), HIDDEN);
    CVarSetInteger(CVAR_COSMETIC("HUD.CLeftButton.PosType"), HIDDEN);
    CVarSetInteger(CVAR_COSMETIC("HUD.CDownButton.PosType"), HIDDEN);
    CVarSetInteger(CVAR_COSMETIC("HUD.CRightButton.PosType"), HIDDEN);
    // C-Arriba es el aviso de Navi, y A/B son los botones verde y azul: el remake no muestra ninguno.
    CVarSetInteger(CVAR_COSMETIC("HUD.CUpButton.PosType"), HIDDEN);
    CVarSetInteger(CVAR_COSMETIC("HUD.AButton.PosType"), HIDDEN);
    CVarSetInteger(CVAR_COSMETIC("HUD.BButton.PosType"), HIDDEN);
    CVarSetInteger(CVAR_COSMETIC("HUD.StartButton.PosType"), HIDDEN);
    CVarSave();

    // Estos ajustes registran sus enlaces al iniciar; se vuelven a registrar para que funcionen sin reiniciar.
    ShipInit::Init(CVAR_SETTING("MoveInFirstPerson"));
    ShipInit::Init(CVAR_ENHANCEMENT("QuickItemWheel"));
}

// Deshace el esquema del remake: botones del mando de fábrica y ajustes de controles/HUD de vuelta a su valor original.
void RevertRemakeControlPreset() {
    auto deck = Ship::Context::GetRawInstance()->GetControlDeck();
    auto controller = deck->GetControllerByPort(0);
    if (controller != nullptr) {
        // Solo el mando; el teclado queda como estaba.
        controller->ClearAllMappingsForDeviceType(Ship::PhysicalDeviceType::SDLGamepad);
        controller->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
    }

    static const char* const cvars[] = {
        CVAR_SETTING("FreeLook.Enabled"),
        CVAR_SETTING("Controls.RightStickAim"),
        CVAR_SETTING("MoveInFirstPerson"),
        CVAR_SETTING("CustomOcarina.RightStick"),
        CVAR_SETTING("Controls.InvertAimingXAxis"),
        CVAR_SETTING("Controls.InvertAimingYAxis"),
        CVAR_SETTING("Controls.InvertShieldAimingXAxis"),
        CVAR_SETTING("Controls.InvertShieldAimingYAxis"),
        CVAR_SETTING("Controls.InvertZAimingYAxis"),
        CVAR_SETTING("FreeLook.InvertXAxis"),
        CVAR_SETTING("FreeLook.InvertYAxis"),
        CVAR_SETTING("FreeLook.CameraSensitivity.X"),
        CVAR_SETTING("FreeLook.CameraSensitivity.Y"),
        CVAR_ENHANCEMENT("QuickItemWheel"),
        CVAR_ENHANCEMENT("RollSprint"),
        CVAR_ENHANCEMENT("RemakeImpulse"),
        CVAR_ENHANCEMENT("RemakeHud"),
        CVAR_ENHANCEMENT("RemakeMinimapAlwaysOn"),
        CVAR_ENHANCEMENT("QuickItemWheelSpanish"),
        CVAR_ENHANCEMENT("DpadEquips"),
        CVAR_COSMETIC("HUD.Dpad.PosType"),
        CVAR_COSMETIC("HUD.CLeftButton.PosType"),
        CVAR_COSMETIC("HUD.CDownButton.PosType"),
        CVAR_COSMETIC("HUD.CRightButton.PosType"),
        CVAR_COSMETIC("HUD.CUpButton.PosType"),
        CVAR_COSMETIC("HUD.AButton.PosType"),
        CVAR_COSMETIC("HUD.BButton.PosType"),
        CVAR_COSMETIC("HUD.StartButton.PosType"),
    };
    for (const char* name : cvars) {
        CVarClear(name);
    }
    CVarSave();

    ShipInit::Init(CVAR_SETTING("MoveInFirstPerson"));
    ShipInit::Init(CVAR_ENHANCEMENT("QuickItemWheel"));
}
