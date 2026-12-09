# Licencias TxSound — guía de integración para cada plugin

Este kit es el **sistema único de licencias de todos los plugins TxSound**
(TxSound Connect, channel strip, plugin MIDI, etc.). Cada plugin debe usar
exactamente este código: no crear otro sistema, otra clave ni otro formato.
(El sistema anterior `TxLicencias.exe` + `txsound-privada.txkey` queda
**retirado**: hay que quitarlo de cualquier plugin que lo use.)

## Qué hay
- `src/license.h`, `src/license.cpp` — verificación (C++17, Windows; en Linux compila para pruebas).
- `third_party/monocypher/` — Ed25519 (Monocypher, BSD-2/CC0).
- La **clave pública** ya va dentro de `license.cpp`. **No cambiarla.** La privada
  la tiene solo el autor (su generador `TxSound Licencias.exe`).

## Formato
`TXS1.<base64url(payload)>.<base64url(firma Ed25519)>`, payload texto `clave=valor`:
`v=1`, `to=` titular, `hw=` 30 hex (3 huellas de 40 bits: MachineGuid, UUID SMBIOS,
serie del volumen de Windows; vale con 2 de 3) o `*`, `iss=`, `exp=AAAA-MM-DD` o `never`,
`prod=` lista de códigos separada por comas o `*` (sin `prod` = solo `connect`).

## Integración (5 pasos)
1. Añadir al proyecto `src/license.cpp`, `third_party/monocypher/monocypher.c` y
   `monocypher-ed25519.c`, e incluir `third_party/monocypher` en los include dirs.
   Windows: enlazar `advapi32` y `shell32` (registro y carpetas).
2. Al cargar el plugin, una vez: `tx::setLicenseProduct ("strip");` (su código).
3. Comprobar: `tx::LicenseInfo li = tx::checkLicense ();` — hace E/S de disco:
   **nunca en el hilo de audio**. Llamarlo al iniciar y cada ~30 min desde el
   hilo de UI o un hilo propio, y publicar el resultado en un `std::atomic<bool>`
   que lea el procesado.
4. En la interfaz (pie de la ventana, como TxSound Connect):
   - Texto: `tx::licenseSummary (li)` (UTF-8). Si `li.daysLeft` 0..15, avisar
     "caduca en N días". Sin licencia: "MODO DEMO".
   - Botón **Copiar ID** → copiar `tx::machineId ()` al portapapeles.
   - Botón **Pegar licencia** → leer el portapapeles (texto) y llamar
     `tx::installLicense (texto, li, error)`; si devuelve false mostrar `error`
     (UTF-8). La licencia se guarda en el almacén común
     `%APPDATA%\TxSound\licencia.txt` (una por línea; se conservan las de otros
     plugins). También se lee `C:\ProgramData\TxSound\licencia.txt`.
5. Modo demo (sin licencia válida): cada plugin decide su política, pero sin
   romper sesiones de forma brusca. Referencia de TxSound Connect: funciona
   **5 minutos** por carga del plugin y luego silencia. Para un efecto de audio
   se recomienda, p. ej., silencio de 1 s cada 60 s, o bypass tras 5 minutos,
   con aviso visible.

## Reglas
- Mismo `machineId ()` en todos los plugins (no modificar el cálculo).
- No guardar licencias en otro sitio ni con otro nombre.
- No registrar `prod` nuevos sin apuntarlos en el LEEME del generador.
- Código de producto: minúsculas, sin espacios (`connect`, `strip`, `midi`…).
