# BAGGI DRUMS

Plugin VST3 (y Standalone) hecho con JUCE 8 / C++17. Arrastras una cancion completa a la ventana y:

1. Detecta **tempo** (con fase de rejilla) y **tonalidad** (Krumhansl-Schmuckler sobre la parte armonica).
2. Detecta cada golpe y lo clasifica en **KICK / SNARE / CLAP / HAT / PERC**.
3. **Clona** cada instrumento: elige los mejores golpes (limpios, aislados, tipicos), los alinea por correlacion
   cruzada, iguala niveles y hace un promedio recortado. La musica de fondo no es coherente entre golpes y se cancela.
4. Acaba el one-shot: DC exacto, inicio en cruce por cero, fades de coseno, normalizado por **true peak**.
5. Genera un **.mid** con el patron (960 PPQ, canal 10, tempo y tonalidad incluidos).

Clic en una tarjeta = escuchar. Arrastrar la tarjeta = soltar el .wav en el DAW. Arrastrar la barra inferior = soltar el .mid en el piano roll.

## Compilar

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
Requisitos: CMake 3.22+, compilador C++17 (Visual Studio 2022 en Windows), conexion a internet la primera vez (descarga JUCE).
El VST3 queda en `build/BaggiDrums_artefacts/Release/VST3/`. Copialo a `C:\Program Files\Common Files\VST3`.

## Calidad / matematica

- Proceso lineal en float/double, **sin remuestreo** y sin no-linealidades -> no introduce aliasing.
- Exporta **WAV 32-bit float** (sin cuantizacion). True peak con sobremuestreo 4x, techo ajustable.
- Escala de la FFT inversa calibrada en tiempo de ejecucion (no se asume el backend).
- El kick no pasa por HPSS (su cola senoidal se perderia); el resto usa una sola mascara estereo (imagen intacta).

## Interfaz (estilo GRAVITY)

- **Pestañas** KICK / SNARE / CLAP / HAT / PERC con el numero de golpes encontrados.
- **Pantalla grande**: suelta la cancion (o clic para elegir archivo). Despues muestra la onda del one-shot:
  clic = escuchar, **arrastrar la onda = soltar el .wav en la Playlist**. Las dos asas recortan inicio y final
  (la diagonal marca el fade final; la etiqueta indica los ms).
- **GOLPE < 2/5 >**: cambia entre los mejores golpes encontrados de ese instrumento.
- **CLEAN**: 0 % = golpe tal cual esta en la mezcla, 100 % = clon promediado + limpieza HPSS.
- **ARRASTRAR A FL**: arrastra el one-shot actual (.wav 32-bit float) al DAW.
- Opciones extra: SENSIBILIDAD, PROMEDIO, TECHO (true peak), FADE FINAL, TEMPO (con /2 y x2), CUANTIZAR + rejilla,
  TONO detectado, RE-ANALIZAR y **ARRASTRAR MIDI** (patron de bateria al piano roll).
- Reescalable (arrastra la esquina; relacion 3:2).
- 7 temas, boton arriba a la derecha (muestra el siguiente): NEGRO, CLARO, PLOMO, LILA (solidos) y VOLT, SUNSET, OCEAN (tricolor).
- **Doble clic** en cualquier slider o en su pastilla de valor -> escribes el valor y Enter (Esc cancela).
- SENSIBILIDAD y PROMEDIO se aplican al pulsar RE-ANALIZAR; el resto actua al instante.

## Limites honestos (leer)

- Sacar one-shots de una mezcla completa nunca es 100 % perfecto: lo que suena a la vez que el golpe (bajo, voces)
  puede quedar como residuo. El promedio de varios golpes reduce mucho eso, pero el mejor resultado se logra con un
  separador de stems. En `Analyser::stemSeparator` hay un gancho listo para enchufar **Demucs (htdemucs, stem "drums")
  via ONNX Runtime** antes del analisis.
- La clasificacion usa reglas espectrales (funcion `classify` en `Analyser.h`). Es un buen punto de partida, pero
  conviene calibrar los umbrales con tus generos, o sustituirla por un clasificador entrenado.
- El tempo puede salir a la mitad o al doble: usa los botones `/2` y `x2` (el MIDI se regenera al arrastrarlo).
- Este codigo se escribio sin poder compilarlo en el entorno de creacion: es posible que haya que corregir algun
  detalle de compilacion en la primera build.
