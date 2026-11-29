# Pixel

Eine kleine **Header-Only-C++20-Bibliothek** für 2D-Zeichnen, Fenster, UI und Animationen. Gerendert wird in einen Software-Pixelpuffer, der per SDL2 angezeigt wird. Für den TTY-Modus gibt es zusätzlich ein Framebuffer-Backend (`/dev/fb0`).

---

## Voraussetzungen

- C++20 Compiler (z. B. GCC 13)
- CMake ≥ 3.16
- SDL2
- FreeType
- Fontconfig

Unter Debian/Ubuntu:

```bash
sudo apt install cmake g++ libsdl2-dev libfreetype6-dev libfontconfig1-dev pkg-config
```

---

## Bauen

```bash
cmake -S . -B build
cmake --build build
./build/Pixel
```

In VS Code gibt es die Tasks **CMake: Configure** und **CMake: Build**.

Da alles Header-Only ist, kannst du alternativ auch direkt kompilieren:

```bash
g++ -std=c++20 example/main.cpp -Iinclude -Isrc \
    $(pkg-config --cflags --libs sdl2 freetype2 fontconfig) \
    -lfreetype -o Pixel
```

---

## Einstieg

Der zentrale Header ist `include/pixel.hpp`. Er bindet alles Wichtige ein:

```cpp
#include "pixel.hpp"
#include "color.hpp"

int main() {
    Pixel::UI::Window window(800, 600);

    if (!window.init())
        return 1;

    if (!window.create())
        return 1;

    window.setName("Mein Fenster");

    while (window.running) {
        window.update();
        window.render();
    }

    window.close();
    return 0;
}
```

---

## Namensräume

| Namespace | Inhalt |
|---|---|
| `Pixel` | `Screen`, `Shape`, `Rotation`, `Scale`, `LifetimeToken` |
| `Pixel::UI` | `Window`, `Frame`, `Button`, `Animation`, `Run` |
| `Pixel::OBJ` | `Shape`, `Text`, `rectangle()`, `circle()`, `rounded()`, `line()` |
| `Pixel::IO` | `render()`, `addPixel()`, `clear()` |
| `Color` | Farbkonstanten wie `Color::RGB_RED`, `Color::RGBA_WHITE` |

---

## Window

```cpp
Pixel::UI::Window window(800, 600);

window.init();              // SDL initialisieren
window.create();            // Fenster, Renderer und Textur erstellen
window.setName("Titel");    // Titel auch live ändern
window.running;             // false bei SDL_QUIT

window.update();            // Events, Drawables und Animationen
window.render();            // Puffer zeichnen
window.close();             // aufräumen (auch im Destruktor)
```

Weitere Funktionen: `clear()`, `setPixel()`, `getPixel()`, `addObject()`, `addAnimation()` sowie Mauszustand (`mouseX`, `mouseY`, `mousePressed`, `mouseReleased`, `mouseLeftDown`).

---

## UI-Objekte

### Frame

```cpp
Pixel::UI::Frame frame(window);          // registriert sich automatisch
frame.bounds = {50, 50, 200, 60};
frame.state.visible = true;
frame.state.enabled = true;

frame.content.text   = &text;
frame.content.button = &button;
frame.content.shape  = &shape;
frame.content.shapeType =
    Pixel::UI::Frame::Content::ShapeType::rounded;
```

`Frame::update()` übernimmt die Bounds auf seine Inhalte.

### Button

```cpp
Pixel::UI::Button button;
button.metadata.name = "OK";
button.text.text = "Klick mich";
button.text.center = true;
button.bounds = {50, 120, 160, 50};
button.style.color = Color::RGB_DARKGREEN;
button.style.rounded = true;
button.style.cornerRadius = 12.0f;
button.create(window);

button.action.onClick = []() { /* ... */ };
```

### Shape

```cpp
Pixel::OBJ::Shape shape;
shape.x = 50;
shape.y = 50;
shape.width = 100;
shape.height = 100;
shape.color = Color::RGB_BLUE;
shape.smooth = true;
shape.isFilled = true;
```

Für `rounded()` werden `bodyCorner`-Punkte verwendet. `circle()` nutzt `corner[]` und `circleInfluence` für die Deformation.

### Text

```cpp
Pixel::OBJ::Text text(50, 50, "Hallo Pixel");
text.size = 24;
text.color = Color::RGBA_WHITE;
text.draw(window);
```

Die Schrift wird über Fontconfig gefunden (`sans-serif`, `DejaVu Sans`, `Liberation Sans`).

---

## Animationen

### Properties beschreiben

Jede Property hat ein `enabled` sowie `start`/`end`-Werte:

```cpp
Pixel::UI::Animation animation;

animation.position = {true, 40, 40, 400, 300};
animation.size     = {true, 200, 60, 300, 100};
animation.color    = {true, Color::RGB_RED, Color::RGB_BLUE};
animation.textSize = {true, 18, 48};
animation.opacity  = {true, 0.0f, 1.0f};

animation.duration = 2000;  // Millisekunden
animation.loop = true;      // optional
```

Verfügbare Properties:

| Property | Typ | Wirkt auf |
|---|---|---|
| `position` | `int` x/y | Frame, Button, Shape |
| `size` | `unsigned int` width/height | Frame, Button, Shape |
| `color` | `uint32_t` RGBA | Frame-Inhalte, Button, Shape |
| `cornerRadius` | `float` | Frame-Inhalte, Button, Shape |
| `textSize` | `unsigned int` | `OBJ::Text`, Button |
| `visibility` | `bool` | Frame, Button |
| `enabled` | `bool` | Frame, Button |
| `rotation` | `float` x/y/z | Frame, Button, Shape |
| `scale` | `float` x/y | Frame, Button, Shape |
| `opacity` | `float` 0–1 | Frame, Button, Shape |

`rotation`, `scale` und `opacity` sind bereits als Daten vorhanden und werden interpoliert, aber vom Renderer noch **nicht visuell ausgewertet**.

### Animation starten

```cpp
Pixel::UI::Run run(window);

run << frame << animation;               // eine Animation
run << button << anim1 << anim2;         // verkettbar
run << shape << animation;
```

Unterstützt sind nur `Frame`, `Button` und `OBJ::Shape`. Andere Typen werden mit `static_assert` abgefangen:

```
Pixel::UI::Run supports only Frame, Button and OBJ::Shape
```

### Lebensdauer

Animierte Objekte erben von `Pixel::LifetimeToken`. Die Animation hält nur einen `weak_ptr` auf dieses Token:

- Das Zielobjekt muss mindestens so lange leben wie seine Animation.
- Wird das Objekt zerstört, erkennt die Animation das und beendet sich selbst.
- `Window::update()` entfernt abgeschlossene Animationen automatisch (`finished()`).
- `Animation::loop = true` hält die Animation aktiv.

Alle Zahlenwerte werden vor dem Zuweisen sicher begrenzt (`std::clamp`, `isfinite`), damit keine Überläufe oder `NaN`-Werte entstehen.

---

## Dateistruktur

```text
include/
  pixel.hpp       zentraler Header
  color.hpp       Farbkonstanten
  help.hpp        kleine Hilfsfunktionen
src/
  UI/
    window.hpp    Fenster, Events, Animationsverwaltung
    frame.hpp     Frame
    button.hpp    Button
    animation.hpp Animations-Datenbeschreibung
    run.hpp       Interpolation und Ausführung
  obj/
    obj.hpp       Shape, Rechteck, Kreis, Linie
    obj2.hpp      abgerundete Formen
    text.hpp      FreeType-Text
  IO/
    screen.hpp    Framebuffer-Backend
    render.hpp    Software-Renderer
  lifetime.hpp    Lebensdauer-Token
  transform.hpp   Rotation / Scale
example/
  main.cpp        vollständiges Beispiel
```

---

## Beispiel

Ein vollständiges Beispiel mit Frame-, Button- und Shape-Animationen liegt in [`example/main.cpp`](example/main.cpp).
