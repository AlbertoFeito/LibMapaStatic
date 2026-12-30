# traza_altura

Ejemplo de la **traza con color por altura** (`MapTarget::trailAltitudeScale`,
`MapWidget::setTargetTrailAltitudeScale`). Sirve para ver a ojo lo que los tests comprueban solos.

```
traza_altura [paquete de datos]          (por defecto: <exe>/datos)
traza_altura <paquete> --comprobar       sin ventana; sale con 0 si todo está bien
traza_altura <paquete> --captura=img.png abre, guarda una imagen y sale
```

Se compila como los demás ejemplos, contra libmapa **instalada**
(`cmake -S examples -B build-examples -DCMAKE_PREFIX_PATH=<prefijo>`, o `traza_altura.pro`).
No guarda nada (`autosaveFeatures = false`).

## Qué hay en el mapa

- Un **AVIÓN** que da vueltas de 9 km de radio, subiendo y bajando entre unos 100 y 8900 m.
- Un **DRON** que hace círculos de 1,5 km al suroeste, entre 5 y 145 m.
- Un **BARCO** que va hacia el este **sin altura**: con escala o sin ella, su traza es de un solo
  color (un tramo sin altura cae al color único del objetivo).

## Qué probar

1. **Escala → Ninguna**: la traza de siempre, de un color por objetivo.
2. **Aviación (5 bandas)**: verde < 1000 m, amarillo hasta 3000, naranja hasta 6000, rojo hasta 9000
   y morado por encima. La traza del avión cambia de color según sube y baja. La del dron se queda
   verde (siempre < 1000 m) y la del barco no cambia.
3. **Dron (3 bandas, 0-150 m)**: azul, cian y magenta para el dron; el avión casi siempre queda
   **fuera** de las bandas y su traza vuelve a su color único.
4. **Fuera de rango**: una banda a 20-30 km que nadie alcanza: todo vuelve al color único.
5. **Cambio de pantalla (ida y vuelta)**: hace la foto de `targets()` y `targetHistory()`, borra y
   vuelve a cargar con `setTargets()`. La traza sale **rehecha desde el historial** y conserva sus
   colores, porque el historial guarda la altura.

## Cómo se usa en una app

```cpp
// La escala es DATO de la app: bandas en METROS, con el color (y el alfa) que quiera.
AltitudeColorScale escala;
escala.bands = { { 0.0, 1000.0, QColor(0, 200, 0) },
                 { 1000.0, 3000.0, QColor(255, 220, 0) },
                 { 3000.0, std::numeric_limits<double>::infinity(), QColor(220, 0, 0) } };
mapa->setTargetTrailAltitudeScale(id, escala);

// La altura viaja en la posición (metros): sin ella, el tramo va con el color del objetivo.
QGeoCoordinate p(lat, lon, alturaMetros);
mapa->updateTarget(id, p, rumbo, hora);

mapa->clearTargetTrailAltitudeScale(id);   // vuelve a la global o, si no hay, a un solo color
mapa->setDefaultTargetTrailAltitudeScale(escala);   // la misma para todos los que no fijaron la suya
```

Si la fuente da la altura en pies, conviértela a metros (× 0,3048) antes de pasarla, y define las
bandas también en metros.

Cada tramo entre dos posiciones toma la banda de su altura **media**; los tramos seguidos de la
misma banda salen en una sola línea. Grosor y decimación son los de la traza de siempre.

## Traza por puntos y minutos

Las dos casillas de «Traza del avión» usan:

```cpp
mapa->setTargetTrailStyle(id, TargetTrailStyle::Points);   // un punto por posición recibida
mapa->setTargetTrailMinuteMarks(id, true);                 // «34», «35»... y «13:00» al cambiar de hora
```

El reloj simulado corre deprisa (2 s por paso) para que pasen minutos.
