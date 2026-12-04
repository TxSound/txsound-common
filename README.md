# txsound-common

Piezas compartidas por los plugins de TxSound (Channel Strip, FX, Trigger, Pitch, DeNoise, Connect).

| Carpeta | Contenido |
| --- | --- |
| `Source/ui` | Aspecto TxSound (`TXLookAndFeel`), VU de aguja, analizador por tercios, ayuda contextual (`HelpLibrary`), ventana de licencia, ventana «Sobre estos plugins» (`AboutWindow`) |
| `Source/learn` | Base del botón «Aprender» (C++ puro, sin JUCE): captura en tiempo real y análisis (umbral/redisparo, RT60, tonalidad) |
| `Resources/help/es.json` | Textos comunes de la suite (`about_*`) |
| `Source/dsp` | Biquad, medidor de sonoridad (LUFS), analizador de entrega (`LoudnessAnalyzer`: M/S/I, maximos, LRA Tech 3342, pico verdadero con excesos, integrada de dialogo e historial), detector de pico verdadero (`TruePeakDetector`), detector de voz (`SpeechDetector`), FIFO del analizador, ruido del modo demo |
| `Source/licensing` | Licencias sin servidor (RSA-2048, hasta 2 equipos, campo producto) y la clave **pública** |
| `Tools` | `TxLicencias`: genera claves, firma y comprueba licencias |

La clave privada nunca entra en este repositorio.

## Uso en un plugin

```
git submodule add https://github.com/TxSound/txsound-common common
```

En el `CMakeLists.txt` del plugin:

```cmake
add_subdirectory(common)
target_link_libraries(MiPlugin PRIVATE txsound_common ...)
```

Cada plugin define su licencia:

```cpp
struct TriggerLicence : tx::lic::Manager { TriggerLicence() : Manager ("trigger", "Trigger") {} };
juce::SharedResourcePointer<TriggerLicence> licence;
```

Y debe incrustar `Resources/help/es.json` con `juce_add_binary_data` (lo lee `HelpLibrary`).

## Ventana «Sobre estos plugins»

Texto en `Resources/help/es.json` (claves `about_*`), el mismo para todos los plugins. Se abre sola
la primera vez que se carga un plugin de la suite en el host (una vez por sesión del host, aunque
haya varios plugins TxSound) hasta que se marque «No volver a mostrar». La preferencia es común a
toda la suite: `Documentos/TxSound/TxSound.settings` (clave `aboutHide`). Siempre se puede abrir con
el botón «i» de la cabecera, y desde ahí volver a activar la apertura automática.

Integración en el editor (3 líneas; nombre y versión salen de `JucePlugin_Name` y `JucePlugin_VersionString`):

```cpp
#include "ui/AboutWindow.h"
tx::AboutButton aboutButton;                                   // miembro, junto a licenceButton
addAndMakeVisible (aboutButton);                               // constructor
aboutButton.setBounds (h.removeFromRight (32).reduced (0, 6)); // resized(), a la izquierda de Licencia
```

En herramientas de capturas: `aboutButton.setOpensAutomatically (false)`.

## Base de «Aprender»

`learn/LearnCapture.h` (captura) y `learn/Analysis.h` (análisis), sin JUCE: valen en el plugin y en
las pruebas de consola. Flujo:

1. `prepareToPlay`: `capture.prepare (sampleRate, 30.0)` (reserva la memoria).
2. `processBlock`: `capture.push (buffer.getArrayOfReadPointers(), numCh, numSamples)` (solo copia;
   ignora el silencio digital; se para sola al llenarse).
3. Interfaz: `capture.start()` / `capture.stop()`; progreso con `getSeconds()` / `getProgress()`.
4. Al terminar, en un hilo aparte: `auto x = capture.take();` y la función del plugin:

| Plugin | Función | Propone | Medidas para explicarlo |
| --- | --- | --- | --- |
| Trigger | `learnTrigger (x, n, sr, hpf, lpf)` | `thresholdDb`, `retriggerMs` | golpes, picos rechazados (sangrado), golpe más débil, separación, intervalo mínimo |
| DeNoise | `learnReverb (x, n, sr)` | `rt60` | caídas libres usadas, dispersión (p10–p50), ruido de fondo |
| Pitch | `learnKey (x, n, sr)` | `root`, `minor`, `referenceHz` | segunda tonalidad, croma, tesitura (f0), `scaleFit` para elegir escala |

Todas devuelven `valid` y `confidence` (0–1): con confianza baja, el plugin debe decirlo y no aplicar
sin confirmación. Los textos para el alumno van en el es.json de cada plugin.

Pruebas (sin JUCE): `cmake -S . -B build -DTXCOMMON_BUILD_TESTS=ON && cmake --build build && ctest --test-dir build`.
Señales sintéticas con la respuesta conocida: bombo con sangrado de timbal (16/16 golpes, 8/8
sangrados rechazados, inicios ±1,5 ms a 44,1/48/96 kHz), redoble a 100 ms, RT60 de 0,3/0,6/0,8/1,2 s
con D/R de 0 a +10 dB (error ≤ 6 %), melodía en La menor desafinada +20 cents (tonalidad y La = 445 Hz
a ±1 cent).
