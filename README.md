# libmapa

[![CI](https://github.com/AlbertoFeito/LibMapaStatic/actions/workflows/ci.yml/badge.svg)](https://github.com/AlbertoFeito/LibMapaStatic/actions/workflows/ci.yml)

Librería Qt que dibuja mapas de teselas guardadas en SQLite, embebible como un
`QWidget` corriente. Refactorización de **LibMapaStatic**, la librería de mapas
de EstacionTerrena3.

Alterna entre cartografía **OSM** y **satelital** en caliente, lee las teselas
en un hilo aparte y rellena los huecos con teselas de nivel superior escaladas.

- Qt 5.14 / 5.15 / 6.x, MinGW / MSVC / GCC
- QCustomPlot como motor de dibujo, encapsulado: **no aparece en la cabecera pública**
- **Sin conexión**: todos los datos (teselas, elevación, capas fijas) van en un **paquete de datos** local, una carpeta con su manifiesto `mapa.json`. Internet solo se usa en las herramientas que preparan ese paquete
- 33 tests (30 sin QCustomPlot), sin avisos del compilador con `-Wall -Wextra -Wconversion -Wold-style-cast`
- Descarga las teselas que faltan de una fuente XYZ sin clave (`fill_tiles` / `fill_map`), reanudable, en paralelo, por rectángulo o polígono y con estimación de tamaño
- Elevación del terreno desde ficheros SRTM `.hgt`, una base de datos `.sqlitedb` empaquetable **o GeoTIFF** (un fichero o una carpeta; cota bajo el cursor en `fill_map`)
- Entidades (puntos/líneas/polígonos) con **persistencia automática**: `MapConfig.featuresDbFile` guarda lo dibujado y lo recarga al abrir (con un paquete y sin `featuresDbFile` se usa el del paquete). Para **guardado explícito** (cargar/guardar solo a mano), `MapConfig.autosaveFeatures = false`
- **Etiquetas ancladas y movibles**: el rótulo de una entidad, de un objetivo o de una **marcación** puede desplazarse (`setFeatureLabelOffset` / `setTargetLabelOffset` / `setBearingLabelOffset`, o arrastrándolo con el ratón), queda unido a su punto por una línea guía y, al ser relativo, lo sigue cuando se mueve; se localiza aparte con `featureLabelAt` / `targetLabelAt` / `bearingLabelAt` (hasta 3 líneas, por `\n`). Los rótulos de entidades, anillos y marcaciones se pintan en una capa propia **por encima** de todo: ni un anillo ni una línea de marcación tapan el nombre de una zona
- **Seguimiento de objetivos móviles** en tiempo real, **agnóstico del dominio**: cada objetivo lleva `kind` y un juego de `attributes` libres (AIS, ADS-B, telemetría…) que la app rellena y la librería no interpreta → vale igual para seguimiento naval, aéreo o de UAVs. **Simbología por hooks**: la app registra su juego de iconos (`setTargetSymbolProvider`) y la librería los coloca y los gira por el rumbo. **Escala a miles** (ADS-B regional) con culling por vista, nivel de detalle (presupuesto de etiquetas/trazas), declutter de etiquetas y decimación de traza
- **Un objetivo a la medida**: `setTargetVisible` lo oculta sin borrarlo, con sus anillos, marcaciones y sectores (sigue en zonas, alertas e historial), `setTargetTrailLengthFor` le da su propia longitud de traza (se reconstruye desde el historial al ampliarla), `setTargetLabelHaloColor` le cambia el halo del rótulo (un objetivo blanco se lee con halo oscuro; `setDefaultTargetLabelHaloColor` fija el de todos los que no tienen el suyo) y `removeTargetAttribute` quita un dato. Para **cambiar de pantalla** de objetivos sin perder trayectorias ni repetir alarmas: [`docs/CAMBIO_DE_PANTALLA.md`](docs/CAMBIO_DE_PANTALLA.md).
- **Historial completo de cada objetivo**: además de la traza corta que se dibuja, se guarda todo su recorrido con hora desde que se vio por primera vez (`targetHistory`, `targetOrigin`); al seleccionarlo se dibuja entero desde el origen
- **Alertas de zona**: cualquier polígono puede vigilarse (`watchZone`) y la librería avisa cuando un objetivo móvil o una entidad punto entra o sale (`targetEnteredZone` / `featureEnteredZone`…) y resalta en el mapa la zona ocupada
- **Agrupar objetivos** (`setTargetClustering`): al alejar el zoom, los objetivos amontonados se dibujan como un círculo con su número; pinchar uno emite `targetClusterClicked` con sus ids (la demo amplía)
- **Filtro de objetivos** (`setTargetFilter`): mostrar solo los de ciertos tipos, velocidades o dentro de zonas vigiladas (o con un criterio propio de la app); el resto se oculta o se atenúa sin dejar de existir
- **Alertas de proximidad (CPA/TCPA)**: `setProximityAlert(distancia, horizonte)` avisa cuando dos objetivos van a pasar demasiado cerca (`proximityAlertRaised` / `proximityAlertCleared`) y dibuja por dónde se cruzan («CPA 0.30 NM en 4 min»). La velocidad se estima por la traza o la da la app (`setTargetVelocity`, p. ej. SOG/COG del AIS); `computeCpa` y `targetCpa` sirven para cálculos sueltos
- **Anillos de distancia y marcaciones**: `addRangeRings` pone anillos geodésicos (con radiales opcionales) alrededor de un objetivo o de una entidad punto (un radar, un observador colocado en el mapa), a los que siguen; con `spacingMeters = 0` la separación se ajusta sola al zoom (valores redondos: 2.5 km, 10 NM…); `addBearingLine` traza una línea con rumbo y distancia («045° · 5.2 NM») entre objetivos, puntos del mapa (`fromFeature`/`toFeature`) o coordenadas, que se recalcula al moverse
- **Menú del clic derecho según lo que haya debajo**: `contextMenuRequested(MapHit, pos)` dice si bajo el cursor hay un objetivo, un grupo, una entidad, unos anillos o una marcación (y la coordenada); `hitTest(pixel)` da lo mismo a demanda. La librería no impone menú: la demo monta uno por cada caso (centrar, anillos, marcación, CPA, filtrar por tipo, exportar GPX, editar, vigilar como zona, medir, copiar coordenadas…)
- **Reproducción de historiales** (`TrackPlayer`): vuelve a ver cómo se movieron los objetivos de un GPX exportado, con play/pausa, ir a una hora y velocidad (×1…×1800). Cada pista es un objetivo del mapa mientras existió, así que funcionan su traza, su origen, las alertas de zona y CPA y los anillos; las rutas completas se ven con su inicio y su fin
- **Inicio y fin de rutas**: las rutas y tracks leídos de GPX (p. ej. un historial exportado) marcan su primer punto (verde) y el último (rojo), y la línea seleccionada los rotula con su hora (`setRouteEndpoints`)
- **Escala gráfica y cuadrícula de coordenadas**: `setScaleBarVisible` (metros/km o millas náuticas) y `setGraticuleVisible` (meridianos y paralelos rotulados, con paso automático según el zoom: 1°, 30', 5', 30"…)
- **Coordenadas UTM y MGRS** (`Coordinates.h`): conversión y formato en decimal, GMS, UTM y MGRS (al milímetro frente a PROJ), lectura de lo que escribe una persona en cualquiera de ellos, y cuadrícula UTM (`setGraticuleMode`)
- **Intercambio GeoJSON / KML / GPX**: `importVectorFile` trae entidades de QGIS, Google Earth o un GPS como capa (con nombre, atributos y estilo) y `exportVectorFile` las saca en el formato que diga la extensión. El historial de los objetivos sale a **GPX con la hora de cada punto** (`exportTargetHistory`, releíble con `parseGpxTracks`)
- **Exportar la vista** a imagen o PDF (`exportView`, `renderImage`): el mapa tal cual se ve, con título, pie (extensión, fecha UTC, atribución) y, en PDF, vectorial y con la escala de impresión 1:N
- **MBTiles vectoriales (pbf / Mapbox Vector Tile)**: un `.mbtiles` de OpenMapTiles (como el de Cuba, z0-16) entra como capa base igual que uno ráster —por `datasets.json`, `mapa.json` o `addBaseLayer`—, sin conexión y sin dependencias nuevas. La librería decodifica cada tesela (gzip con miniz, protobuf propio) y la **pinta con un estilo** en el hilo de carga, en paralelo; caché, respaldo, cobertura y cambio de capa no notan la diferencia. Trae un estilo para el esquema OpenMapTiles (agua, usos del suelo, edificios, vías por categoría, límites, nombres de lugares) y admite uno propio en JSON (`"vectorStyle"`). Ver «MBTiles vectoriales» más abajo
- **Mapa híbrido**: el MBTiles vectorial también va **encima de cualquier capa base** (satélite, relieve, OSM ráster) como overlay transparente, con nombres de calles, carreteras, lugares y límites en blanco con halo (`setVectorOverlay`, o `"vectorOverlay"` en `mapa.json`). Sus capas (carreteras, nombres de calles, lugares, cimas, límites) se encienden y apagan una a una, igual que las de una base vectorial. Los nombres de calles van a lo largo de cada calle
- **Añadir una capa base en caliente**: `MapWidget::addBaseLayer(fichero)` mete un `.mbtiles` o una base de teselas `.sqlitedb` como capa nueva con el mapa ya abierto (sin editar `datasets.json` ni reiniciar), y devuelve su id para activarla con `setBaseLayerId`. Detecta sola el esquema y el zoom, como `probe_db`. La demo lo trae en **Datos → Añadir capa base (teselas)…**
- **Búsqueda de lugares sin conexión**: `searchPlaces("guantanamo")` devuelve ciudades, pueblos, aeropuertos, bahías, cabos, picos… ordenados (los que empiezan por lo escrito, y la ciudad antes que la aldea), sin distinguir tildes ni mayúsculas; `goToPlace` centra el mapa con el zoom que corresponde al tipo. El índice es un `lugares.sqlitedb` (`"places"` en `mapa.json` o `MapConfig::placesDbFile`) que genera `osm_lugares_a_sqlitedb.py` desde un export de OpenStreetMap. La demo lo usa en un campo de la barra (Ctrl+K), que también busca **sitios** (ver abajo)
- **Medir superficie en pantalla** (`MapTool::MeasureArea`): se marca un polígono clic a clic y la superficie y el perímetro salen en vivo junto al cursor; al cerrarlo, `areaMeasured` da la medida
- **Consultar una zona**: `targetsInArea` / `featuresInArea` dicen qué hay dentro de cualquier polígono (p. ej. el marcado con `SelectArea` / `SelectPolygon`), y `polygonArea` / `pathLength` dan su superficie y perímetro sobre el elipsoide

## Uso

```cpp
#include <libmapa/MapWidget.h>

libmapa::MapConfig cfg;
cfg.dataDir = QCoreApplication::applicationDirPath() + "/datos";   // carpeta con mapa.json

auto *mapa = new libmapa::MapWidget(cfg, this);
ui->contenedor->layout()->addWidget(mapa);

connect(botonSatelital, &QPushButton::clicked, mapa, [mapa]{
    mapa->setBaseLayerId("satelital");
});

connect(mapa, &libmapa::MapWidget::mouseMoved,
        this, [](const QGeoCoordinate &p){ /* ... */ });

mapa->setScaleBarVisible(true);                            // escala abajo a la izquierda
mapa->setScaleBarUnits(libmapa::ScaleUnits::Nautical);     // o Metric (por defecto)
mapa->setGraticuleVisible(true);                           // meridianos y paralelos rotulados

mapa->setGraticuleMode(libmapa::GraticuleMode::Utm);       // o cuadrícula UTM
QString mgrs = libmapa::formatCoordinate(p, libmapa::CoordinateFormat::MGRS);  // "17Q LF 60056 56750"
QGeoCoordinate c = libmapa::parseCoordinate("17Q 360057 2556751");            // cualquier formato

mapa->importVectorFile("zonas.kml", "zonas");              // GeoJSON / KML / GPX como capa
mapa->exportVectorFile("zonas.geojson", "zonas");          // formato según la extensión
mapa->exportTargetHistory("historial.gpx");                // recorridos con hora, todos los objetivos

libmapa::MapExportOptions o;                               // la vista tal cual se ve
o.title = "Sector norte";
o.attribution = "Imagen: Esri";
mapa->exportView("sector.pdf", o);                         // o .png / .jpg (o.imageScale = 2)
```

Con esa línea de `dataDir` salen las capas base, la elevación, las capas fijas,
la BD de entidades del usuario y el punto de arranque. Lo que se rellene a mano
en `MapConfig` (`initialZoom`, `elevationDbFile`…) **manda sobre el paquete**.
La configuración clásica con `datasetsFile` sigue funcionando.

## Ratón y teclado

| Gesto | Efecto |
|---|---|
| Arrastrar / botón central | desplazar (el central, con cualquier herramienta) |
| Rueda | zoom hacia el cursor (los toques finos se acumulan) |
| Doble clic en vacío | acercar un nivel |
| Clic sobre un elemento | selecciona y emite `elementClicked` (la demo muestra una **tarjeta** con sus datos y acciones) |
| Clic derecho | menú contextual (`contextMenuRequested`); cancela una medida a medias |
| Edit: arrastrar tirador / Ctrl+clic | mover vértice (margen de 4 px) / añadir vértice |
| Esc, Intro, Retroceso, Supr, flechas, +/− | cancelar, terminar, quitar vértice, borrar, mover, zoom |

La demo recoge todo en Ayuda → «Ratón y teclado…».

## Seguimiento de objetivos móviles

La librería **representa** objetos móviles sobre el mapa (naval, aéreo, UAVs…) y
es **agnóstica del dominio**: no sabe de protocolos ni de dónde vienen los datos.
Tu aplicación conecta a su fuente (AIS, ADS-B, MAVLink…) y le va diciendo dónde
está cada objetivo; los **comandos y el control** (p. ej. a un UAV) son de la
app, no de la librería.

```cpp
// 1) Tu juego de iconos: la librería lo coloca y lo gira por el rumbo.
mapa->setTargetSymbolProvider([&](const libmapa::MapTarget &t) {
    libmapa::TargetSymbol s;
    if (t.kind == "buque")         s.icon = iconoBuque;
    else if (t.kind == "aeronave") s.icon = iconoAvion;
    else if (t.kind == "uav")                       // icono por ESTADO:
        s.icon = t.attributes["bateria"].toInt() < 20 ? iconoUavAlerta : iconoUav;
    s.rotateWithHeading = true;                     // icono nulo => galón por defecto
    return s;
});
mapa->setTargetDetailBudget(200, 600);              // a miles, ralea etiquetas/trazas

// 2) Alta de un objetivo con sus datos de dominio (la librería no los interpreta).
libmapa::MapTarget t;
t.position = QGeoCoordinate(23.1, -82.3);
t.headingDeg = 270;
t.kind = "buque";
t.attributes["mmsi"] = "224123000";
qint64 id = mapa->addTarget(t);

// 3) Desde tu feed, vía rápida de tiempo real (entra en la traza y en el historial;
//    la hora es opcional, p. ej. la del mensaje AIS):
mapa->updateTarget(id, nuevaPos, nuevoRumbo, horaDelMensaje);

// 4) Alertas de proximidad: avisa si dos objetivos pasarán a menos de 1 NM
//    en los próximos 10 min (y dibuja dónde):
mapa->setProximityAlert(1852.0, 600.0);
mapa->setTargetVelocity(id, libmapa::knotsToMetersPerSecond(sog), cog);  // opcional
connect(mapa, &libmapa::MapWidget::proximityAlertRaised, this,
        [](qint64 a, qint64 b, double cpaMetros, double tcpaSeg) { /* aviso */ });

// 5) Anillos de 1 NM que siguen al objetivo, y marcación hasta otro:
libmapa::RangeRings anillos;  anillos.targetId = id;  anillos.spokeEveryDeg = 30;
mapa->addRangeRings(anillos);
libmapa::BearingLine ebl;  ebl.fromTarget = id;  ebl.toTarget = otro;
mapa->addBearingLine(ebl);                     // "202° · 26.7 NM", se actualiza sola

// 6) Reproducir un historial exportado (a 60x: un minuto por segundo):
auto *player = new libmapa::TrackPlayer(mapa, this);
player->loadFile("historial.gpx");
player->setRoutesVisible(true);                // rutas completas con inicio y fin
player->play();                                // timeChanged(hora), finished()
player->clear();                               // salir: quita sus objetivos y rutas (cleared())

// 7) Recorrido completo y origen (donde y cuando se vio por primera vez):
auto origen = mapa->targetOrigin(id);          // origen.position, origen.time
auto recorrido = mapa->targetHistory(id);      // todo, hasta que se borre el objetivo
mapa->setTargetAttribute(id, "velocidad", 12.4);
```

Escala a **miles** de objetivos (culling por vista, nivel de detalle y declutter
de etiquetas). La app de ejemplo `demo` lo demuestra: su botón de simulación
mueve buques, aeronaves y UAVs con su icono orientado al rumbo.

**Clic en un objetivo → sus datos.** Sin herramienta activa, pulsar sobre un
objetivo lo resalta y emite `targetClicked(id, pos)`; desde ahí lees sus
`attributes`. También a mano: `targetAt(pixel)` da el objetivo bajo un punto y
`setSelectedTarget(id)` lo resalta y `clearSelectedTarget()` lo suelta (con la señal
`targetSelectionChanged`). El **formulario** de un objetivo es aparte: se arrastra con el
botón que elija la app (`setTargetLabelDragButton`, izquierdo por defecto; con el derecho
no abre el menú contextual), se marca con un recuadro solo mientras se arrastra
(`targetLabelSelected`) y **no** selecciona el objetivo.

```cpp
connect(mapa, &libmapa::MapWidget::targetClicked, this, [=](qint64 id, auto){
    auto t = mapa->target(id);                 // t->kind, t->attributes...
    panel->mostrar(t->attributes);
});
```

**Alertas de zona.** Un polígono cualquiera (dibujado o cargado) se vigila con
`watchZone(id)`: la librería avisa cuando un objetivo entra o sale. Al empezar a
vigilar avisa de los que ya están dentro; si la zona se edita (vértices, arrastre,
deshacer) se reevalúa. Borrar un objetivo o la zona no cuenta como «salir». La
vigilancia no se guarda con las entidades: vuelve a pedirla al cargar.

```cpp
for (const auto &f : mapa->featuresOfType("zona_prohibida"))
    mapa->watchZone(f.id);

connect(mapa, &libmapa::MapWidget::targetEnteredZone, this, [=](qint64 obj, qint64 zona){
    alarma->disparar(mapa->target(obj)->attributes["mmsi"], zona);
});
// En cualquier momento: mapa->targetsInZone(zona), mapa->zonesOfTarget(obj)
```

## El paquete de datos

Una carpeta con todo lo que el mapa necesita sin conexión y un manifiesto
`mapa.json` con **rutas relativas** a esa carpeta: se copia tal cual a otro PC
o junto a la aplicación. Plantilla: [`mapa.example.json`](mapa.example.json).

```json
{
  "format": "libmapa-package", "version": 2,
  "package":  { "id": "cuba", "name": "Cuba", "dataVersion": "2026.10",
                "bounds": { "north": 23.3, "west": -85.0, "south": 19.7, "east": -74.0 },
                "attribution": "© colaboradores de OpenStreetMap · …" },
  "start":    { "layer": "osm", "center": [21.5, -79.5], "zoom": 7 },
  "datasets": [ { "id": "osm", "filePath": "Cuba_OSM_CID3.sqlitedb", … }, … ],
  "elevation":{ "file": "cuba_dem.sqlitedb" },
  "places":   { "file": "lugares.sqlitedb" },
  "overlays": [ { "id": "aguas", "file": "Aguas.geo", "style": { "lineColor": "#1565c0" } },
                { "id": "curvas", "name": "Curvas de nivel", "file": "curvas.sqlitedb", "zOrder": 20 } ],
  "features": { "file": "entidades.db", "seed": "entidades_iniciales.db" }
}
```

| Bloque | Para qué |
|---|---|
| `package` | Qué es: id, nombre, versión de los datos, zona y **atribución** (`MapWidget::packageInfo()`) |
| `start` | Capa, centro y zoom de arranque |
| `datasets` | Las capas base, igual que en `datasets.json` (los campos omitidos toman su valor por defecto) |
| `elevation` | `"file"` (BD `.sqlitedb`) o `"dir"` (carpeta de `.hgt`) |
| `places` | Índice de búsqueda de lugares (`lugares.sqlitedb`, ver `osm_lugares_a_sqlitedb.py`): `MapWidget::searchPlaces` / `goToPlace` |
| `overlays` | Capas vectoriales **fijas** (decoración de fondo): un `.geo` con `style` (un trazado), o una BD de entidades `.sqlitedb` (p. ej. las **curvas de nivel** de `dem_to_contours`), que conserva el estilo/etiqueta/cota por entidad. **Arrancan ocultas y no seleccionables** (un polígono grande, como una provincia, se llevaba el clic de las rutas y los puntos de encima): la app las enciende con `setFeatureLayerVisible`, o el `mapa.json` con **`"visible": true`** y **`"selectable": true`** en el overlay (`setFeatureLayerSelectable` en caliente). `featureAt` sigue viéndolas para un tooltip o una lectura de cota. `zOrder` ordena el pintado; **`minZoom`/`maxZoom`** limitan el zoom en que se dibuja. Se cargan al abrir, bloqueadas, y **no** se guardan con las del usuario |
| `features` | BD de entidades del usuario. Una ruta relativa va a la carpeta de datos de la aplicación (`AppData/<app>/<package.id>/`), **no** a la del paquete, que puede ser de solo lectura. `seed` se copia ahí la primera vez |

Un fichero que falte (una capa, la elevación) no impide abrir el resto. Al
abrir, el widget hace una **comprobación rápida** (milisegundos) de lo que
dejaría el mapa en blanco sin explicación —un fichero que falta, una base que
no abre, imágenes que no se pueden decodificar porque falta el plugin de Qt— y
lo deja en `MapWidget::dataWarnings()` para que la app avise.

**Antes de distribuir**, `check_data` revisa el paquete entero: ficheros,
apertura, decodificación, zona y atribución, rutas fuera de la carpeta, y la
**cobertura por zoom** dentro de la zona. Sale con 1 si hay errores, para
usarlo en un script:

```bash
check_data Recursos              # informe completo (~0,2 s con 7 GB de datos)
check_data Recursos --quick      # sin cobertura por zoom
check_data Recursos --strict     # también falla con avisos
```

`probe_db --package` genera el manifiesto de partida:

```bash
probe_db --package --out Recursos/mapa.json --ref-bbox 23.3,-85.0,19.7,-74.0 \
         --id osm --file Recursos/Cuba_OSM_CID3.sqlitedb --name "Open Street Map" \
         --id satelital --file Recursos/Cuba_Satelital_CID3.sqlitedb --name "Satelital" \
         --dem Recursos/cuba_dem.sqlitedb --overlay Recursos/Aguas.geo
```

## Compilar

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/ruta/a/Qt
cmake --build build -j4
cd build && ctest
```

En Qt Creator basta con abrir el `CMakeLists.txt`.

### Usarla desde otra aplicación

> Comandos con las rutas reales del PC de desarrollo: [`docs/MIS_RUTAS.md`](docs/MIS_RUTAS.md).
>
> **Guía paso a paso, sin conocimientos previos:
> [`docs/DESPLIEGUE.md`](docs/DESPLIEGUE.md)**: compilar la librería,
> integrarla en una app qmake y llevarla a otro PC, con Qt 6 o con Qt 5.14.

**Con qmake (Qt 5.14 / 5.15 / 6.x, sin CMake):** `qmake/libmapa/libmapa.pro`
compila la librería (Release y Debug) y `make install` la deja en
`C:/libmapa/qt5` o `C:/libmapa/qt6` según el Qt. En el `.pro` de la app basta
una línea, que además elige la instalación del Qt del kit:

```qmake
include(C:/libmapa/qt$${QT_MAJOR_VERSION}/libmapa.pri)
```

`libmapa.pri` se para con un mensaje claro si la app y la librería son de Qt
distintos. Plantilla: [`examples/app_minima/app_minima.pro`](examples/app_minima/app_minima.pro).

**Con CMake:**

```bash
cmake --install build --prefix C:/libmapa
```

Instala las dos bibliotecas (estáticas: no hay DLL propia que repartir), las
cabeceras públicas, la configuración de CMake y las herramientas. En la app:

```cmake
find_package(libmapa REQUIRED)        # -DCMAKE_PREFIX_PATH="C:/libmapa;C:/Qt/6.11.2/mingw_64"
target_link_libraries(miapp PRIVATE libmapa::widget)
```

[`examples/app_minima`](examples/app_minima) es la plantilla completa: una app
que solo usa `MapConfig::dataDir`. Con `add_subdirectory` también valen los
nombres `libmapa::core` / `libmapa::widget`.
Todos los ejemplos juntos: `cmake -S examples -B build-examples -DCMAKE_PREFIX_PATH=<prefijo>` (o `examples/examples.pro` con qmake); `herramientas/probar_instalacion.sh <prefijo>` comprueba la instalación de punta a punta y es lo que corre CI.
[`examples/visor_gpx`](examples/visor_gpx) es un visor de rutas GPX/KML/GeoJSON (~400 líneas): encuadre, inicio y fin, perfil de elevación, reproducción con horas y exportación a PDF.
[`examples/editor_rutas`](examples/editor_rutas) es su complemento (~385 líneas): dibujar rutas con el ratón, editar vértices, deshacer y guardar a GPX/KML/GeoJSON con aviso de cambios sin guardar.
[`examples/buscador_lugares`](examples/buscador_lugares) busca sitios por nombre o por coordenada (UTM, MGRS...) sin internet y copia la coordenada bajo el cursor (~295 líneas).
[`examples/medidor_campo`](examples/medidor_campo) mide distancias con su rumbo y superficies con su perímetro, las deja dibujadas, las lista con totales, cambia de unidades al vuelo y copia la tabla (~545 líneas).
[`examples/monitor_trafico`](examples/monitor_trafico) sigue contactos (buques y aeronaves) en tiempo real: tabla viva con CPA/TCPA, contactos perdidos, alertas, selección enlazada con el mapa y un glosario de términos en la propia interfaz (~870 líneas).
[`examples/vigilancia_zonas`](examples/vigilancia_zonas) vigila zonas dibujadas con el ratón: reglas de aviso (al entrar, al salir, permanencia máxima), historial de eventos con exportación a CSV, guardar y abrir las zonas (GeoJSON) y glosario en la interfaz (~1220 líneas).
[`examples/analisis_terreno`](examples/analisis_terreno) analiza el relieve: línea de vista entre dos puntos arrastrables con su perfil y la curvatura de la Tierra, altura de antena necesaria, zona visible desde un punto (viewshed), ángulos de cierre (a lo largo del perfil y en los 360°), los 10 picos más altos alrededor de A, coordenadas de A y B escritas a mano, mar a nivel 0, relieve sombreado y glosario, con un terreno de demostración incluido (~2000 líneas).
[`examples/rutas_tierra`](examples/rutas_tierra) prueba las **rutas por tierra** sin conexión: dos clics (o arrastrar los marcadores A y B) y calcula la ruta más rápida en coche por la red vial del MBTiles vectorial, la pinta por tramos (asfalto en azul, **caminos de tierra en marrón y discontinuos**), da el reparto por tipo de vía y el aviso de cuánta tierra lleva, dibuja el **alcance máximo de B** desde A (`MapWidget::routeReach`) y la guarda a GPX/KML/GeoJSON; trae su **propia red de demostración** (un pueblo a cada lado, un camino de tierra, una calle que da la vuelta y una finca al final de un ramal) para probarla sin datos (~700 líneas).
[`examples/laboratorio_rotulos`](examples/laboratorio_rotulos) es un **banco de pruebas de los rótulos y de la escala polar**: un panel cambia en vivo el lado donde cuelga el nombre de una entidad (`LabelAnchor`) y su fuente, el **formulario de los objetivos** (colores por segmento, colocación colgada de la esquina, fuente monoespaciada, ancho y columnas, offset por defecto, color de selección, arrastre con cancelación al soltar fuera) y una escala de 300 o 600 km con 60 anillos y 36 radiales en un solo `RangeRings`, con énfasis (~430 líneas).

[`examples/laboratorio_anillos`](examples/laboratorio_anillos) es un **banco de pruebas de los anillos de distancia**. Arranca con el mapa de **costas** y quita el overlay híbrido. También prueba la **escala polar de 300 y 600 km** (hasta 100 anillos con énfasis), los **rótulos de entidades** (lado y fuente) el **formulario de objetivos** arrastrable con colores por segmento, **círculos y sectores geodésicos** (`GeometryKind::Circle` y `Arc`), el recuento y borrado de entidades **por tipo** con visibilidad por tipo, y una entidad de **tres partes con nombre y color propios** (`PartInfo`) que dice en el clic qué parte es (`MapHit::subIndex`). En la **demo** y en el ejemplo, el clic derecho sobre un punto o un objetivo ofrece también sus **sectores** (cuñas y círculos con origen en él, varios a la vez, que lo siguen). Los anillos se muestran y se ocultan, se cambia su centro con un clic, y se ajustan en vivo la separación, el número de anillos, los radiales, los rótulos, las unidades (km/NM), la barra de escala y la cuadrícula. El panel lee las coordenadas del ratón (decimal, GMS, UTM) y su **distancia y marcación desde el centro**, para comprobar la escala a ojo, y trae la lista de qué ver y qué probar (~450 líneas).
[`libtelemetria`](libtelemetria) es una **biblioteca aparte** que decodifica (y codifica) NMEA 0183 y AIS: RMC, GGA, VTG, HDT y los **27 tipos de mensaje AIS** de ITU-R M.1371 (posiciones, estáticos, estación base, ayudas a la navegación, aeronaves SAR, avisos de seguridad, binarios sin interpretar, gestión de canales...), con reensamblado de mensajes de varias frases y contadores del enlace. Solo usa Qt Core, no sabe nada de mapas ni de red, y se instala en el mismo prefijo que libmapa (`find_package(libtelemetria)`).
[`examples/cambio_pantalla`](examples/cambio_pantalla) es un **banco de pruebas del cambio de pantalla de objetivos**: dos informaciones que se mueven a la vez en un almacén de la app y se muestran una cada vez (`beginTargetLoad`, `clearTargets(true)`, `addTarget(objetivo, historia)`), con casillas para quitar la carga silenciosa, la historia o la conservación de sectores y ver qué arregla cada una; además, el menú con **todas las entidades bajo el clic** (`MapHit::features`), una red que **se selecciona sin resaltarse** (`highlightWhenSelected`) y la **caja de los rótulos** (fondo, borde y halo) en vivo (~950 líneas).

[`examples/traza_altura`](examples/traza_altura) muestra la **traza con color por altura** (`setTargetTrailAltitudeScale`): un avión que sube y baja, un dron y un barco sin altura, con un selector de escala (ninguna, aviación, dron, fuera de rango), su leyenda, la **traza por puntos con los minutos escritos** (`setTargetTrailStyle`, `setTargetTrailMinuteMarks`) y un cambio de pantalla de ida y vuelta que conserva los colores porque el historial guarda la altura (~350 líneas).

[`examples/emisor_nmea`](examples/emisor_nmea) simula un receptor NMEA/AIS con cinco barcos, ayudas a la navegación, una estación base y un catálogo con un ejemplo de cada tipo AIS (y ruido: sumas malas, frases cortadas) y lo emite por UDP o a un fichero; y [`examples/cliente_telemetria`](examples/cliente_telemetria) lo recibe por **UDP, TCP (cliente, con reconexión) o puerto serie** (este opcional, con Qt Serial Port): barco propio y contactos AIS en el mapa (barcos, ayudas, estaciones base y aeronaves SAR), avisos de seguridad en el registro, datos estáticos fundidos por MMSI, contactos perdidos, calidad del enlace, reproducción de capturas y glosario (~650 y ~1850 líneas).
[`examples/app_seguimiento`](examples/app_seguimiento) se compila igual y enseña
el API de objetivos en ~220 líneas: buques simulados, zona vigilada, alerta
CPA/TCPA, anillos y demora, filtro, agrupación, medir superficie, exportar vista
a PDF / historial a GPX y reproducir el historial.

### Llevarla a otro PC

```bat
herramientas\desplegar.bat <app.exe> <carpeta destino> [carpeta del paquete]
```

Copia el `.exe`, ejecuta `windeployqt` (sin los plugins de red, que el producto
no usa), **comprueba** los tres plugins sin los que el mapa sale en blanco
(`qwindows`, `qsqlite`, `qjpeg`) y, si se le pasa el paquete, lo revisa y copia
**solo** los ficheros que usa su `mapa.json` a `<destino>\datos` con
`check_data --export`. La carpeta resultante funciona en un PC sin Qt ni
internet. La librería tiene una guarda en CMake: si alguien le añade
`Qt Network`, la configuración se para.

Para una app de **Qt 5** (5.14 / 5.15) hay un segundo juego,
`herramientas\desplegar_qt5.bat`, con los mismos argumentos. El `windeployqt`
de Qt 5 no tiene `--skip-plugin-types`: este script quita después los plugins
de red (`bearer`, `generic`, `position`). Además, antes de empezar comprueba
que el `.exe` es de Qt 5 y está en Release, y al final avisa si algo de la
entrega sigue pidiendo `Qt5Network.dll`.

### QCustomPlot

**No se incluye en el repositorio: es GPL v3.** Ver
[`third_party/qcustomplot/LEEME.md`](third_party/qcustomplot/LEEME.md).

Copia `qcustomplot.h` y `qcustomplot.cpp` en `third_party/qcustomplot/`, o
apunta a la copia que ya tenga tu proyecto:

```bash
cmake -S . -B build -DLIBMAPA_QCP_DIR=/ruta/a/qcustomplot
```

Sin QCustomPlot, el núcleo compila igual y pasa sus tests; se quedan fuera el
widget, la aplicación `demo`, `render_map` y `fill_map`.

## Las bases de datos

Formato RMaps: una tabla `tiles` con columnas `(version, z, x, y, s, image)`.
**No van en el repositorio**, son gigabytes de datos.

Cada base tiene sus propias convenciones, y no son evidentes: la de OSM guarda
`z = zoomVerdadero + 1` y la satelital `z = 17 − zoomVerdadero`. En vez de
cablearlas, `probe_db` las detecta:

```bash
probe_db --id osm       --file Recursos/Cuba_OSM_CID3.sqlitedb \
         --id satelital --file Recursos/Cuba_Satelital_CID3.sqlitedb \
         --ref-bbox 23.3,-85.0,19.7,-74.0 \
         --out datasets.json
```

Detecta el mapeo de zoom, el esquema del eje Y (XYZ o TMS), el nivel de fondo
garantizado, el relleno típico y la extensión cubierta. Copia
`datasets.example.json` como plantilla si prefieres escribirlo a mano.

**MBTiles:** la librería lee también ficheros **`.mbtiles`** (SQLite de teselas
ráster PNG/JPG/WebP) sin tocar código, y `probe_db` los **detecta solos** —sin
necesidad de `--ref-bbox`—: reconoce la tabla/vista `tiles` (`zoom_level`,
`tile_column`, `tile_row`, `tile_data`), fija el eje Y en **TMS** y el zoom
estándar (`storedZ = logicalZ`) por especificación, y toma la extensión de la
tabla `metadata`. Los MBTiles **vectoriales** (MVT/PBF) también: ver más abajo.

```bash
probe_db --id mundo --file mapa.mbtiles --out datasets.json
```

escribe el bloque ya correcto para pegar en `datasets`/`mapa.json` (`tableName`,
`scheme`, nombres de columna y zoom salen de la propia BD):

```json
{
  "id": "mundo", "displayName": "Mundo (MBTiles)",
  "filePath": "mapa.mbtiles",
  "tableName": "tiles", "scheme": "TMS",
  "zFactor": 1, "zOffset": 0,
  "colZ": "zoom_level", "colX": "tile_column", "colY": "tile_row", "colImage": "tile_data",
  "hasSColumn": false, "tileSize": 256,
  "minZoom": 0, "maxZoom": 1, "recommendedMaxZoom": 1, "baseZoom": 0,
  "typicalFill": 1.0
}
```

Un buen generador local de MBTiles **ráster** es QGIS (*Processing → Generate XYZ
tiles (MBTiles)*), que la librería consume tal cual.

**Sin pasar por `probe_db`:** una entrada de `datasets.json` (o de `mapa.json`)
cuyo `filePath` termina en `.mbtiles` —o que lleva `"format": "mbtiles"`— solo
necesita `id` y `filePath`; al cargar, la librería lee del propio fichero los
zooms mínimo y máximo, el lado de tesela, el nombre y el esquema. Lo que escribas
a mano manda sobre lo detectado, y lo que ya tenías (bloques generados por
`probe_db`, bases RMaps) se carga exactamente igual que antes:

```json
{ "id": "mundo", "filePath": "mapa.mbtiles" }
```

Si el MBTiles tiene huecos grandes, pon `"typicalFill"` (p. ej. `0.4`) para que
la escalera de respaldo se precargue.

### MBTiles vectoriales (pbf)

Un MBTiles con `format = pbf` (teselas **Mapbox Vector Tile**, normalmente en
gzip: OpenMapTiles, planetiler, tippecanoe) se usa exactamente igual que uno
ráster, con la misma entrada mínima:

```json
{ "id": "cuba", "filePath": "cuba-osm-z16.mbtiles" }
```

Al cargarlo, `MBTiles::describe` decodifica una tesela real, marca la capa como
vectorial (`"vector": true`) y el cargador de teselas, en su hilo, la **pinta**
a 256 px con un estilo en vez de leer un PNG. El resto del motor no cambia. Un
fichero que dice ser `pbf` pero cuyas teselas no son MVT se rechaza con su motivo.

- **Estilo por defecto:** el del esquema OpenMapTiles (colores tipo OSM Bright):
  agua, bosques y usos del suelo, parques, edificios (z13+), vías por categoría
  con borde, ferrocarril, límites por `admin_level`, aeropuertos y rótulos de
  lugares y aguas (`name:es`, `name` o `name:latin`, el primero que haya). Los
  puntos de interés van en cinco grupos por tema, apagados de partida (ver «Puntos de interés» abajo); sin números de portal.
- **Estilo propio:** `"vectorStyle": "estilo.json"` en la entrada del dataset
  (relativo al JSON; viaja con el paquete). Formato sencillo: fondo y una lista de
  reglas por capa con filtro, zooms, relleno, trazo, grosor por zoom y rótulo.
  `docs/estilo_vectorial.json` es el estilo por defecto, para copiarlo y retocarlo
  (`vector_tile --print-style` lo vuelca igual). No es el formato de Mapbox GL.
- **Rótulos:** cada tesela se pinta por separado, así que solo se rotulan los
  puntos que caen dentro de la tesela y el texto se desplaza para caber entero:
  ningún nombre sale cortado ni repetido, a cambio de omitir algunos en los bordes.
  Los nombres de calles y ríos van **a lo largo de la línea**, letra a letra, si
  caben enteros en la tesela sin doblar más de 35° entre letras.
- **Capas dentro de la capa:** el estilo reparte sus reglas en grupos que se
  encienden y apagan (`MapWidget::baseLayerGroups` / `setBaseLayerGroupVisible`;
  en la demo, casillas debajo de la capa base): Nombres de calles, Nombres de
  lugares, Edificios, Cimas, Límites administrativos y los cinco de puntos de
  interés. De partida,
  `"hiddenGroups": ["edificios"]` en la entrada del dataset (o, en un estilo propio,
  `"visible": false` en el grupo).
- **Puntos de interés (POI):** el MBTiles trae la capa `poi` (con `class`: hospital,
  fuel, police, pharmacy, school, bank, lodging…; `vector_tile --info` lista las de
  una zona) y los dos estilos por defecto la reparten en cinco grupos por tema,
  **apagados de partida** (se encienden con su casilla) y visibles desde z13, cada
  uno con su color y un símbolo distinto, con el nombre al lado:

  | Grupo | Clases | Símbolo |
  |---|---|---|
  | `poi_salud` | hospital, doctors, pharmacy, dentist, clinic, veterinary | cruz roja |
  | `poi_seguridad` | police, fire_station | cuadrado azul |
  | `poi_combustible` | fuel, charging_station | rombo naranja |
  | `poi_alojamiento` | lodging, campsite | triángulo morado |
  | `poi_transporte` | bus, railway, ferry_terminal, harbor | círculo verde |

  Solo salen los que tienen nombre. Para otros temas o clases, un estilo propio (copia
  de `docs/estilo_vectorial.json` o de `docs/estilo_hibrido.json`) con un grupo y una
  regla, y `"vectorStyle": "estilo.json"` en la capa (o en `"vectorOverlay"`):

  ```json
  "groups": [ …, { "id": "bancos", "title": "Bancos", "visible": false } ],
  "rules":  [ …, { "layer": "poi", "group": "bancos", "minZoom": 14,
                   "filter": { "class": ["bank", "atm"] },
                   "label": "name:es|name|name:latin", "textSize": 10,
                   "textColor": "#1b5e20", "pointRadius": 4, "pointColor": "#1b5e20",
                   "pointShape": "square" } ]
  ```

  `"pointShape"` admite `circle` (por defecto), `square`, `triangle`, `diamond` y
  `cross`. Buscar POI por nombre y sacar una selección como entidades siguen en
  [`docs/PENDIENTES.md`](docs/PENDIENTES.md).
- **Buscar sitios (POI):** `MapWidget::searchPointsOfInterest("farmacia")` busca en la capa `poi` del MBTiles vectorial (overlay híbrido y base), a menos de 6 km del centro del mapa (hasta 15 km con el tercer parámetro), sin índice aparte: sirve cualquier MBTiles de OpenMapTiles. Cada palabra tiene que estar en el nombre o en el tipo, en español o inglés y sin tildes (también palabras de uso común: «cupet», «botica», «guagua»): «farmacia» da las farmacias **aunque no tengan nombre**, y «hospital calixto» el hospital de ese nombre. Van primero los que empiezan por lo escrito, luego los que lo contienen y luego los que casan por el tipo, y dentro de cada grupo los más cercanos. `PointOfInterest` trae nombre, tipo (`typeLabel()` en español), coordenada y distancia; `goToPointOfInterest` centra el mapa en él. La primera búsqueda en una zona lee unas decenas de teselas (solo su capa `poi`); las demás, al teclear, salen de una caché. `canSearchPointsOfInterest()` dice si hay mapa vectorial donde buscar. En la demo es el mismo campo de la barra (Ctrl+K), con los lugares primero y los sitios después («Farmacia Central — farmacia · a 1,2 km»).
- **Buscar calles:** `MapWidget::searchStreets("obispo")` busca por nombre en la capa `transportation_name` del MBTiles vectorial (overlay híbrido y base), a menos de 6 km del centro del mapa (hasta 15 km con el tercer parámetro), sin índice aparte. Cada palabra (sin tildes ni mayúsculas) tiene que estar en el nombre o en la referencia; «calle», «avenida», «carretera»… son opcionales, así que «calle obispo» encuentra «Obispo». Los tramos del mismo nombre que se tocan forman **una** calle (una avenida que las teselas cortan sale entera) y dos «Calle 5» de barrios distintos son dos. `Street` trae nombre, referencia, tipo (`typeLabel()`: «calle», «carretera principal»…), el punto más cercano al centro, su extensión y la geometría; `goToStreet` la encuadra entera. En la demo es el mismo campo de la barra (Ctrl+K): tras los lugares y los sitios salen las calles («Obispo — calle · a 1,2 km») y al elegir una se **resalta** en naranja en una capa temporal y se encuadra; el resalte se quita al vaciar el campo.
- **Sacar los sitios de una zona como entidades:** `MapWidget::importPointsOfInterest(zona, texto, capa)` convierte en puntos de una capa los POI de un polígono que casan con el texto («hospital», «farmacia»; vacío = todos): «todos los hospitales de la provincia». Cada entidad lleva el nombre (o el tipo si no tiene), `type` = clase del MBTiles, el color de su tema y los atributos `clase`, `subclase` y `tipo` (en español); con ellas se filtra, se edita, se guarda y se exporta (`exportVectorFile`: GeoJSON/KML/GPX) como con cualquier otra entidad. La capa se crea si no existe, repetir no duplica (mismo tipo, nombre y sitio) y hay un tope de entidades (`maxFeatures`, 5000). Lee las teselas z14 que cubren la zona fila a fila, con progreso y posibilidad de cortar (si se corta, no se añade nada), hasta `MapWidget::kMaxPoiImportTiles` (5000, unos 24.000 km²: una provincia grande entra, el país entero no; si no, `PoiImportResult::tooLarge`). En la demo: marca una zona (Datos → Seleccionar área o polígono) y pulsa «Sitios de la zona…».
- **Rutas sin conexión (coche):** `MapWidget::findRoute(origen, destino)` calcula la ruta más rápida por la red vial del MBTiles vectorial (capa `transportation`), sin conexión ni grafo precalculado. Lee las teselas z14 del rectángulo que une los dos puntos (con margen; hasta `kMaxRouteTiles` = 3000, unos 14.000 km²: una ruta de un centenar de km), **cose** los tramos que las teselas parten (suelda los vértices a menos de 1,5 m, 4 m en los extremos de vía) y busca el camino de menor tiempo con A*. `RouteResult` trae el trazado, **partido en tramos seguidos de un mismo tipo de vía (`legs`)** para pintar cada tipo de un color, la distancia, el tiempo estimado, los metros por tipo de vía y cuánto hubo que andar del punto pedido a la vía (se engancha al *punto* más cercano de la vía, no al vértice, porque una carretera recta puede tener un vértice cada kilómetro). Respeta el sentido único y las vías cerradas (`access` = no/private); un puente no se cruza con lo que pasa por debajo. **Límites:** el tiempo es una estimación por la velocidad media de cada tipo (autopista 90, principal 60, calle 30 km/h…) y las teselas de OpenMapTiles no traen giros prohibidos ni límites reales. En la demo: clic derecho → *Ruta (coche)* → «Ruta desde aquí» y «Ruta hasta aquí»; la ruta se dibuja como línea en la capa «Rutas» (con distancia, tiempo y km por vía) y se exporta con Datos → Exportar capa activa. En consola: `vector_tile --mbtiles f.mbtiles --route lat,lon:lat,lon [--geojson ruta.geojson]`.
- **«¿Qué hay aquí?»:** `MapWidget::vectorFeaturesAt(punto, radioMetros)` devuelve las entidades vectoriales bajo un punto (calle, edificio, lugar…) con sus atributos (`class`, `name`, `surface`, `render_height`…), del overlay híbrido y de la base. La demo lo ofrece en el menú del clic derecho; en consola, `vector_tile --mbtiles f.mbtiles --at lat,lon`.
- **Comprobar sin abrir la demo:** `vector_tile --mbtiles f.mbtiles --info`
  (capas, claves y clases de la tesela de un punto) y `--out vista.png` (pinta
  una vista con el estilo por defecto o `--style-file`). `check_data` reconoce las
  capas vectoriales (`imagenes mvt (gzip)`).

- **El mar:** algunos MBTiles **no traen polígonos de océano** (el de Cuba de
  OpenMapTiles solo trae lagos y ríos), y entonces el mar sale del color de fondo,
  igual que la tierra. Para pintarlo, se le da una **máscara de tierra**: la BD de
  costa que hace `herramientas/osm_costa_a_sqlitedb.py` (la misma de
  `dem_to_hillshade --water-mask` y de la capa «costa exacta»). Con ella, el fondo
  de cada tesela es el mar (`"sea"` del estilo) y la tierra va encima (`"background"`):

  ```json
  { "id": "cuba", "filePath": "cuba-osm.mbtiles",
    "landMask": "cuba_tierra.sqlitedb", "landLayer": "tierra" }
  ```

  `"landLayer"` es opcional (por defecto, todos los polígonos de la BD). Rutas
  relativas al JSON; viaja con el paquete y `check_data` avisa si falta.

El MBTiles de Cuba (`descargar-mbtiles.sh` / `.bat`: `cuba-osm-z16.mbtiles`,
360 MB, z0-16, y `cuba-osm.mbtiles`, 913 MB, z0-17) no trae océano: ver la máscara
de tierra arriba. Pintar una tesela z14 de La Habana
(~8600 edificios) cuesta unos 50-130 ms; por eso se reparten entre varios hilos.

### Mapa híbrido (el vectorial encima de cualquier base)

El mismo MBTiles vectorial se puede poner **encima** de la capa base que esté
elegida (satélite, relieve, OSM ráster), como overlay transparente: es el mapa
«híbrido». Va en una capa de teselas propia, entre el relieve y las entidades,
con su hilo y su caché: cambiar de base no lo toca.

```json
"vectorOverlay": { "filePath": "cuba-osm.mbtiles", "hiddenGroups": ["cimas"], "visible": true }
```

o en código `mapa->setVectorOverlay("cuba-osm.mbtiles")`. Se pinta con el estilo
**híbrido** (fondo transparente, carreteras finas semitransparentes y rótulos
blancos con halo oscuro, que se leen sobre una foto), o con `"vectorStyle"`.
Sus grupos: Carreteras y calles, Nombres de calles, Nombres de lugares, Cimas y Límites
(`vectorOverlayGroups` / `setVectorOverlayGroupVisible`; `setVectorOverlayVisible`
lo apaga entero). En la demo: **Datos → Mapa híbrido…**, y en el panel de capas,
«Híbrido» con sus grupos debajo. Plantilla del estilo: `docs/estilo_hibrido.json`
(`vector_tile --print-style --hybrid`). Más allá del zoom máximo del MBTiles se
amplía su última tesela.

## Herramientas

| | |
|---|---|
| `probe_db` | Sondea las BD de teselas y genera `datasets.json`, o con `--package` el manifiesto `mapa.json` del paquete (rutas relativas) |
| `osm_lugares_a_sqlitedb.py` (en `herramientas/`) | Convierte un export de Overpass (ciudades, aeropuertos, bahías…) en `lugares.sqlitedb`, el índice de la búsqueda de lugares. La consulta Overpass va en su cabecera |
| `check_data` | Comprueba un paquete de datos antes de distribuirlo: ficheros, que abran, que sus imágenes se decodifiquen, cobertura por zoom en la zona y tamaño total |
| `bench_tiles` | Mide cobertura y tiempos de carga sobre las BD reales |
| `render_map` | Dibuja el mapa a PNG, sin abrir ninguna ventana (también un paquete entero con `--data`) |
| `vector_tile` | Inspecciona un MBTiles **vectorial** (capas y claves de una tesela, `--info`; qué entidades hay bajo un punto, `--at lat,lon`), pinta una vista a PNG con el estilo por defecto o uno propio (`--out`, `--style-file`; con `--land-mask` pinta además el mar, `--hide` apaga grupos y `--hybrid` usa el estilo del mapa híbrido) y vuelca el estilo por defecto (`--print-style`) |
| `geo_to_tiles` | Rasteriza un fichero vectorial `.geo` a una base de teselas, para usarlo como capa base |
| `fill_tiles` | Descarga las teselas que faltan (o crea una base nueva) de una fuente XYZ sin clave |
| `fill_hgt` | Descarga ficheros de elevación SRTM `.hgt` (30 m) de AWS Skadi (sin clave) para una zona (autónomo: descomprime con **miniz**, sin zlib) |
| `dem_to_db` | Construye una base de datos de elevación (`.sqlitedb`) desde una carpeta de ficheros SRTM `.hgt` |
| `fill_map` | Lo mismo pero con mapa: marca el área (rectángulo o polígono), rango de zoom, barra de progreso y mancha de cobertura. Permite **sobre-zoom** del mapa de vista previa (hasta z19) para navegar y enmarcar niveles altos (z15/16…) aunque la base recomiende un máximo menor; el rango de descarga llega a z22 |
| `demo` | Aplicación de ejemplo con **barra de menú** (Archivo/Ver/Dibujo/Elevación/Datos/Ayuda), **barras de herramientas con iconos** en dos filas por actividad (navegación+dibujo+archivo / terreno+datos) **panel lateral contextual** (solo el árbol de capas al iniciar; la ficha de la entidad —Propiedades/Coordenadas/Estilo plegables— aparece al seleccionar), **temas claro/oscuro** elegibles (Ver → Tema, recordado), y **panel de capas en tres grupos** (Base = datasets, selección exclusiva; Overlays = vectores de solo lectura; Entidades = puntos/líneas/polígonos editables): dibujo/edición con **diálogo de alta** (nombre/capa/colores al crear una entidad, y vuelta automática a Navegar al terminar el trazo), **coordenadas lat/lon editables** de la entidad seleccionada (mover/añadir/quitar vértices; solo entidades de usuario), cobertura por zoom, cota del terreno, **análisis de elevación** (perfil, visión A→B, viewshed; **temporal**, no se guarda), **Objetivo** (punto con etiqueta movible de 3 líneas) y **Área objetivo** (polígono ≤10 con etiqueta en el 1er punto) y **guardado explícito** (asterisco en el título si hay cambios; pregunta al cerrar/abrir; `--features` carga y fija el fichero de trabajo, sin autoguardado). **Datos → Seleccionar área / polígono** marca una zona temporal y dice qué hay dentro (superficie, perímetro, objetivos y entidades) para convertirla en área, vigilarla o exportarla; **Datos → Exportar vista** (Ctrl+P, PDF/PNG/JPG), **Exportar historial de objetivos (GPX)** **Alertas de proximidad (CPA)…**, **Reproducir historial (GPX)…** (barra abajo con ▶/⏸, deslizador de tiempo, hora, velocidad y rutas; se sale con **Salir de la reproducción**, **Esc** o el indicador azul de la barra de estado); en **Ver**, **Anillos de distancia…**, **Marcación (rumbo y distancia)**, **Inicio y fin de rutas** y **Quitar anillos y marcaciones** (distancia en NM y horizonte en minutos; la simulación corre a 30 s simulados por paso para que las velocidades sean reales). Los **overlays arrancan ocultos** (solo mapa al iniciar; ahora lo hace la propia librería) |

`render_map --grid` marca cada tesela con su `z/x/y`: borde verde si es la
tesela propia, rojo si viene de un nivel superior escalado.

**Configuración unificada (`mapa.json`).** Todas las herramientas de teselas
(`fill_map`, `fill_tiles`, `bench_tiles`, `render_map`, `check_data`, el `demo`) leen
el **paquete `mapa.json`**: si no se indica una ruta, usan el `mapa.json` del directorio
actual (y, si no existe, `datasets.json`). Un `mapa.json` y un `datasets.json` comparten
el array `datasets`, así que ambos valen; el paquete resuelve además elevación, overlays
y rutas relativas. Ejecuta las herramientas desde tu carpeta de recursos (la que tiene el
`mapa.json`) y todas verán la misma configuración y zooms (`maxZoom`/`recommendedMaxZoom`).

En `fill_map`, el botón **Rejilla** hace lo mismo sobre el mapa, y el botón
**Cobertura** (con selector de zoom) pinta una mancha fija con las zonas que ya
están en la BD a ese zoom, coloreada por completitud (ámbar→verde) y visible
aunque mires a un zoom menor. Además de **Seleccionar área** (rectángulo) está
**Polígono**: se marca clic a clic y descarga solo lo de dentro (en consola,
`fill_tiles --poly "lat,lon;lat,lon;..."`). La descarga va en **paralelo
limitado** (`--conns`/selector «Conex», 1..8) y, antes de confirmar, **estima el
tamaño en MB** con un muestreo rápido. La fuente por defecto es Esri «Clarity»
(sin clave); respeta los términos de uso de cada servidor.

Con `fill_map --dem <carpeta>` (ficheros `.hgt`) o `fill_map --dem-db <fichero>`
(base de datos `.sqlitedb`) —o el botón **DEM…**— la barra de estado muestra la
**cota del terreno bajo el cursor**. Detecta solo la resolución (90 m / 30 m) por
el tamaño del tile e interpola; sobre mar o sin dato muestra «—». La elevación es
parte de la librería (`MapWidget::elevationAt`), reutilizable desde cualquier app.

Para empaquetar la elevación en un solo fichero, el pipeline es
`fill_hgt --cuba --out carpeta` (baja 30 m de AWS Skadi sin clave, reanudable)
→ `dem_to_db carpeta --out dem.sqlitedb` (BD comprimida, ~30 % del tamaño) →
`fill_map --dem-db dem.sqlitedb`. El generador acepta también tus propios `.hgt`
de 90 m. La BD es ideal para distribuir dentro de una app.

**GeoTIFF:** `MapConfig::elevationDbFile` (un `.tif`) o `elevationDir` (una carpeta
con `.tif`; si también hay `.hgt`, mandan los `.hgt` como siempre) —y en caliente
`setElevationDb()`/`setElevationDir()`, o `fill_map` con `--dem-db`/`--dem`, y el
**«elevation»** de un paquete de datos— aceptan modelos de terreno en GeoTIFF. La
librería los lee **sin GDAL**: TIFF clásico y BigTIFF, franjas o teselas, sin
compresión, LZW, Deflate o PackBits (con predictores 2 y 3), enteros de 8/16/32
bits y coma flotante de 32/64, georreferenciados en grados (cualquier datum) o en
Web Mercator, con su valor «sin dato». Solo lee los bloques que se consultan, así
que un DEM de varios GB no ocupa memoria. Un sistema proyectado distinto (p. ej.
UTM) se rechaza con un mensaje que dice cuál es: reproyecta antes a EPSG:4326
(`gdalwarp -t_srs EPSG:4326`). Se asume la banda 1 en metros.

### Análisis de elevación

Sobre ese mismo origen de elevación la librería calcula **perfiles del terreno**.
El primero es el **perfil de una ruta**: la cota del terreno a lo largo de una
polilínea (`QVector<QGeoCoordinate>`), muestreada a paso constante (por defecto
30 m, aprovechando el SRTM de 1"). Es altura real del terreno —no aplica
curvatura terrestre—, pensada para dibujar el corte del recorrido o medir
desniveles:

```cpp
#include <libmapa/Elevation.h>
libmapa::ElevationProfile perfil = mapa->elevationProfile({A, B, C});
// perfil.samples[i] = { distanceM, position, elevation (NaN si hueco) }
// perfil.totalDistanceM, minElevation, maxElevation, gain, loss
```

La librería devuelve los datos; la gráfica la pinta la app. Las muestras sin dato
(hueco SRTM, tile ausente, sin origen DEM) salen como `NaN` sin romper las
estadísticas, que ignoran esos puntos.

El segundo es la **visibilidad punto a punto**: si hay línea de visión directa
entre dos puntos, con **altura de antena en cada extremo** y corrección de la
curvatura+refracción de la Tierra (radio efectivo 4/3 por defecto; configurable,
o geométrico puro). Pensada para enlaces, no para radar: solo visibilidad directa.

```cpp
libmapa::LineOfSightResult v = mapa->lineOfSight(A, B, /*antenaA*/ 10, /*antenaB*/ 2);
// v.clear        -> ¿hay visión directa?
// v.clearanceM   -> holgura mínima (negativa = cuánto falta en el peor punto)
// v.blockPosition / v.blockDistanceM -> punto crítico (dónde bloquea)
```

El tercero es el **viewshed 360°** desde un punto: por cada azimut, el **ángulo de
cierre** del terreno (grados y tangente) con el horizonte acumulado y sus picos, y
hasta qué distancia se ve un objetivo a una altura dada (la **zona de visibilidad
directa**, el polígono ZVD). También con curvatura 4/3. El horizonte geométrico
(`≈4.12·√h`) **emerge** de la geometría; no se codifica como fórmula —es
visibilidad directa, no radar—.

```cpp
libmapa::ViewshedParams p;
p.observerHeight = 15;   // antena del observador (m)
p.targetHeight   = 300;  // altura del objetivo para la zona de visibilidad (m)
libmapa::Viewshed vs = mapa->viewshed(centro, p);  // 360 rayos (1° por defecto)
// vs.rays[az].horizonDeg / .peaks  -> silueta y ángulo de cierre por azimut
// vs.rays[az].visibleRanges        -> TODOS los tramos visibles (zona real, con
//                                     huecos: tras una loma puede volver a verse)
// vs.rays[az].hiddenRanges         -> los tramos ocultos (para sombrearlos)
// vs.rays[az].visibilityReachM     -> solo el primer tramo contiguo desde el centro
```

Los huecos del DEM (mar, fuera de cobertura) se pueden tratar como una cota fija con
`params.voidElevation` (NaN = saltar, por defecto; `0` = mar) en el perfil, la línea
de visión y el viewshed; así un objetivo sobre el mar se analiza hasta el alcance en
vez de cortarse en la costa.

Las dos lecturas de visibilidad son **consistentes punto a punto con `lineOfSight`**:
un punto que la línea de visión declara visible cae dentro de algún `visibleRanges`.
`visibilityReachM` es solo el primer tramo contiguo (cómodo para un polígono simple),
pero **se corta en el primer obstáculo**; para la zona real —con sus huecos— usa
`visibleRanges`, así una loma que tapa una vaguada deja ver el terreno de más allá.

Por memoria, cada rayo guarda solo los picos y escalares; `ViewshedParams::keepProfiles`
añade el perfil completo de cada rayo cuando se necesita dibujar un corte. Un viewshed
de 360° a 30 m y 50 km tarda ~0,1 s. La librería devuelve los datos; la gráfica la
pinta la app.

Se admiten **alcances largos (hasta 400 km)** y **alturas de objetivo hasta 20 km**. Como
un viewshed de 360° a esos alcances puede tardar, `computeViewshed` (y
`MapWidget::viewshed`) aceptan un **callback de progreso** opcional
(`ViewshedProgress = function<bool(hecho, total)>`): se invoca tras cada azimut y, si
devuelve `false`, **cancela** (resultado vacío). El `demo` lo usa para una **barra de
progreso cancelable** que solo aparece si el cálculo pasa de ~0,4 s.

La app de ejemplo `demo` lo demuestra en su **pestaña «Elevación»** del panel lateral
(con un DEM activo). Arriba hay un **selector de análisis** y la pestaña **muestra solo los
campos de ese análisis** (no todos fijos): **Perfil** = posición + **azimut** + distancia;
**Visión A→B** = posiciones 1 y 2 + antenas; **Viewshed** = observador + antena + alcance +
altura objetivo; **10 picos** = posición + radio/separación. Las posiciones se fijan con
**«Mapa»** (el **cursor toma el pin** del color; azul=A, rojo=B) o escribiendo lat/lon, y
el punto queda marcado con su pin en el mapa —**solo los del análisis activo** (en Visión,
A y B; en el resto, uno)—. La lectura muestra la **cota** bajo la posición (y, en Visión,
también la de B y el **rumbo/distancia A→B**). Se pulsa **Calcular**. El **10 picos** marca
los **puntos más altos** dentro de un **radio y separación configurables**: la rejilla se
escala con el radio (coste acotado) y cada cumbre se **refina** a paso fino (±10 m) para
clavar la cota exacta; se dibujan **cada uno de un color distinto** (disco con punto
central), se **resaltan al pasar el cursor** y se listan con cota, distancia y rumbo. **Perfil** abre una **ventana flotante** con el
corte del terreno (ejes, rejilla, rueda = zoom, arrastrar = desplazar); **Visión A→B**
traza la línea de visión de A a B con Alt1/Alt2 de antena (**azul** el tramo visible,
**rojo** el oculto, obstáculo con su distancia) y la dibuja también sobre el perfil;
**Viewshed** pinta la zona a la altura Alt2 desde A con **azul = visible y amarillo =
oculto**. El perfil se abre en una
ventana con **QCustomPlot** (arrastre y zoom con la rueda, al estilo de la herramienta
de referencia DVD): **terreno** verde relleno hasta la **curva de curvatura de la
Tierra** (`−d²/2kR`), y en la Visión A→B la **recta de visibilidad** A→B, la curva del
objetivo a Alt2, los **mástiles de antena** y, si bloquea, la **línea de sombra roja**.
El check «Mar / sin dato = 0 m» trata el mar como cota 0 (objetivos sobre el mar) y
«Curvatura 4/3» se puede desactivar para analizar solo el enmascaramiento por terreno
(sobre mar sin obstáculos se ve hasta el alcance máximo). **Cambiar un check re-aplica
al instante** el último análisis.

**Relieve sombreado (hillshade) en vivo.** `MapWidget` puede dibujar una capa de
**relieve sombreado** calculada **en vivo del DEM local** (100% sin conexión): sombrea el
terreno según un **sol virtual** (azimut/altura), con **exageración** vertical y, opcional,
**tintado por altura** (hipsométrico) en vez del gris translúcido sobre la base. Se
recalcula sola al desplazar/hacer zoom. API: `setHillshadeVisible`, `setHillshadeSun`,
`setHillshadeOpacity`, `setHillshadeExaggeration`, `setHillshadeColored` (la capa va encima
de las teselas y debajo de las entidades). El `demo` lo expone en la pestaña «Elevación»
con un grupo **«Relieve sombreado»** (sol, intensidad, exageración, tintar por altura). A
**vista muy general** (ancho/alto > ~2°, p. ej. el país entero) **no se dibuja** —serían
demasiadas teselas del DEM y frenaría la interfaz—: es una capa de detalle, se ve al
acercar. Para **relieve a escala de país** (vista general fluida y equipos sin DEM a
bordo), hornea una vez las teselas con **`dem_to_hillshade`** (gris, pirámide de zoom) y
añádelas al `mapa.json` como una capa base de relieve; la **capa en vivo** complementa esas
teselas en el detalle, donde sí puedes cambiar el sol/exageración al vuelo.

**Mar, curvatura y batimetría.** El lector del DEM deja pasar **cualquier cota negativa**
tal cual (solo `−32768` es hueco → NaN); un dataset con **batimetría** (p. ej. el talud al
norte de Cuba a ~−1800 m) se lee sin más, aunque SRTM puro no la trae. Para el **análisis
de visibilidad**, `voidElevation = 0` (check «Mar = 0») actúa como **suelo**: rellena los
huecos y **sube a 0 la batimetría negativa**. Sobre el mar la superficie que cuenta es el
nivel del agua, no el fondo marino: ni los objetivos flotan en el lecho ni el fondo tapa
una visual. Así la **recta de visibilidad** alcanza el objetivo sobre el mar y el
**obstáculo** nunca cae en el fondo del mar.

El **perfil se dibuja al estilo de la herramienta de referencia (DVD)**: el eje Y refleja
la **curvatura de la Tierra** (todo se hunde con la distancia restando `caída = d²/2kR`).
El **nivel del mar es una sola línea** que baja con la distancia (`y = −caída(d)`) —el mar
**no se rellena**—; el terreno sobre el mar riela sobre ella y la tierra firme va a su
altura, también hundida. El objetivo sobre el mar queda a `Alt2` por encima de esa línea
y la **recta de visibilidad directa A→B** lo alcanza en el plano hundido.

Sobre el perfil se dibuja también el **ángulo de cierre**: desde el observador, la
tangente a cada muestra es `(y − zObs)/d`; cada muestra que supera el máximo acumulado es
un **pico de la silueta** (círculos). El pico de mayor ángulo hasta B es el que **de
verdad tapa** el objetivo: se traza la **recta tangente del observador por ese pico
dominante, extendida hasta la distancia máxima** (roja si bloquea, morada si no), que
marca el límite de visibilidad (lo que queda por debajo detrás del pico está oculto).

## Referencia de comandos (argumentos por herramienta)

Opciones entre `[…]` opcionales; el resto, obligatorias. Los bbox son siempre
`latN,lonO,latS,lonE` (norte, oeste, sur, este). En `docs/arquitectura.html`
(y el PDF) está la tabla detallada de cada argumento.

```
probe_db     --id <id> --file <ruta.sqlitedb> [--name "…"] [--id … --file …]
             [--ref-bbox latN,lonO,latS,lonE] [--out datasets.json] [--no-test]
             [--package [--dem <dem.sqlitedb|carpeta>] [--overlay <f.geo>]…
                        [--features entidades.db]]          (genera mapa.json)

check_data   <carpeta_paquete | mapa.json> [--quick] [--max-zoom N] [--strict]
             [--export <carpeta>] [--verbose]
             (salida 0 = listo para distribuir, 1 = errores; --export copia
              solo los ficheros del paquete si no hay errores)

geo_to_tiles --in <f.geo> --out <salida.sqlitedb> --id <id> --name "<nombre>"
             [--minzoom N] [--maxzoom N] [--color #hex] [--width f] [--fill] [--bg #hex]

render_map   (--datasets <datasets.json> | --data <carpeta_paquete>) --out <mapa.png>
             [--layer id] [--center lat,lon] [--zoom N] [--size AnchoxAlto]
             [--wait ms] [--grid] [--features f.geo]

bench_tiles  --datasets <datasets.json>
             [--zoom N] [--width N] [--height N] [--center lat,lon] [--pans N]

fill_tiles   (--datasets <json> --id <id> | --new <fichero> [--id <id>] [--name "…"])
             (--bbox latN,lonO,latS,lonE | --poly "lat,lon;lat,lon;…")
             [--minzoom N] [--maxzoom N] [--url "…{z}/{y}/{x}…"]
             [--only-missing | --overwrite] [--rate N] [--conns 1..8]
             [--retries N] [--timeout ms] [--yes]

fill_map     [datasets.json] [--dem <carpeta_hgt>] [--dem-db <dem.sqlitedb>]
             (el resto —área, zoom, fuente, rejilla, cobertura— desde la ventana)

fill_hgt     (--cuba | --bbox latN,lonO,latS,lonE) --out <carpeta>
             [--url base] [--res 30]               (descarga SRTM 30 m, sin clave)

dem_to_db    <carpeta_hgt> --out <dem.sqlitedb> [--overwrite]

geotiff_check <fichero.tif | carpeta> [más…]
             (revisa GeoTIFF y avisa de los cortados o dañados: sus bloques se leerían
              como «sin dato» y dejarían un hueco rectangular en el mapa)

dem_to_hillshade --in <carpeta_hgt | carpeta/fichero GeoTIFF | dem.sqlitedb> --out <relieve.sqlitedb>
             (--cuba | --bbox latN,lonO,latS,lonE) [--minzoom 6 --maxzoom 13]
             [--sun-az 315 --sun-alt 45 --exag 2 --contrast 2.2] [--sea-level 0]
             [--colored] [--water-level 0]
             [--water-mask <vector.sqlitedb> [--land-layer <capa>]]
             [--id relieve --name "…"] [--overwrite]
             (hornea un relieve sombreado a teselas PNG; añádelo al mapa.json.
              --contrast realza el gris lavado: ancla el llano claro y abre el rango.
              --sea-level m: cotas <= m se dejan transparentes -> costa limpia con
              DEM que traen batimetría, p. ej. --sea-level 0 para el mar.
              --colored: "mapa físico" = tinte por altura (verde->marrón->cumbres)
              x sombreado + azul batimétrico en cotas <0, en vez de gris.
              --water-level m: con --colored, cota <= m se pinta como agua; sube a
              ~8-12 para que bahías/lagunas rellenas con cota baja salgan con agua.
              --water-mask: BD vectorial de entidades con POLÍGONOS de tierra; solo
              se sombrea dentro de ellos (mar/bahías/lagos transparentes, con el
              borde EXACTO del vector). Es la forma precisa de recortar el agua
              cuando el DEM no la distingue de la tierra baja. Para generar esa BD
              desde la costa de OSM, usa herramientas/osm_costa_a_sqlitedb.py)

dem_to_contours --in <carpeta_hgt | dem.sqlitedb> --out <curvas.sqlitedb>
             (--cuba | --bbox latN,lonO,latS,lonE)
             [--interval 100] [--index 500] [--step 150] [--min-length 500]
             [--min-level 0] [--max-level N] [--labels peaks|all|none]
             [--layer curvas --name "…"] [--overwrite]
             (genera curvas de nivel -isohipsas- como CAPA VECTORIAL de entidades;
              índice cada N m más gruesas. Cárgalo como capa de entidades: se
              activa/desactiva y da la cota al seleccionar o al pasar el ratón.
              --labels peaks (defecto): etiqueta solo en las cimas, espaciadas;
              all = toda curva índice; none = ninguna.
              --min-level 0 recorta al nivel del mar -omite las curvas batimétricas-)

demo         [carpeta_paquete | mapa.json | datasets.json]
             [--dem <carpeta>] [--dem-db <db>] [--features <db>]
             (app de ejemplo: capas, dibujo, cobertura, cota, elevación, persistencia;
              tooltips, clic en la lista → centra/resalta, pines A/B arrastrables,
              análisis de elevación temporal -no se guarda-)
```

## Estructura

```
include/libmapa/     API pública: MapWidget, MapConfig, MapTypes, DataPackageInfo
src/
  core/              logging
  geo/               proyección Web Mercator, conversión geo <-> tesela
  db/                conexiones SQLite, esquema, repositorio vectorial
  tiles/             lectura, caché, planificación y carga de teselas
  dem/               elevación del terreno: ficheros SRTM .hgt, BD .sqlitedb o GeoTIFF
  io/                ficheros .geo, manifiesto del paquete (mapa.json) y su comprobación
  widget/            MapView (QCustomPlot), capas de dibujo (teselas,
                     entidades, objetivos, cobertura) y sus modelos
tests/               27 tests de libmapa (24 sin QCustomPlot); libtelemetria/tests, 3 más
tools/               herramientas de línea de comandos (incl. fill_tiles / fill_map)
demo/                aplicación de ejemplo (clase Ventana repartida por tema en Ventana*.cpp)
examples/app_minima/ plantilla de producto que usa la librería instalada (CMake y qmake)
examples/app_seguimiento/ ejemplo del API de objetivos con la librería instalada
libtelemetria/       biblioteca aparte: decodificador de NMEA 0183 y AIS (solo Qt Core; ver su README)
cmake/               libmapaConfig.cmake.in (para find_package)
qmake/libmapa/       compilar e instalar la librería solo con qmake (+ libmapa.pri; instala también libtelemetria)
qmake/libtelemetria/ libtelemetria con qmake (+ telemetria.pri)
qmake/*.pro          herramientas sueltas con qmake
herramientas/        probar_instalacion.sh (instalación + ejemplos); preparar_sesion.sh (contenedor nuevo de la nube: Qt 6 + QCustomPlot, `--qt5` para Qt 5.14); desplegar.bat (Qt 6) y desplegar_qt5.bat (Qt 5): app + Qt + paquete;
                     osm_costa_a_sqlitedb.py: costa de OSM -> máscara de tierra (--water-mask)
docs/DESPLIEGUE.md   guía paso a paso: integrar la librería y llevar la app a otro PC
docs/CAMBIO_DE_PANTALLA.md   qué entrega la app y en qué orden al cambiar de pantalla de objetivos
docs/BITACORA.md     qué se encontró y por qué se decidió cada cosa
docs/arquitectura.html + .pdf   documento técnico (arquitectura, módulos, flujos)
```

## Estado

| Fase | |
|---|---|
| 0–1 | Infraestructura CMake y sonda de datasets |
| 2 | Acceso a teselas: conexiones persistentes, caché por capa |
| 3 | Motor asíncrono: hilo propio, cancelación, respaldo de tesela padre |
| 4 | `MapWidget`: navegación, capas, medición, zoom a área |
| 5 | Datos vectoriales: esquema relacional y repositorio |
| 6 | Entidades: puntos, polilíneas y polígonos, con capas, edición interactiva y deshacer/rehacer |
| 7 | Objetivos en movimiento (capa en tiempo real) y ficheros `.geo` como capas multi-parte |
| 8 | Vector pesado a teselas (`geo_to_tiles`); descarga de teselas que faltan (`fill_tiles`/`fill_map`), base nueva, auto-freno y mancha de cobertura |
| 9 | Descarga por polígono, en paralelo y con estimación de tamaño |
| 10 | Elevación del terreno: ficheros `.hgt`, BD `.sqlitedb` (`fill_hgt` → `dem_to_db`) o GeoTIFF, cota bajo el cursor |
| 11 | Persistencia automática de entidades (`MapConfig.featuresDbFile`) y `demo` al día |
| 12 | **Paquete de datos sin conexión**: manifiesto `mapa.json`, `MapConfig.dataDir`, capas fijas, entidades del usuario en `AppData` |
| 13 | Comprobación del paquete: `check_data` (informe con cobertura por zoom) y `MapWidget::dataWarnings()` al abrir |
| 14 | Despliegue: `install()` + `find_package(libmapa)`, `examples/app_minima`, `desplegar.bat`, `check_data --export`, guarda contra Qt Network |
| 15 | Juego Qt 5: librería con qmake (`qmake/libmapa`, `libmapa.pri`), `desplegar_qt5.bat` y guía [`docs/DESPLIEGUE.md`](docs/DESPLIEGUE.md) |
| 16 | Análisis de elevación: perfil del terreno a lo largo de una ruta (`MapWidget::elevationProfile`) sobre el origen DEM existente |
| 17 | Visibilidad punto a punto (`MapWidget::lineOfSight`): línea de visión con altura de antenas y curvatura 4/3 |
| 18 | Viewshed 360° (`MapWidget::viewshed`): ángulo de cierre, horizonte y picos, y zona de visibilidad a una altura por azimut |
| 19 | Alertas de zona: un polígono vigilado avisa de los objetivos que entran o salen (`watchZone`, `targetEnteredZone`/`targetLeftZone`) |
| 20 | Escala gráfica (métrica o náutica) y cuadrícula de coordenadas rotulada (`setScaleBarVisible`, `setGraticuleVisible`) |
| 21 | Intercambio vectorial: importar/exportar entidades en GeoJSON, KML y GPX (`importVectorFile`, `exportVectorFile`) |
| 22 | Coordenadas UTM/MGRS (conversión, formato, lectura) y cuadrícula UTM; alertas de zona también para entidades punto, con resalte en el mapa |
| 23 | Historial completo de cada objetivo desde su origen (con hora), dibujado entero al seleccionarlo |
| 24 | Historial de objetivos a GPX con horas; exportar la vista a imagen o PDF; consultar qué hay en una zona marcada (y la demo, arreglada, lo usa) |
| 25 | Alertas de proximidad CPA/TCPA entre objetivos (velocidad estimada por la traza o dada por la app), con líneas de máximo acercamiento en el mapa |
| 26 | Anillos de distancia y marcaciones (fijos o colgados de objetivos); inicio y fin de las rutas GPX con su hora |
| 27 | Reproducción de historiales GPX en el tiempo (`TrackPlayer`); las capas temporales quedan fuera de deshacer |
| 28 | Medir superficie y perímetro en pantalla (`MapTool::MeasureArea`, `areaMeasured`) |
| 29 | Importar un fichero = una sola operación de deshacer; textos de Qt en español en la demo; filtro de objetivos (`setTargetFilter`) |
| 30 | Agrupar objetivos al alejar el zoom (`setTargetClustering`, `targetClusterClicked`) |
| 31 | MBTiles **vectoriales** (pbf/MVT, OpenMapTiles) como capa base: decodificador propio, estilo por defecto o JSON propio, pintado en paralelo, `vector_tile` |
| 32 | **Mapa híbrido**: el MBTiles vectorial encima de cualquier base; nombres de calles a lo largo de la calle y capas (grupos) que se encienden y apagan |

El producto final trabaja **solo con datos locales**, y la librería ya se puede
usar desde otra aplicación y llevar a un PC sin Qt. Detalles y decisiones en
[`docs/BITACORA.md`](docs/BITACORA.md) §47–50.

## Licencia

Este proyecto se distribuye bajo la **GNU General Public License v3.0 (GPLv3)**,
la misma licencia que usa [QCustomPlot](https://www.qcustomplot.com/), el motor
de dibujo del que depende el widget. El texto completo está en el fichero
[`LICENSE`](LICENSE).

```
Copyright (C) 2026 Alberto Feito

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
```

QCustomPlot en sí **no se incluye** en el repositorio (ver
[`third_party/qcustomplot/LEEME.md`](third_party/qcustomplot/LEEME.md)); se
enlaza desde tu propia copia. El núcleo (`libmapa_core`), sus tests y las
herramientas que no usan el widget siguen compilando sin él.
