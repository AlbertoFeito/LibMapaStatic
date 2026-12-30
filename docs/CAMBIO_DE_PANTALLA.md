# Cambio de pantalla de objetivos: qué entrega la app y en qué orden

*Emitido: domingo 29-11-2026; actualizado el mismo día (los sectores con dueño se ocultan con su
objetivo y hay halo por defecto). Vale para libmapa con las entregas de #51, #52, la de `MapTarget`
por objetivo (visibilidad, traza propia, halo, `removeTargetAttribute`) y esta última.*

Una app de seguimiento puede mostrar varias **informaciones** de objetivos, una cada vez, sobre
la misma capa (la de los objetivos de libmapa es una sola). Al cambiar de pantalla la app borra
los objetivos y carga los de la otra. Esta guía dice **qué tiene que guardar la app**, **qué
tiene que entregar a la librería** y **en qué orden**, para que no se pierda nada y no salten
alarmas falsas. Hay un ejemplo ejecutable: `examples/cambio_pantalla`.

## 1. Idea de fondo

- **La librería no recuerda lo que no se ve.** `clearTargets()` borra los objetivos, su traza y
  su historial. Lo que quiera conservarse de la pantalla que se va lo guarda **la app**.
- **El almacén es de la app.** Mientras una pantalla está oculta, la app sigue recibiendo sus
  datos y sigue acumulando posiciones y puntos de historial **en su propio almacén**; así funciona
  aunque el mapa no la esté mostrando. Al volver, entrega todo de una vez.
- **El historial se entrega con hora** (`TargetTrackPoint`: posición + hora). Sin hora no hay
  marca de origen, ni velocidad estimada, ni GPX con tiempos.
- **Los ids de objetivo son únicos entre pantallas** y nunca `-1`. Los sectores, los anillos y
  las marcaciones que cuelgan de un objetivo lo enlazan por su id: con un id repetido o asignado
  por la librería, reaparecerían colgados del objetivo equivocado.

## 2. Qué guarda la app, objetivo por objetivo

### 2.1 El `MapTarget` completo

Se guarda **el estado actual**, no el que se dio al crearlo: el operador pudo arrastrar el
formulario, la app pudo cambiar atributos, ocultar el objetivo... Lo más seguro es hacer la
foto **justo antes de cambiar**, con `mapa->targets()` (devuelve copias de los `MapTarget`, sin su
traza ni su historial).

| Campo de `MapTarget` | Qué es | Notas para el cambio |
|---|---|---|
| `id` | Identificador | **Único entre pantallas, ≥ 0.** Con `-1` la librería asigna uno nuevo y se rompe el enlace con sectores, anillos y marcaciones. |
| `position` | Dónde está ahora | Debe ser válida; con una posición inválida `addTarget` devuelve `-1` y no da de alta. |
| `headingDeg` | Rumbo (0 = norte, horario) | Orienta el símbolo. |
| `speed` | Velocidad informativa | La librería no la interpreta. |
| `label`, `labelContent` | Texto del rótulo (plano o por segmentos con color) | `labelContent` manda sobre `label` si tiene líneas. |
| `kind` | Clase que da la app | La usa el filtro (`TargetFilter::kinds`) y el símbolo. |
| `attributes` | Datos libres de la app | Para quitar uno: `removeTargetAttribute`, no un `QVariant()` inválido. |
| `color` | Símbolo (y traza, si no hay `trailColor`) | `setTargetColor` cambia solo el símbolo. |
| `trailColor` | Color **propio** de la traza (`std::optional<QColor>`) | Sin fijar = el de `color`. |
| `trailStyle`, `trailMinuteMarks` | Traza por puntos y minutos escritos | Viajan con el objetivo; las horas salen del historial entregado. |
| `trailAltitudeScale` | Escala **propia** de color por altura (`std::optional`) | Sin fijar = la global (`setDefaultTargetTrailAltitudeScale`); vacía = un solo color. |
| `labelVisible`, `trailVisible` | Mostrar rótulo / traza de este objetivo | |
| `labelOffsetPx`, `labelOffsetSet` | Desplazamiento **propio** del formulario | Si el operador lo arrastró, está aquí: por eso hay que leerlo de `targets()` y no de lo que se dio al crear. `targetLabelMoved` avisa de cada arrastre. |
| `visible` | `false` = oculto sin borrarlo | **Nuevo.** Viaja con el objetivo: si la app da de alta un `MapTarget` nuevo, vale lo que traiga. |
| `trailLength` | Longitud **propia** de la traza (`std::optional<int>`) | **Nuevo.** Sin fijar = vale la global. |
| `labelHaloColor` | Color **propio** del halo del rótulo (`std::optional<QColor>`) | **Nuevo.** Sin fijar = el halo por defecto (`setDefaultTargetLabelHaloColor`; al principio, el blanco de siempre); alfa 0 = sin halo. |

### 2.2 El historial

- `QVector<TargetTrackPoint> mapa->targetHistory(id)`: del **origen** a la posición más
  reciente, con la hora de cada punto. La app lo guarda y lo amplía con cada dato nuevo.
- Reglas de lo que se entrega: en **orden de tiempo**, con posición válida y **hora válida** (los
  puntos sin hora o con posición inválida se descartan).
- La siembra se guarda **tal cual**: no se le aplica la distancia mínima de
  `setTargetHistoryMinDistance`, que solo filtra lo que llega después. Si el historial es más
  largo que `setTargetHistoryLimit` (5000 por defecto), se aclara **una vez** (origen y último
  punto se conservan). Para conservarlo todo, **suba el tope antes de cargar**.
- Si un objetivo no tiene historial (es nuevo), se da de alta con `addTarget(objetivo, hora)`.

### 2.3 Lo que NO se conserva y la app debe volver a dar

| Qué | Por qué | Qué hace la app |
|---|---|---|
| Velocidad y rumbo **dados por la app** (`setTargetVelocity`) | `clearTargets()` los olvida | Volver a llamar a `setTargetVelocity(id, m/s, rumbo)` tras dar de alta cada objetivo que los tuviera. Si no, la librería los estima por el historial. |
| El objetivo **resaltado** | Un objetivo que no está no puede estar marcado | Si quiere uno resaltado, `setSelectedTarget(id)` al terminar la carga. |
| El formulario **agarrado** | Igual | Nada: se suelta. |
| Velocidad vertical dada por la app (`setTargetVerticalSpeed`) | Igual que la velocidad | Volver a darla, **dentro** de la carga. |
| La traza dibujada | Es una vista del historial | Nada: se reconstruye sola desde el historial entregado. |

## 3. Lo que NO hay que entregar: lo que la librería conserva

Todo esto sobrevive a `clearTargets(true)` y no hay que tocarlo (si cada pantalla necesita un valor
distinto, se fija al cambiar):

- **Ajustes globales de objetivos:** `setTargetLabelFormat`, `setDefaultTargetLabelOffset`,
  `setDefaultTargetLabelHaloColor` (el halo de los rótulos que no fijaron el suyo: así los objetivos
  nuevos y los reconstruidos en el cambio de pantalla nacen legibles sin guardar el halo en cada
  `MapTarget`), `setTargetLabelSelectionColor`, `setTargetLabelDragButton`, `setTargetTrailLength` (la global),
  `setTargetDetailBudget`, `setTargetClustering`, `setTargetSymbolProvider`,
  `setTargetHistoryLimit`, `setTargetHistoryMinDistance`, `setDefaultTargetTrailAltitudeScale`.
- **El filtro** (`setTargetFilter`): se mantiene y se reevalúa con cada objetivo que entra.
- **Las zonas vigiladas** (`watchZone`) y la **configuración de alertas** (`setProximityAlert`):
  se mantienen; sus estados internos se recalculan con la carga.
- **Anillos y marcaciones** (`RangeRings`, `BearingLine`) con `targetId` / `fromTarget` /
  `toTarget`: siguen en la capa. Mientras falta el objetivo no se dibujan, y reaparecen cuando
  vuelve uno con ese id.
- **Sectores y círculos con dueño** (`MapFeature::originTargetId`): con `clearTargets(true)`
  quedan **suspendidos** (existen, pero no se ven, no se pinchan y no cuentan como zona) y
  reaparecen sobre su objetivo cuando vuelve. Con `clearTargets()` se borran.
- **Las entidades** (zonas, redes, rótulos): no dependen de los objetivos. Si una pantalla necesita
  otras entidades, se muestran u ocultan por capas (`setFeatureLayerVisible`).

## 4. La secuencia

```cpp
// --- A. Mientras una pantalla está oculta (todo el tiempo, haya o no mapa visible) -----------
//     La app mantiene SU almacén: por cada objetivo, su MapTarget más reciente y su historial.
almacen[id].objetivo.position = nuevaPosicion;           // y headingDeg, attributes...
almacen[id].historia.append({nuevaPosicion, hora});      // posición + HORA, en orden
if (id esta en la pantalla visible)
    mapa->updateTarget(id, nuevaPosicion, rumbo, hora);  // camino rápido: O(1)

// --- B. Al irse de una pantalla: la foto de lo que el operador ha cambiado -------------------
for (const MapTarget &t : mapa->targets())               // estado ACTUAL: formulario arrastrado,
    almacen[t.id].objetivo = t;                          // visible, trailLength, halo, atributos...
// (el historial ya está al día en el almacén; si no, mapa->targetHistory(id))

// --- C. Al llegar a la otra: borrar y cargar en UNA carga silenciosa -------------------------
mapa->setTargetHistoryLimit(limite);                     // solo si el historial pasa de 5000
mapa->beginTargetLoad();                                 // sin alertas de zona ni de proximidad
mapa->clearTargets(true);                                // conserva sectores con dueño
for (const auto &g : pantallaNueva) {
    mapa->addTarget(g.objetivo, g.historia);             // MapTarget completo + historial con hora
    if (g.velocidadDada)                                 // lo que dio la app (no se conserva)
        mapa->setTargetVelocity(g.objetivo.id, g.velocidad, g.rumbo);
}
mapa->endTargetLoad();                                   // vuelven las alertas, con el estado al día
if (idResaltado >= 0)
    mapa->setSelectedTarget(idResaltado);                // opcional: el que el operador tenía marcado

// --- D. Ya en la nueva pantalla: el tiempo real de siempre ------------------------------------
mapa->updateTarget(id, posicion, rumbo, hora);
```

Si el objetivo no tiene historial: `mapa->addTarget(objetivo, hora)` (la firma de siempre).

### Qué pasa en cada paso

- **`beginTargetLoad` / `endTargetLoad`** (anidables): entre las dos no se emiten
  `targetEnteredZone`, `targetLeftZone`, `proximityAlertRaised` ni `proximityAlertCleared` (ni las de
  entidades punto). El estado interno **sí** se actualiza: al cerrar, `targetsInZone()` y
  `proximityAlerts()` dicen la verdad y las transiciones siguientes se emiten con normalidad.
- **`clearTargets(true)`** quita además el resaltado y el formulario agarrado (con sus señales).
- **`addTarget(objetivo, historia)`** da de alta con **todos** los campos del `MapTarget` (los nuevos
  incluidos) y siembra la historia: la traza dibujada es el final del historial, con **la longitud
  propia** del objetivo si la tiene.
- **Alertas de la pantalla oculta:** no saltan, porque sus objetivos no están en la librería (decisión
  aceptada). Si hiciera falta, las calcula la app.

### Objetivos eliminados y empezar de cero

Un objetivo eliminado mientras su pantalla estaba oculta deja su sector suspendido y sus anillos. La librería no puede
saberlo (para ella, uno eliminado y uno de otra pantalla son iguales): se lo dice la app con sus ids.

```cpp
mapa->removeTargetsAndOwned({id});              // eliminado con su pantalla oculta
mapa->removeTargetsAndOwned(idsDeLaPantalla);   // empezar de cero en UNA pantalla
```

No use `clearTargets()` para vaciar una sola pantalla: se lleva también los sectores suspendidos de las demás.

## 5. Los cambios de objetivo por objetivo, durante el uso

Con la pantalla visible, estas llamadas cambian **un** objetivo (y sus valores viajan en el
`MapTarget`, así que la app los recoge en la foto del paso B):

| Quiero... | Llamada | Notas |
|---|---|---|
| Ocultar un objetivo sin borrarlo | `setTargetVisible(id, false)` | No se dibuja ni se pincha; sus **anillos y marcaciones**, sus **sectores y círculos con dueño** (quedan suspendidos y reaparecen al mostrarlo, también a través de un cambio de pantalla) y las **líneas CPA** donde es extremo tampoco se ven. Sigue contando en zonas, en la **alerta CPA** (se sigue emitiendo), `targets()`, `targetHistory()` y la exportación. Le **quita el resaltado** (`targetSelectionChanged(-1)`). Manda sobre el filtro. |
| Saber si se ve | `isTargetVisible(id)` | Solo mira el flag del propio objetivo. |
| Traza más larga o más corta solo para uno | `setTargetTrailLengthFor(id, n)` | `n < 0` toda, `0` ninguna, `N` las últimas N. Al **ampliar** se reconstruye desde el historial al momento. No cambia el historial. |
| Volver a la traza global | `clearTargetTrailLengthFor(id)` | |
| Longitud que se aplica a uno | `targetTrailLengthFor(id)` | La propia o, si no, la global. |
| Un halo distinto para el rótulo de uno | `setTargetLabelHaloColor(id, color)` | Para un objetivo blanco: halo oscuro. Alfa 0 = sin halo. El grosor no cambia. |
| Volver al halo por defecto | `clearTargetLabelHaloColor(id)` | `targetLabelHaloColor(id)` da el propio o `nullopt`. |
| Un halo para todos los que no fijaron el suyo | `setDefaultTargetLabelHaloColor(color)` | El propio de un objetivo manda sobre este. Un color inválido vuelve al blanco de siempre; alfa 0 = sin halo. `defaultTargetLabelHaloColor()` da el que se aplica. Es un ajuste de la librería: sobrevive al cambio de pantalla. |
| Quitar un atributo | `removeTargetAttribute(id, clave)` | Borra la clave del mapa. `false` si no estaba. No reevalúa zonas ni toca la hora de la última actualización. |

`updateTarget` **no** toca `visible`, `trailLength` ni `labelHaloColor`. En cambio, un `addTarget`
con un `MapTarget` nuevo **sí** los repone a lo que traiga ese struct: por eso se guardan en el
almacén de la app.

## 6. Qué no hace (y por qué importa)

- **No persiste nada a disco:** tras reiniciar se empieza de cero. El almacén de la app vive en
  memoria; si hace falta sobrevivir a un reinicio, lo guarda la app.
- **Las alertas de zona y proximidad de una pantalla oculta no saltan.**
- **Memoria:** un punto de historial son 32 bytes (con la altura, desde la §199 de la bitácora); 1000 objetivos con 5000 puntos son unos 160 MB en
  la librería **más** la copia del almacén de la app (cifras estimadas, no medidas).
- **Coste medido** (Qt 5.14.2 en Linux, orientativo): 1000 objetivos de 5000 puntos con 150 sectores, unos 150 ms;
  con 3591 alertas CPA, unos 230 ms (bitácora §200). En MinGW está por medir.

## 7. Lista de comprobación antes de cambiar de pantalla

1. ¿Todos los objetivos tienen `id ≥ 0` y único entre pantallas?
2. ¿Cada historial lleva **hora** en todos sus puntos, y está en orden?
3. ¿La foto del paso B se hizo con `targets()` justo antes (formulario arrastrado, `visible`,
   `trailLength`, halo)?
4. ¿Se vuelve a dar `setTargetVelocity` a quien tenía velocidad de la app?
5. ¿Tiene `setTargetHistoryLimit` margen sobre el historial más largo? Con 5000 puntos y tope 5000, el siguiente dato lo
   aclara a la mitad (`targetHistoryLimit()` dice el tope actual).
6. ¿Todo va entre `beginTargetLoad` y `endTargetLoad`, y se usa `clearTargets(true)`?

Documentación relacionada: bitácora §188 (cambio de pantalla), §189 (clic, resaltado y rótulos),
§192 (cambios por objetivo) y §193 (sectores ocultos con su objetivo y halo por defecto); `docs/arquitectura.html`; ejemplo `examples/cambio_pantalla`.
