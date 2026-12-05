# txsound-common

Piezas compartidas por los plugins de TxSound (Channel Strip, Trigger, FX, Pitch, Connect).

| Carpeta | Contenido |
| --- | --- |
| `Source/ui` | Aspecto TxSound (`TXLookAndFeel`), VU de aguja, analizador por tercios, ayuda contextual (`HelpLibrary`), ventana de licencia |
| `Source/dsp` | Biquad, medidor de sonoridad (LUFS), FIFO del analizador, ruido del modo demo |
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
