# TxSound Licencias v2

Sistema **único** de licencias de la suite de plugins TxSound. Sustituye a todos los anteriores (RSA/`TxLicencias.exe`/`.txkey` antiguo, kit TXS1 de 35 caracteres con «TxSound Licencias.exe» del paquete v3 y la app RSA de la rama `licencias-app`). Nada de aquello es compatible ni se migra.

Todo sale de **este repositorio y de la misma versión**: el núcleo que verifica en los plugins, la app que emite, la clave pública y las pruebas. Cada plugin fija la versión con el submódulo `common`.

| Pieza | Ruta |
| --- | --- |
| Núcleo (verificación, ID de equipo, almacén) | `Licencias/core/TxLicence.{h,cpp}` |
| Emisión y clave cifrada (solo app y pruebas) | `Licencias/core/TxIssuer.{h,cpp}` |
| Clave pública incrustada | `Licencias/TxPublicKey.h` |
| App «TxSound Licencias» | `Licencias/app/Main.cpp` |
| Pruebas de extremo a extremo | `Licencias/tests/` |
| Lado plugin (JUCE) | `Source/licensing/License.*`, `Source/dsp/DemoGate.h`, `Source/ui/LicenceFooter.*`, `Source/ui/LicenceWindow.*` |
| CI | `.github/workflows/licencias.yml` |
| Criptografía | Monocypher 4.0.2 (`Licencias/third_party/monocypher`, git 0d85f98, BSD-2/CC0) |

## Formato

```
TXL2.<base64url(payload)>.<base64url(firma Ed25519, 64 bytes)>
```

- **Firma**: Ed25519 (RFC 8032) sobre `"TxSound licence v2\n" + payload`.
- **Payload**, en texto UTF-8 con una pareja `clave=valor` por línea:

```
v=2
kid=<16 hex: SHA-512(clave pública)[0..8)>
id=TXS-AAAAMMDD-XXXX          número de serie
to=<titular>
iss=AAAA-MM-DD                emisión
exp=AAAA-MM-DD | never        último día válido (incluido)
prod=* | strip,fx,...         * = toda la suite, también los plugins futuros
hw=* | TX-…,TX-…              hasta 8 equipos
```

- El **correo no va en la licencia**: queda solo en el registro `emitidas.csv`.
- Al pegarla se toleran el texto que haya alrededor (un correo entero), los saltos de línea dentro del token y las citas `>`.
- **`.txlic`**: un archivo de texto con el token. El plugin lo carga con «Archivo…».

**Decisión: una licencia multiproducto y multiequipo.** Con una sola licencia el usuario pega un único texto una vez y sirve para todos sus plugins y equipos, porque todos los plugins leen el mismo almacén. Las licencias por producto obligarían a pegar N textos y dejarían N archivos a mano. Para añadir un equipo se reemite la licencia, lo que se hace en segundos.

## ID del equipo

`TX-XXXX-XXXX-XXXX-XXXX-XXXX-XXXX-C`: 3 huellas de 40 bits en base32 Crockford, más un carácter de control (un error al teclearlo se detecta).

| Huella | Cambia si… |
| --- | --- |
| `MachineGuid` (registro de Windows) | se reinstala Windows |
| UUID SMBIOS (placa base) | se cambia la placa |
| Serie del volumen de `C:` | se formatea el disco de sistema |

Un equipo coincide si coinciden **2 de las 3** huellas. Así sobrevive a **uno** de esos cambios, pero no a dos a la vez: en ese caso hay que reemitir. En una máquina virtual sin UUID SMBIOS deben coincidir las 2 huellas disponibles.

## Códigos de producto (fijos; los nuevos se añaden al final de `kProducts`)

| Código | Plugin | Repositorio |
| --- | --- | --- |
| `strip` | Channel Strip | txsound-channel-strip |
| `fx` | FX | txsound-fx |
| `trigger` | Trigger | txsound-trigger |
| `pitch` | Pitch | txsound-pitch |
| `denoise` | DeNoise | txsound-denoise |
| `ducker` | Ducker | txsound-ducker |
| `smooth` | Smooth | txsound-smooth |
| `entrega` | Medidor de entrega | txsound-loudness |
| `connect` | TxSound Connect (no JUCE: adaptador `src/license.*` sobre una copia de `Licencias/core` en `third_party/txlicencias`) | (sin repositorio todavía) |
| `midi` | MIDI | (pendiente) |
| `modulos` | Módulos sueltos del Channel Strip (los 10) | txsound-channel-strip |
| `strip-pro` | Channel Strip Pro | txsound-channel-strip |
| `fx-pro` | FX Pro | txsound-fx |
| `trigger-pro` | Trigger Pro (las dos variantes) | txsound-trigger |
| `pitch-pro` | Pitch Pro | txsound-pitch |
| `denoise-pro` | DeNoise Pro | txsound-denoise |
| `ducker-pro` | Ducker Pro | txsound-ducker |
| `smooth-pro` | Smooth Pro | txsound-smooth |
| `entrega-pro` | Medidor de entrega Pro | txsound-loudness |
| `modulos-pro` | Módulos sueltos Pro | txsound-channel-strip |

**Ediciones Pro y módulos sueltos (14 dic 2026).** Cada plugin se compila también en edición Pro (`TXSOUND_PRO=1`, ver `Source/TxEdition.h`): mismo DSP, análisis y Asistente, sin ayuda didáctica, sin modo alumno y con una ventana «Acerca de» en lugar de «Sobre estos plugins». Cada Pro tiene su código propio: la licencia educativa no abre la Pro ni al revés. Los módulos sueltos del Strip usan `modulos` / `modulos-pro`, no `strip`. **`prod=*` («Todos») abre también las Pro y los sueltos**, como cualquier plugin futuro. En la app, los códigos nuevos salen como casillas (5 por fila); hay que usar la app compilada desde esta versión de common o una posterior.

## Almacén en el equipo del usuario

`%APPDATA%\TxSound\licencias.txt` (por usuario de Windows) guarda una licencia por línea, sin duplicar números de serie. También se lee, sin escribir en él, `%PROGRAMDATA%\TxSound\licencias.txt`, por si algún día lo pone un instalador. Lo comparten todos los plugins y todas sus instancias. Cada plugin comprueba cada 3 s si el archivo ha cambiado (con un `stat`, sin coste apreciable), de modo que lo que se instala en uno se ve en los demás. La escritura es atómica (archivo temporal y renombrado).

## Lado plugin: reglas

- La verificación (E/S y firma) se hace **siempre en el hilo de mensajes**. El audio solo lee `isLicensed()`, que es un `std::atomic<bool>`.
- No depende de internet ni de ningún servidor.
- **Pie de ventana** (`tx::LicenceFooter`): muestra el estado (titular y fecha, o «perpetua»), avisa a 30 días de la caducidad y tiene los botones «Copiar ID», «Pegar licencia» y «Archivo…» (.txlic). Sin licencia muestra «MODO DEMO» y el estado de la demo.
- **Demo** (`tx::DemoGate`): el plugin funciona completo durante **10 min de señal** por carga (cuentan los bloques con pico por encima de −80 dBFS; el silencio y el transporte parado no gastan la gracia). Después hace **1 s de silencio cada 60 s**, con rampas de 20 ms y sin clics. Afecta también al render offline.

  Por qué este diseño: con 5 minutos de reloj, en clase la gracia se consumía con el plugin cargado mientras se explicaba. Un hueco periódico es audible pero no rompe la sesión, a diferencia de un bypass o de ruido. El pie lo anuncia para que nadie piense que el plugin falla.

### Integrar en un plugin nuevo (4 líneas)

```cpp
struct MiLicence : tx::lic::Manager { MiLicence() : Manager ("midi") {} };              // PluginProcessor.h
juce::SharedResourcePointer<MiLicence> licence;  tx::DemoGate demoGate;                  // miembros del procesador
if (! licence->isLicensed()) demoGate.apply (buffer, numCh, getSampleRate());           // final de processBlock
tx::LicenceFooter footer { *proc.licence };  /* al fondo del editor */  footer.setDemoStatusText ([this] { return proc.demoGate.statusText(); });
```

Requisitos de CMake: `project(... LANGUAGES C CXX)`, `/utf-8`, `CMAKE_MSVC_RUNTIME_LIBRARY` estático, `add_subdirectory(common)` y enlazar `txsound_common`. Las pruebas sin `txsound_common` usan `${TXCOMMON_DSP_SOURCES}` y `${TXCOMMON_INCLUDE_DIRS}`.

## App «TxSound Licencias»

Es un solo `.exe` sin instalación y sin dependencias del runtime de Visual C++. **Sus datos viven junto al .exe**:

```
TxSound Licencias\                 (en un USB que se usa en TXSOUNDMADRID y TXSOUND-PCRAMALES)
  TxSound Licencias.exe
  TxSound_clave_privada.txkey      clave privada CIFRADA
  equipos.json                     «Mis equipos»
  emitidas.csv                     registro (UTF-8 con BOM, separador «;», se abre en Excel)
  Licencias\*.txlic                copia de cada licencia emitida
  TxSound Licencias.ajustes        última validez, productos y titular
```

Si la carpeta no admite escritura, los datos van a `%APPDATA%\TxSound Licencias`.

- **Indicador** (arriba a la derecha): «Sin clave», «Clave bloqueada», **«Clave lista»** (la clave abierta corresponde a la pública incrustada), «Clave distinta» (no corresponde: la app **no deja emitir**), «Clave sin integrar» (los plugins aún no llevan clave pública) o «Clave dañada». Su menú permite desbloquear, bloquear, abrir otra clave, exportar una copia cifrada, cambiar la contraseña, copiar la clave pública y crear la clave (solo si no hay ninguna incrustada).
- **Emitir**: titular, correo (opcional), uno o varios IDs (botones «Pegar» y «Mis equipos ▾»), validez de 6, 12 o 24 meses o perpetua, y plugins (uno, varios o «Todos»). Al generar, la app **verifica la licencia con el mismo código que los plugins** antes de darla por buena, la copia al portapapeles, guarda el `.txlic` y añade una línea al CSV.
- **Salida**: «Correo» (abre un correo nuevo con la licencia en el cuerpo), «Copiar» y «Guardar .txlic».
- **Comprobar licencia…**: pega cualquier texto o correo y muestra la firma, la vigencia, los productos y los equipos, con los nombres de «Mis equipos» y la marca «este ordenador».
- **Línea de órdenes**: `--autotest` (lo usa el CI), `--snapshot captura.png` e `--id` (escribe `id-equipo.txt` junto al .exe).

## Claves y copias de seguridad

**Perder la clave privada obliga a recompilar todos los plugins con una clave nueva y a reemitir todas las licencias.** Plan:

1. La clave se genera **una sola vez**, en la app, con «Crear clave nueva…». Se guarda **siempre cifrada** con Argon2id (64 MiB, 3 pasadas) y XChaCha20-Poly1305. La semilla nunca se escribe en claro en ningún sitio.
2. **Copia 1**: la carpeta de la app en el USB (cifrada).
3. **Copia 2**: otro soporte (disco de un PC o un segundo USB), con «Exportar copia cifrada…», que comprueba la copia byte a byte.
4. **La contraseña** se guarda aparte (gestor de contraseñas y papel en casa). Sin ella las copias no sirven. Es el punto crítico.
5. Revisión anual: abrir la copia del USB con «Abrir otra clave…» y comprobar que sale «Clave lista».
6. **Nunca** se pega la clave privada ni la contraseña en un chat, un correo o el repositorio. La clave **pública** sí se puede compartir: es la que va en `TxPublicKey.h`.

**Integrar la clave pública** (una vez): se pegan sus 32 bytes en `Licencias/TxPublicKey.h` de `common`, se actualiza el submódulo en cada plugin y se recompila. Desde ese momento el indicador de la app pasa a «Clave lista».

## CI

`common` → `.github/workflows/licencias.yml`:

- **Linux** (ASan/UBSan): pruebas del núcleo.
- **Windows** (MSVC `/MT`, `/utf-8`):
  - pruebas del núcleo y del lado plugin (DemoGate, gestor, pie);
  - `--autotest` de la app;
  - captura de la ventana;
  - `dumpbin` (falla si aparece VCRUNTIME, MSVCP o la CRT universal);
  - publica `TxSound-Licencias-v2-Windows` como artefacto.

Las pruebas generan **su propio par de claves** y cubren:

- licencia válida;
- licencia caducada (con el último día incluido);
- otro equipo;
- tolerancia de 2 de 3 huellas;
- otro producto;
- todos los productos y cualquier equipo;
- otra clave;
- texto manipulado, byte a byte;
- firma falsificada con el `kid` correcto;
- firma truncada;
- licencia pegada desde un correo con líneas cortadas;
- varias licencias en un mismo texto;
- almacén (instalar, conservar, no duplicar);
- clave cifrada (contraseña errónea, clave pública manipulada, parámetros reales);
- vector RFC 8032.

Cada plugin: `build-windows.yml` (pluginval nivel 5). Se lanza con `gh workflow run build-windows.yml --ref <rama>`.

## Problemas conocidos y límites

- La protección es **disuasoria**: un binario se puede parchear. El objetivo es la gestión ordenada de licencias de plugins didácticos, no una protección anticopia fuerte.
- Recargar el plugin reinicia la gracia de 10 min. Es intencionado (uso docente).
- Si se cambian dos huellas a la vez (por ejemplo, placa base y reinstalación de Windows), hay que reemitir la licencia con el ID nuevo.
- **Equipos clonados desde una misma imagen** (aulas, máquinas virtuales) comparten MachineGuid y serie del volumen, así que una licencia emitida para uno vale en todos los clones. Se ha visto en el CI: dos runners distintos dieron IDs con 2 huellas iguales. En un aula puede venir bien (basta una licencia por imagen); si no se quiere, hay que ejecutar `sysprep /generalize` al clonar.
- No hay protección contra atrasar el reloj (el kit anterior la tenía y daba falsos positivos). Una licencia caducada vuelve a valer si se atrasa la fecha de Windows.
- La demo antigua (`DemoNoise`, ruido periódico) se ha eliminado de common.
- En la sesión no se pueden descargar los artefactos de Actions: cada build se revisa por el enlace del run.

## Licencias limitadas de Connect (app 2.2)

Se emiten en la app, en «Permisos de Connect…». Usan el producto `connect-permiso`: `*` no lo incluye y un Connect anterior a la 0.10 no lo acepta. Llevan además el uso permitido, con quién hablar, las instalaciones a la vez, la revisión y la dirección y clave pública del servicio de permisos. Cómo funciona todo: `docs/` del repositorio de Connect.

La app guarda en su carpeta `limitadas.json` (aquí sí están los nombres), `servicio.json` y `TxSound_clave_servicio.txkey` (cifrada). `--autotest` las comprueba; con `TXLICENCIAS_BANCO=http://127.0.0.1:<puerto>` y `pruebas/servicio.ps1` de Connect en marcha, también las órdenes.
