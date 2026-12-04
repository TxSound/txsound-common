# txsound-common

Piezas compartidas por los plugins de TxSound (Channel Strip, Trigger, FX, Pitch, Connect).

| Carpeta | Contenido |
| --- | --- |
| `Source/ui` | Aspecto TxSound (`TXLookAndFeel`), VU de aguja, analizador por tercios, ayuda contextual (`HelpLibrary`), ventana de licencia |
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
