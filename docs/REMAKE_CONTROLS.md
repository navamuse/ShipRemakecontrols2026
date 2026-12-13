# Remake Controls for Ship of Harkinian

Español más abajo / Spanish version below.

A quality-of-life mod that brings the modern control scheme and HUD of the 2026 *Ocarina of Time* remake to Ship of
Harkinian. **It does not change the gameplay**: everything is optional, off by default, and can be undone with one
button.

> This is a source-level mod built on top of [Ship of Harkinian](https://github.com/HarbourMasters/Shipwright).
> It is not affiliated with Nintendo or the Ship of Harkinian team. You need your own legally obtained Ocarina of Time
> ROM. No ROM, texture or other asset from the remake is included: every icon and frame is drawn from scratch.

## How to turn it on

1. Open the menu (`Esc`) and go to **Enhancements → Items**.
2. Tick **Quick Item Select (Remake Style)**.
3. Press **Apply Remake Controls**. This replaces the *gamepad* bindings (keyboard bindings are not touched) and
   turns on the remake camera, HUD and sprint options.
4. Optional: pick a **Target / Shield Mode** and the **Remake Text Language**.

If you change your mind, press **Revert to Default Controls**. It restores the default gamepad bindings and turns the
remake settings off.

## Controls (Xbox layout)

The mapping follows the physical position of the buttons on a Nintendo controller.

| Button | Action |
| --- | --- |
| B (Xbox) | A of the remake: context action, talk, open, climb... |
| A (Xbox) | B of the remake: back / cancel, put the weapon away, leave aiming |
| X (Xbox) | Attack (you can attack while holding LT) |
| Y (Xbox) | Sprint: hold while swimming or climbing for +30 % speed |
| RT | Use the equipped item (ZR) |
| LB / RB | Quick item select (hold, move the stick, release to equip) |
| LT | Target and raise the shield (see *Target / Shield Mode*) |
| Right stick | Free camera, and aiming with the bow, slingshot or boomerang |
| R3 | Center the camera behind Link / lock on (see *Target / Shield Mode*) |
| D-pad up | Accessory: Lens of Truth or the chosen mask (toggle) |
| D-pad down | Boots: Iron or Hover (adults only, toggle) |
| D-pad left | Ocarina |
| D-pad right | Talk to Navi |

On the ocarina, play the notes with the **D-pad** or the **right stick**, and put it away with the remake B.

### Target / Shield Mode

- **Remake**: LT targets and raises the shield; R3 also targets and centers the camera.
- **Dark Souls**: LT only raises the shield; R3 toggles the lock-on (one press locks, the next one releases).
- **Classic**: LT only targets; RB raises the shield; LB opens the quick item select; R3 centers the camera.

Changing the mode re-applies the gamepad bindings by itself.

## What else it adds

- A HUD in the style of the remake: the equipped item with its `ZR` tag, a D-pad shortcut cluster, an always-on
  minimap and a context prompt for the A action. The yellow C buttons and the A/B buttons are hidden.
- A diving counter inside the A prompt and a `Sprint` prompt while swimming or climbing.
- **Sprint After Roll**: keep holding the remake A (Xbox B) after a roll to run faster.
- Pause menu: L/R change tabs, a button guide at the bottom right, small badges that show which items go on ZR or on
  the D-pad, a gold frame on the items assigned to the D-pad and a padlock on the ocarina (its slot is fixed).
- **Remake Text Language**: English by default; Español changes the texts added by the mod (item names, action
  prompts and hints). The game's own text is not affected.

## What's new in v0.2: Third-Person Aiming (experimental)

Off by default. Turn it on in **Enhancements → Items → Third-Person Aiming (Experimental)** (open the menu with Esc).

- Works with the bow, slingshot, boomerang, hookshot and longshot: the camera sits over Link's shoulder and shows him
  almost whole, like the remake, instead of the first-person view.
- Arrows and seeds fly through the crosshair. The hookshot and longshot keep their own reticle.
- Link walks while aiming with the game's run, side-step and back-step animations, plus extra torso, hip, head and cap
  movement.
- Sliders (Enhancements → Items): **Aiming Crosshair Color** and **Size**, **Aiming Camera Distance / Side / Height**,
  **Aiming Torso Movement** (0 keeps Link stiff) and **Aiming Weapon Tilt** (how much the weapon tilts up and down).
- **Sprint** (swimming, climbing and the run after a roll) is a little faster: +40% instead of +30%.
- Z-targeting while aiming keeps the original third-person targeting camera.
- Known limits: the leg animations come from the 1998 game, so they are only an approximation of the remake's.
  The remake's own crosshair style (small white cross with the ammo count) is not added yet.

## Full list of changes

**Controls**
- One-button preset (**Apply Remake Controls**) and one-button undo (**Revert to Default Controls**).
- Gamepad mapped by the physical position of the Nintendo buttons (Xbox B = remake A, Xbox A = remake B).
- Three Target / Shield modes: Remake, Dark Souls (R3 lock-on toggle) and Classic.
- RT uses the equipped item, also on horseback (bow, aiming and putting the weapon away work with RT).
- LB / RB quick item select, usable with the left or right stick; the camera does not move while it is open.
- Right stick aiming (bow, slingshot, boomerang) while still being able to move; camera and aiming not inverted,
  camera sensitivity 130 %.
- R3 centers the camera behind Link.
- Remake B (Xbox A) goes back in menus, text boxes and confirmation questions, leaves aiming, puts the weapon away
  (also while walking) and exits the ocarina.
- D-pad shortcuts assigned automatically: up = Lens of Truth / mask, down = Iron / Hover boots (adults only,
  toggles), left = ocarina, right = Navi. The D-pad also moves the cursor in menus.
- Ocarina: play the notes with the D-pad or the right stick.
- Sprint (Y on Xbox, hold) while swimming and climbing, +30 % speed; Sprint After Roll also +30 %.
- Attack with X while holding LT.

**HUD**
- Remake-style layout: hearts and magic bar on the left, a separate D-pad shortcut cluster (accessory, ocarina,
  Navi, boots), the equipped item with its `ZR` tag on the right and an always-visible minimap.
- Yellow C buttons and the A/B buttons hidden; a context prompt for the A action that only appears when there is
  something to interact with (including "Climb", but not "Attack" while walking).
- While swimming: a `Sprint (Hold)` prompt, and the dive counter inside the A button.
- Items that cannot be used are shown dimmed; the HUD is not drawn over the Ship menu.
- Quick item select styled like the `ZR` box; on horseback it only offers the bow, like the original game.

**Pause menu**
- L / R change tabs; a button guide at the bottom right (Select, Put away, Back); the red Start button is hidden.
- Only the equipped item is highlighted in the Items tab.
- Small minimalist badges showing which items go on ZR; a gold frame on the items assigned to the D-pad and a
  padlock on the ocarina (its button is fixed).
- The D-pad no longer equips items by hand (they are assigned automatically).

**Ocarina**
- A `B Back` hint and a `Notes: D-pad / Right stick` hint when the ocarina is out.

**Options**
- **Remake Text Language** (English by default, Español) for the texts added by the mod.
- Everything is opt-in, with a single button to revert.

## Things that behave like the original game

- Cancelling an aimed shot: the remake B leaves the aiming mode, but a nocked arrow still flies when you release the
  trigger, as in the original game.
- The Stone of Agony keeps working through the controller rumble.
- The remake's jump button is not implemented.

## Requirements and limits

- Windows build from this fork, an Xbox-style controller and your own Ocarina of Time ROM.
- Designed for the Xbox button layout. Keyboard bindings are not changed.

## Made with AI

I don't know how to program. This mod was made entirely with the help of an AI (Claude, by Anthropic): I decided
what it should do and tested every change in the game, and the AI wrote the code. Expect rough edges, and please
report any bug you find.

## Credits

- The [Ship of Harkinian](https://github.com/HarbourMasters/Shipwright) team and contributors.
- Inspired by the control scheme and HUD of the 2026 Ocarina of Time remake (Nintendo).

---

# Controles del remake para Ship of Harkinian

Un mod de calidad de vida que trae los controles modernos y el HUD del remake de 2026 de *Ocarina of Time* a Ship of
Harkinian. **No cambia el gameplay**: todo es opcional, viene desactivado y se puede deshacer con un botón.

> Es un mod de código fuente construido sobre [Ship of Harkinian](https://github.com/HarbourMasters/Shipwright). No
> tiene relación con Nintendo ni con el equipo de Ship of Harkinian. Necesitas tu propia ROM de Ocarina of Time
> obtenida legalmente. No se incluye ninguna ROM, textura ni recurso del remake: todos los iconos y marcos están
> dibujados desde cero.

## Cómo activarlo

1. Abre el menú (`Esc`) y entra en **Enhancements → Items**.
2. Marca **Quick Item Select (Remake Style)**.
3. Pulsa **Apply Remake Controls**. Esto reemplaza los botones del *mando* (el teclado no se toca) y activa la
   cámara, el HUD y el sprint del remake.
4. Opcional: elige un **Target / Shield Mode** y el idioma en **Remake Text Language**.

Si te arrepientes, pulsa **Revert to Default Controls**: restaura los botones de fábrica del mando y apaga los ajustes
del remake.

## Controles (disposición Xbox)

El mapeo sigue la posición física de los botones del mando de Nintendo.

| Botón | Acción |
| --- | --- |
| B (Xbox) | La A del remake: acción de contexto, hablar, abrir, escalar... |
| A (Xbox) | La B del remake: atrás / cancelar, guardar el arma, salir del apuntado |
| X (Xbox) | Atacar (puedes atacar con LT apretado) |
| Y (Xbox) | Sprint: mantenlo al nadar o trepar para ir un 30 % más rápido |
| RT | Usar el objeto equipado (ZR) |
| LB / RB | Selector rápido de objetos (mantén, mueve el stick y suelta para equipar) |
| LT | Fijar objetivo y levantar el escudo (ver *Target / Shield Mode*) |
| Stick derecho | Cámara libre y apuntado con el arco, la honda y el bumerán |
| R3 | Centrar la cámara / fijar objetivo (ver *Target / Shield Mode*) |
| Cruceta arriba | Accesorio: Lupa de la Verdad o la máscara elegida (interruptor) |
| Cruceta abajo | Botas: de hierro o voladoras (solo adulto, interruptor) |
| Cruceta izquierda | Ocarina |
| Cruceta derecha | Hablar con Navi |

Con la ocarina, toca las notas con la **cruceta** o el **stick derecho** y guárdala con la B del remake.

### Target / Shield Mode

- **Remake**: LT fija objetivo y levanta el escudo; R3 también fija objetivo y centra la cámara.
- **Dark Souls**: LT solo levanta el escudo; R3 alterna el fijado (un toque fija, el siguiente suelta).
- **Classic**: LT solo fija objetivo; RB levanta el escudo; LB abre el selector; R3 centra la cámara.

Al cambiar el modo se reaplican solos los botones del mando.

## Qué más añade

- Un HUD al estilo del remake: el objeto equipado con su etiqueta `ZR`, un grupo de atajos de la cruceta, el
  minimapa siempre visible y un aviso de contexto para la acción de A. Se ocultan los botones C amarillos y los A/B.
- Un contador de buceo dentro del botón A y un aviso `Sprint` al nadar o trepar.
- **Sprint After Roll**: mantén la A del remake (B de Xbox) tras una voltereta para correr más rápido.
- Menú de pausa: L/R cambian de pestaña, una guía de botones abajo a la derecha, pequeñas insignias que indican qué
  objetos van en ZR o en la cruceta, un marco dorado en los objetos asignados a la cruceta y un candado en la ocarina
  (su botón es fijo).
- **Remake Text Language**: inglés por defecto; Español cambia los textos que añade el mod (nombres de objetos, avisos
  de acciones y ayudas). El texto del propio juego no cambia.

## Novedades de la v0.2: apuntado en tercera persona (experimental)

Viene desactivado. Actívalo en **Enhancements → Items → Third-Person Aiming (Experimental)** (el menú se abre con Esc).

- Funciona con el arco, la honda, el bumerán, el gancho y el gancho largo: la cámara queda sobre el hombro de Link y lo
  muestra casi entero, como en el remake, en lugar de la primera persona.
- Las flechas y semillas salen por la cruz de mira. El gancho y el gancho largo conservan su propia mira.
- Link camina mientras apunta con las animaciones de correr, paso lateral y retroceso del juego, más movimiento extra de
  torso, cadera, cabeza y gorro.
- Barras (Enhancements → Items): **Aiming Crosshair Color** y **Size**, **Aiming Camera Distance / Side / Height**,
  **Aiming Torso Movement** (0 deja a Link tieso) y **Aiming Weapon Tilt** (cuánto se inclina el arma arriba y abajo).
- El **Sprint** (nadar, trepar y correr tras la voltereta) es un poco más rápido: +40 % en lugar de +30 %.
- Al apuntar con Z (fijar objetivo) se mantiene la cámara de fijado original en tercera persona.
- Límites conocidos: las animaciones de piernas son las del juego de 1998, así que solo se parecen a las del remake.
  Aún no se añade la cruz propia del remake (cruz blanca pequeña con la munición).

## Lista completa de cambios

**Controles**
- Preset de un botón (**Apply Remake Controls**) y deshacer con un botón (**Revert to Default Controls**).
- Mando mapeado por la posición física de los botones de Nintendo (B de Xbox = A del remake, A de Xbox = B del
  remake).
- Tres modos de Target / Shield: Remake, Dark Souls (R3 alterna el fijado) y Classic.
- RT usa el objeto equipado, también a caballo (arco, apuntado y guardar el arma funcionan con RT).
- Selector rápido de objetos con LB / RB, usable con el stick izquierdo o el derecho; la cámara no se mueve con el
  selector abierto.
- Apuntado con el stick derecho (arco, honda, bumerán) pudiendo moverse; cámara y apuntado sin invertir y
  sensibilidad de cámara al 130 %.
- R3 centra la cámara detrás de Link.
- La B del remake (A de Xbox) vuelve atrás en menús, cuadros de texto y preguntas de confirmación, sale del
  apuntado, guarda el arma (también caminando) y sale de la ocarina.
- Atajos de la cruceta asignados solos: arriba = Lupa de la Verdad / máscara, abajo = botas de hierro / voladoras
  (solo adulto, interruptor), izquierda = ocarina, derecha = Navi. La cruceta también mueve el cursor en los menús.
- Ocarina: toca las notas con la cruceta o el stick derecho.
- Sprint (Y de Xbox, mantener) al nadar y trepar, +30 % de velocidad; Sprint After Roll también +30 %.
- Atacar con X mientras mantienes LT.

**HUD**
- Distribución estilo remake: corazones y barra de magia a la izquierda, un grupo de atajos de la cruceta aparte
  (accesorio, ocarina, Navi, botas), el objeto equipado con su etiqueta `ZR` a la derecha y el minimapa siempre
  visible.
- Botones C amarillos y botones A/B ocultos; un aviso de contexto para la acción de A que solo sale cuando hay algo
  con qué interactuar (incluye "Escalar", pero no "Atacar" al caminar).
- Al nadar: un aviso `Sprint (Mantener)` y el contador de buceo dentro del botón A.
- Los objetos que no se pueden usar se ven apagados; el HUD no se dibuja sobre el menú de Ship.
- Selector rápido con el estilo del recuadro `ZR`; a caballo solo ofrece el arco, como el juego original.

**Menú de pausa**
- L / R cambian de pestaña; guía de botones abajo a la derecha (Seleccionar, Guardar, Volver); se oculta el botón
  rojo de Start.
- En la pestaña Objetos solo se marca el objeto equipado.
- Pequeñas insignias minimalistas que indican qué objetos van en ZR; marco dorado en los objetos asignados a la
  cruceta y candado en la ocarina (su botón es fijo).
- La cruceta ya no equipa objetos a mano (se asignan solos).

**Ocarina**
- Aviso `B Volver` y aviso `Notas: Cruceta / Stick der.` al sacar la ocarina.

**Opciones**
- **Remake Text Language** (inglés por defecto, Español) para los textos que añade el mod.
- Todo es opcional, con un solo botón para revertir.

## Lo que se comporta como el juego original

- Cancelar un disparo apuntado: la B del remake sale del modo apuntado, pero una flecha cargada sale igualmente al
  soltar el gatillo, como en el juego original.
- La Piedra de la Agonía sigue funcionando con la vibración del mando.
- El botón de salto del remake no está implementado.

## Requisitos y límites

- Compilación de Windows de este fork, un mando tipo Xbox y tu propia ROM de Ocarina of Time.
- Pensado para la disposición de botones de Xbox. El teclado no se modifica.

## Hecho con ayuda de IA

No sé programar. Este mod se hizo por completo con ayuda de una IA (Claude, de Anthropic): yo decidí qué debía hacer
y probé cada cambio en el juego, y la IA escribió el código. Puede tener detalles sin pulir; si encuentras un error,
avísame.

## Créditos

- El equipo y los colaboradores de [Ship of Harkinian](https://github.com/HarbourMasters/Shipwright).
- Inspirado en los controles y el HUD del remake de 2026 de Ocarina of Time (Nintendo).
