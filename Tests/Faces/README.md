# Las piezas realistas de las caras de los efectos

`Resources/Faces/*.png` (la tierra, el topo y los mandos) no son fotos ni dibujos: las calcula `render.cpp`, que traza la
luz de un estudio sobre formas matemáticas. Así son nuestras, y se pueden rehacer con otro tamaño, otra luz u otro material.

Compilar (consola de Visual Studio) y calcular una pieza:

    cl /O2 /fp:fast /arch:AVX2 /std:c++17 /EHsc /utf-8 render.cpp
    render mando_piedra 240 240 400 pieza.raw
    py topng.py 240 240 pieza.raw mando_piedra.png sombra

| Pieza | Tamaño | Muestras | Modo de topng |
|---|---|---|---|
| `tierra` | 1200 × 460 | 40 | `opaca` |
| `topo1` a `topo5` (la pala, en cinco posturas) | 380 × 190 | 160 | (ninguno) |
| `mando_piedra` | 240 × 240 | 400 | `sombra` |
| `mando_baquelita` | 360 × 360 | 500 | `sombra` |
| `mando_acero`, `mando_marfil`, `mando_negro` | 240 × 240 | 420 | `sombra` |
| `mando_mate` | 240 × 240 | 400 | `sombra` |
| `mando_blanco`, `mando_azul`, `mando_bronce` | 240 × 240 | 260 | `sombra` |
| `mando_grafito` | 400 × 400 | 260 | `sombra` |

Usa 10 hilos. La tierra es la que más tarda (unos tres minutos en el PC de Alberto).
El esmalte y la ventana de Saturator y el lago de Horizon los calcula Valley al abrir el panel (`Source/UI/Faces/`).
