# txsound-common

Piezas compartidas por los plugins de TxSound (Channel Strip, FX, Trigger, Pitch, DeNoise, Connect).

| Carpeta | Contenido |
| --- | --- |
| `Source/ui` | Aspecto TxSound (`TXLookAndFeel`), VU de aguja, analizador por tercios, ayuda contextual (`HelpLibrary`), ventana de licencia, ventana «Sobre estos plugins» (`AboutWindow`) |
| `Source/learn` | Base del botón «Aprender» (C++ puro, sin JUCE): captura en tiempo real y análisis (umbral/redisparo, RT60, tonalidad) |
| `Resources/help/es.json` | Textos comunes de la suite (`about_*`) |
| `Source/dsp` | Biquad, medidor de sonoridad (LUFS), FIFO del analizador, ruido del modo demo |
| `Source/licensing` | `tx::lic::Manager`: capa fina sobre el kit unificado de licencias |
| `ThirdParty/kit_licencias` | **Kit unificado de licencias TxSound** (el mismo de TxSound Connect), copiado sin modificar: ID del equipo (3 huellas: MachineGuid, UUID SMBIOS, serie del volumen; vale con 2 de 3), verificación Ed25519, almacén común `%APPDATA%\TxSound\licencia.txt`. Ver su `INTEGRACION.md` |

Las licencias se emiten con el generador **TxSound Licencias**. La antigua herramienta TxLicencias (RSA, `.txlic`) está retirada.
Única diferencia con el kit original: en `installLicense` la variable local `out` se llama `store` (repetía el nombre del parámetro y MSVC no compila; mismo comportamiento).
No se modifica el cálculo del ID ni se recorta: «Copiar ID» copia siempre `tx::machineId()` completo.

## Uso en un plugin

```
git submodule add https://github.com/TxSound/txsound-common common
```

En el `CMakeLists.txt` del plugin:

```cmake
add_subdirectory(common)
target_link_libraries(MiPlugin PRIVATE txsound_common ...)
```

El proyecto del plugin debe declarar `project(... LANGUAGES C CXX)` (Monocypher es C).

Cada plugin define su licencia con su **código de producto del kit** (minúsculas: `connect`, `strip`, `midi`…;
los códigos nuevos se apuntan en el LEEME del generador):

```cpp
struct StripLicence : tx::lic::Manager { StripLicence() : Manager ("strip") {} };
juce::SharedResourcePointer<StripLicence> licence;   // el audio solo lee licence->isLicensed()
```

Y debe incrustar `Resources/help/es.json` con `juce_add_binary_data` (lo lee `HelpLibrary`).

## Analizador (tipo «Plugin Doctor»)

`Source/doctor/PluginDoctor` (medidas, sin interfaz ni juce_dsp) y `Source/ui/DoctorView` (panel).
El plugin se mide a sí mismo con señales internas, sin cargar archivos:

- **Respuesta**: barrido exponencial 20 Hz–20 kHz, deconvolución y ventana de 1 s alrededor de la latencia (la distorsión queda fuera); módulo y fase sin la latencia.
- **Armónicos**: senoidal (100 Hz / 1 kHz / 5 kHz) a −40…0 dBFS, FFT Blackman-Harris, H2–H10 y THD.
- **Transferencia**: senoidal de −60 a +6 dBFS en pasos de 2 dB; nivel de salida y THD a cada nivel.
- **Dinámica**: salto de +20 dB durante 1 s; envolventes, ataque y release (90 % del cambio de ganancia).
- **En vivo**: vuelve a medir al cambiar cualquier ajuste (`Host::stateVersion()`).

Integración en un plugin:

1. Implementar `tx::doctor::Host`: `targets()` (qué se puede medir), `createDevice (target)` (copia del DSP con los ajustes actuales; hilo de mensajes), `sampleRate()`, `numChannels()` y, para el modo en vivo, `stateVersion()` (p. ej. huella de todos los parámetros).
2. El `Device` debe aceptar bloques de hasta 256 muestras y comunicar su latencia real después de `prepare()`.
3. En el editor: `tx::DoctorView doctorView { host };` y mostrarla (botón «Analizador»). Al mostrarla, `doctorView.measure()`.

Ejemplo completo: `Source/ui/StripDoctor.h` del Channel Strip (cadena completa o un módulo solo, sobre la copia sin interfaz `OfflineStrip`).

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
