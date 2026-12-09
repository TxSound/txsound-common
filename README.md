# txsound-common

Piezas compartidas por los plugins de TxSound (Channel Strip, Trigger, FX, Pitch, Connect).

| Carpeta | Contenido |
| --- | --- |
| `Source/ui` | Aspecto TxSound (`TXLookAndFeel`), VU de aguja, analizador por tercios, ayuda contextual (`HelpLibrary`), ventana de licencia |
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
