#pragma once

#ifdef __cplusplus

#include <ship/window/gui/GuiWindow.h>

// Rueda de selección rápida de objetos al estilo del remake de 2026.
// Mantener el botón L abre la rueda, el stick elige y al soltar se equipa el objeto.
namespace QuickItemWheel {

class Window final : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override {};
    void DrawElement() override {};
    void Draw() override;
    void UpdateElement() override {};
};

} // namespace QuickItemWheel

#endif // __cplusplus
