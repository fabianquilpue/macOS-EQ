# macOS EQ

[English](#english) · [Castellano](#castellano)

## English

macOS EQ is an eight-band stereo equalizer for system audio on Intel Macs running macOS Ventura. Adjust the sound with a Korg nanoKONTROL2 and watch the spectrum, frequency response and stereo meters in Terminal.

### Installation

1. Select your speakers or audio interface in **System Settings → Sound → Output**.
2. Hold **SET** and **CYCLE** while connecting the nanoKONTROL2 over USB to enable CC mode.
3. Install [BlackHole 2ch](https://existential.audio/blackhole/). If you have Homebrew, the installer can do this for you.
4. Save the [Intel installer](https://github.com/fabianquilpue/macOS-EQ/raw/refs/heads/main/dist/Install%20macOS%20EQ.command) to Downloads and run this command in Terminal.

```sh
zsh ~/Downloads/"Install macOS EQ.command"
```

<details>
<summary>Build from source</summary>

Install Apple's Command Line Tools, then run the following commands. Keep the project folder in place after installation.

```sh
git clone https://github.com/fabianquilpue/macOS-EQ.git
cd macOS-EQ
./install
```

</details>

### Controls

Run `eq` or `~/.local/bin/eq` to open the display. If you see **BYPASS**, press **PLAY** to hear your adjustments.

| Control | Function |
| --- | --- |
| PLAY / STOP | Enable or bypass the equalizer |
| Fader / knob | Adjust band gain or Q |
| S / M / R | Solo the band, toggle it on or off, or reset its gain to 0 dB |
| REW / FF | Select the previous or next preset |
| REC | Save or overwrite the Custom preset |
| TRACK ‹ / › | Change the display |
| MARKER ‹ / › | Shift the stereo balance left or right in 10% steps |
| SET | Center the stereo balance |
| `+` / `-` / `H` | Adjust the preamp or toggle help |

Press `Q` to close the display and keep the audio running. Press `Ctrl+C` or run `eq --stop` to stop the engine and restore the previous output.

To uninstall, run `~/Applications/macOS\ EQ/uninstall` or `./uninstall` from the source folder. Your settings and BlackHole are preserved.

[MIT License](LICENSE) · Fabián Contreras Abara · <fabian.contreras.abara@gmail.com>

## Castellano

macOS EQ es un ecualizador estéreo de ocho bandas para el audio del sistema en equipos Mac con procesador Intel y macOS Ventura. Permite ajustar el sonido con un Korg nanoKONTROL2 y ver el espectro, la curva de respuesta y los medidores estéreo en Terminal.

### Instalación

1. Selecciona tus altavoces o tu interfaz de audio en **Configuración del Sistema → Sonido → Salida**.
2. Mantén pulsados **SET** y **CYCLE** mientras conectas el nanoKONTROL2 por USB para activar el modo CC.
3. Instala [BlackHole 2ch](https://existential.audio/blackhole/). Si tienes Homebrew, el instalador puede hacerlo por ti.
4. Guarda el [instalador para Intel](https://github.com/fabianquilpue/macOS-EQ/raw/refs/heads/main/dist/Install%20macOS%20EQ.command) en Descargas y ejecuta este comando en Terminal.

```sh
zsh ~/Downloads/"Install macOS EQ.command"
```

<details>
<summary>Compilar desde el código fuente</summary>

Instala las herramientas de línea de comandos de Apple y ejecuta los siguientes comandos. Conserva la carpeta del proyecto en su ubicación después de la instalación.

```sh
git clone https://github.com/fabianquilpue/macOS-EQ.git
cd macOS-EQ
./install
```

</details>

### Controles

Ejecuta `eq` o `~/.local/bin/eq` para abrir la interfaz. Si aparece **BYPASS**, pulsa **PLAY** para escuchar los ajustes.

| Control | Función |
| --- | --- |
| PLAY / STOP | Activar o desactivar la ecualización |
| Deslizador / perilla | Ajustar la ganancia o el factor Q de cada banda |
| S / M / R | Escuchar la banda por separado, activarla o desactivarla, o restablecer su ganancia a 0 dB |
| REW / FF | Seleccionar el ajuste anterior o el siguiente |
| REC | Guardar o sobrescribir el ajuste Custom |
| TRACK ‹ / › | Cambiar de vista |
| MARKER ‹ / › | Mover el balance a la izquierda o a la derecha en pasos del 10 % |
| SET | Centrar el balance estéreo |
| `+` / `-` / `H` | Ajustar el preamplificador o alternar la ayuda |

Pulsa `Q` para cerrar la interfaz sin detener el motor de audio. Pulsa `Ctrl+C` o ejecuta `eq --stop` para detener el motor y recuperar la salida anterior.

Para desinstalar, ejecuta `~/Applications/macOS\ EQ/uninstall` o `./uninstall` desde la carpeta del proyecto. Se conservan tus ajustes y BlackHole.

[Licencia MIT](LICENSE) · Fabián Contreras Abara · <fabian.contreras.abara@gmail.com>

<details>
<summary>Licencia MIT en castellano</summary>

Traducción informativa del [texto original en inglés](LICENSE).

Copyright (c) 2026 Fabián Contreras Abara

Por la presente se concede permiso, de forma gratuita, a toda persona que obtenga una copia de este software y de los archivos de documentación asociados (el «Software») para utilizar el Software sin restricciones. Este permiso incluye, entre otros, los derechos de usar, copiar, modificar, fusionar, publicar, distribuir, sublicenciar y vender copias del Software, así como de permitir que las personas a quienes se proporcione el Software hagan lo mismo, con la siguiente condición.

El aviso de derechos de autor anterior y este aviso de permiso deberán incluirse en todas las copias o partes sustanciales del Software.

EL SOFTWARE SE PROPORCIONA «TAL CUAL», SIN GARANTÍAS DE NINGÚN TIPO, EXPRESAS O IMPLÍCITAS, INCLUIDAS, ENTRE OTRAS, LAS GARANTÍAS DE COMERCIABILIDAD, IDONEIDAD PARA UN FIN DETERMINADO Y AUSENCIA DE INFRACCIÓN DE DERECHOS DE TERCEROS. EN NINGÚN CASO LOS AUTORES O TITULARES DE LOS DERECHOS DE AUTOR RESPONDERÁN POR RECLAMACIONES, DAÑOS U OTRAS OBLIGACIONES QUE SE DERIVEN DEL SOFTWARE, DE SU USO O DE CUALQUIER OTRA OPERACIÓN CON ÉL, O QUE GUARDEN RELACIÓN CON ESTOS, YA SEA POR VÍA CONTRACTUAL, EXTRACONTRACTUAL O DE CUALQUIER OTRA ÍNDOLE.

</details>
