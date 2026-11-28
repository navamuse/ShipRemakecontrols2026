#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.h"
#include <imgui.h>

extern "C" {
#include "variables.h"
#include "functions.h"
}

namespace {

void DrawQuickCarousel() {
    if (gPlayState == nullptr) {
        return;
    }

    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.85f),
                           ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin("##QuickItemCarousel", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoBackground);

    bool hasItems = false;
    for (int slot = 0; slot < 24; slot++) {
        uint8_t itemId = gSaveContext.inventory.items[slot];
        if (itemId != ITEM_NONE) {
            if (hasItems) {
                ImGui::SameLine();
            }
            ImGui::Button(("Item " + std::to_string(itemId)).c_str(), ImVec2(48, 48));
            hasItems = true;
        }
    }

    ImGui::End();
}

void RegisterQuickCarousel() {
    COND_VB_SHOULD(VB_PLAY_DRAW, true, {
        DrawQuickCarousel();
    });
}

} // namespace

static RegisterShipInitFunc initFunc(RegisterQuickCarousel, { "RegisterQuickCarousel" });
