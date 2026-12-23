## Thickr — Unison Engine

Efecto de unison para **cualquier audio**: hasta 16 voces con desafinado exacto en cents, control de fase y graves en mono.

### Descargas
- **Thickr-Windows-VST3-x64.zip**: FL Studio y cualquier DAW de Windows con VST3. Instrucciones en `LEEME.txt`.
- **Thickr-macOS-VST3-AU.zip**: macOS (Apple Silicon e Intel).

### Instalación en Windows
1. Descomprime y copia `Thickr.vst3` a `C:\Program Files\Common Files\VST3\`
2. FL Studio → *Options → Manage plugins → Find installed plugins*
3. Cárgalo como efecto en el Mixer.

### Validación
- pluginval en nivel estricto 10 sin errores (Windows y macOS), auval superado en macOS.
- Precisión del desafinado mejor que ±0,1 cent; latencia 0; ~0,4 % de un núcleo con 16 voces a 48 kHz.
