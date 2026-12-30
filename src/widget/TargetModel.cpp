#include "widget/TargetModel.h"

#include <algorithm>
#include <cmath>

namespace libmapa {

TargetModel::TargetModel(QObject *parent)
    : QObject(parent)
{
}

// Recorta la traza (rastro) de un objetivo segun el limite m_trailMax:
// < 0 la deja entera, 0 la borra, > 0 conserva solo las ultimas N posiciones
// (elimina por delante las mas viejas).
void TargetModel::podarTraza(Entry &e)
{
    const int largo = trailLengthOf(e);     // la propia del objetivo o, si no, la global
    if (largo < 0)
        return;                    // traza ilimitada: se guarda entera
    if (largo == 0) {
        e.trail.clear();
        e.trailTimes.clear();
        return;                    // sin traza
    }
    // Se recorta por delante: la traza guarda las ultimas 'largo' posiciones.
    if (e.trail.size() > largo) {
        e.trailTimes.remove(0, e.trail.size() - largo);
        e.trail.remove(0, e.trail.size() - largo);
    }
}

// Anade una posicion a la traza con su hora. Si es la misma que la ultima, el objetivo sigue
// ahi: solo se alarga su estancia.
void TargetModel::anotarTraza(Entry &e, const QGeoCoordinate &pos, qint64 msecs)
{
    if (trailLengthOf(e) == 0)
        return;
    if (!e.trail.isEmpty() && e.trail.last() == pos) {
        e.trailTimes.last().departure = std::max(e.trailTimes.last().departure, msecs);
        return;
    }
    e.trail.append(pos);
    e.trailTimes.append({ msecs, msecs });
    podarTraza(e);
}

// Rehace la traza con los ultimos 'largo' puntos del historial (< 0 = todos).
void TargetModel::rehacerTraza(Entry &e, int largo)
{
    const int n = int(e.history.size());
    const int desde = largo > 0 ? std::max(0, n - largo) : 0;
    e.trail.clear();
    e.trailTimes.clear();
    e.trail.reserve(n - desde + 1);
    e.trailTimes.reserve(n - desde + 1);
    for (int i = desde; i < n; ++i) {
        e.trail.append(e.history.at(i).coordinate());
        e.trailTimes.append({ e.history.at(i).msecs, e.history.at(i).msecs });
    }
}

// Anota una posicion en el historial del objetivo, con su hora (la dada o, si
// no es valida, la actual en UTC). Se salta si esta a menos de la distancia
// minima del ultimo punto anotado (un objetivo parado no llena la memoria), y
// si el historial se pasa del tope se aclara.
void TargetModel::anotarHistoria(Entry &e, const QGeoCoordinate &pos, const QDateTime &time)
{
    if (!pos.isValid())
        return;
    if (!e.history.isEmpty()) {
        const HistoryPoint &u = e.history.last();
        const QGeoCoordinate ultimo(u.lat, u.lon);
        if (ultimo.distanceTo(pos) < m_historyMinDist || ultimo == pos)
            return;
    }
    HistoryPoint p;
    p.lat = pos.latitude();
    p.lon = pos.longitude();
    p.msecs = time.isValid() ? time.toMSecsSinceEpoch() : QDateTime::currentMSecsSinceEpoch();
    p.alt = pos.altitude();
    e.history.append(p);
    aclararHistoria(e);
}

// Si el historial pasa del tope, quita uno de cada dos puntos INTERMEDIOS: el
// historial conserva su forma con la mitad de resolucion, y el origen (primer
// punto) y la posicion mas reciente (ultimo) se mantienen siempre.
void TargetModel::aclararHistoria(Entry &e) const
{
    while (e.history.size() > m_historyMax && e.history.size() > 2) {
        QVector<HistoryPoint> aclarado;
        aclarado.reserve(e.history.size() / 2 + 2);
        const int n = int(e.history.size());
        aclarado.append(e.history.first());
        for (int i = 2; i < n - 1; i += 2)
            aclarado.append(e.history.at(i));
        aclarado.append(e.history.last());
        e.history = aclarado;
    }
}

// Inserta o actualiza un objetivo. Si viene sin id (< 0) le asigna uno nuevo; si
// trae id, mantiene el contador por encima de el. Extiende la traza con la nueva
// posicion (si cambio) y emite changed() para que la vista repinte. Devuelve el
// id, o -1 si la coordenada no es valida.
qint64 TargetModel::upsert(MapTarget target, const QDateTime &time)
{
    if (!target.position.isValid())
        return -1;

    if (target.id < 0)
        target.id = m_nextId++;
    else
        m_nextId = std::max(m_nextId, target.id + 1);

    Entry &e = m_targets[target.id];
    e.target = target;
    // El historial se abre con el alta (ORIGEN) y se continua si ya existia.
    // Una sola lectura del reloj para historial y ultima hora: si no, podrian
    // diferir en un ms y la estima de velocidad tomaria este mismo punto.
    const QDateTime hora = time.isValid() ? time : QDateTime::currentDateTimeUtc();
    // La posicion inicial (o la nueva, si ya existia) abre/continua la traza.
    anotarTraza(e, target.position, hora.toMSecsSinceEpoch());
    anotarHistoria(e, target.position, hora);
    e.lastMsecs = hora.toMSecsSinceEpoch();

    emitChanged();
    return target.id;
}

// Mueve un objetivo existente a una nueva posicion (y rumbo, si no es NaN),
// alargando su traza. Camino rapido para refrescar posiciones sin reconstruir el
// objetivo entero. Devuelve false si el id no existe o la posicion no es valida.
bool TargetModel::update(qint64 id, const QGeoCoordinate &position,
                         double headingDeg, const QDateTime &time)
{
    if (!position.isValid())
        return false;
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;

    it->target.position = position;
    if (!std::isnan(headingDeg))
        it->target.headingDeg = headingDeg;

    const QDateTime hora = time.isValid() ? time : QDateTime::currentDateTimeUtc();
    anotarTraza(*it, position, hora.toMSecsSinceEpoch());
    anotarHistoria(*it, position, hora);
    it->lastMsecs = hora.toMSecsSinceEpoch();

    emitChanged();
    return true;
}

// Sustituye el historial de un objetivo por el que guardo la app (cambio de pantalla).
// No pasa por anotarHistoria: esos puntos ya fueron filtrados (o no) por quien los
// guardo, y la distancia minima los recortaria otra vez. La traza se rehace con el
// final del historial, para que lo dibujado y lo guardado cuenten lo mismo.
bool TargetModel::setHistory(qint64 id, const QVector<TargetTrackPoint> &points)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    Entry &e = *it;

    QVector<HistoryPoint> historia;
    historia.reserve(points.size() + 1);
    for (const TargetTrackPoint &p : points) {
        if (!p.position.isValid() || !p.time.isValid())
            continue;
        historia.append({p.position.latitude(), p.position.longitude(),
                         p.time.toMSecsSinceEpoch(), p.position.altitude()});
    }
    // El historial llega hasta donde esta el objetivo AHORA: si el ultimo punto dado
    // es otro, se cierra con la posicion actual y su hora (nunca anterior al ultimo).
    const QGeoCoordinate actual = e.target.position;
    if (historia.isEmpty() || historia.last().lat != actual.latitude()
        || historia.last().lon != actual.longitude()) {
        const qint64 ultima = historia.isEmpty() ? 0 : historia.last().msecs;
        const qint64 hora = e.lastMsecs > 0 ? e.lastMsecs : QDateTime::currentMSecsSinceEpoch();
        historia.append({actual.latitude(), actual.longitude(), std::max(hora, ultima),
                         actual.altitude()});
    }
    e.history = historia;
    aclararHistoria(e);
    e.lastMsecs = e.history.last().msecs;

    const int largo = trailLengthOf(e);
    if (largo != 0) {
        rehacerTraza(e, largo);
    } else {
        e.trail.clear();
        e.trailTimes.clear();
    }
    emitChanged();
    return true;
}

// Muestra u oculta un objetivo sin tocar nada mas: ocultar no es borrar.
bool TargetModel::setVisible(qint64 id, bool visible)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    if (it->target.visible == visible)
        return true;
    it->target.visible = visible;
    emitChanged();
    return true;
}

// Fija (o suelta) el rotulo de un objetivo: siempre visible, sin declutter ni presupuesto.
bool TargetModel::setLabelPinned(qint64 id, bool pinned)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    if (it->target.labelPinned == pinned)
        return true;
    it->target.labelPinned = pinned;
    emitChanged();
    return true;
}

// Fija o quita la escala de color por altura de la traza: solo cambia el dibujo. Una vacia se
// guarda tal cual: es la forma de excluir a un objetivo de la escala global.
bool TargetModel::setTrailAltitudeScale(qint64 id, std::optional<AltitudeColorScale> scale)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.trailAltitudeScale = std::move(scale);
    emitChanged();
    return true;
}

// Fija o quita la longitud propia de la traza de un objetivo. La traza es una VISTA del
// historial: al acortarla se recorta; al ampliarla se rehace con los ultimos puntos del
// historial (como setHistory), y si eso diera menos de lo que ya hay se deja lo que hay.
bool TargetModel::setTrailLength(qint64 id, std::optional<int> length)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    Entry &e = *it;
    e.target.trailLength = length;
    const int largo = trailLengthOf(e);
    if (largo == 0) {
        e.trail.clear();
        e.trailTimes.clear();
    } else if (largo < 0 || e.trail.size() < largo) {
        const QVector<QGeoCoordinate> habia = e.trail;
        const QVector<TrailTime> habiaHoras = e.trailTimes;
        rehacerTraza(e, largo);
        // El historial puede dejar fuera la ultima posicion (a menos de la distancia
        // minima del ultimo punto anotado): la traza llega siempre hasta donde esta.
        if (e.trail.isEmpty() || e.trail.last() != e.target.position) {
            e.trail.append(e.target.position);
            e.trailTimes.append({ e.lastMsecs, e.lastMsecs });
        } else {
            e.trailTimes.last().departure = std::max(e.trailTimes.last().departure, e.lastMsecs);
        }
        if (e.trail.size() <= habia.size()) {
            e.trail = habia;
            e.trailTimes = habiaHoras;
        }
        podarTraza(e);
    } else {
        podarTraza(e);
    }
    emitChanged();
    return true;
}

// Longitud de traza aplicable a un objetivo: la propia o la global.
int TargetModel::effectiveTrailLength(qint64 id) const
{
    const auto it = m_targets.constFind(id);
    return it != m_targets.cend() ? trailLengthOf(*it) : m_trailMax;
}

// Fija o quita el color propio del halo del rotulo de un objetivo.
bool TargetModel::setLabelHaloColor(qint64 id, std::optional<QColor> color)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.labelHaloColor = color;
    emitChanged();
    return true;
}

// Quita una clave de los atributos de un objetivo (no la deja con un QVariant invalido).
bool TargetModel::removeAttribute(qint64 id, const QString &key)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end() || it->target.attributes.remove(key) == 0)
        return false;
    emitChanged();
    return true;
}

// Cambia la etiqueta de texto de un objetivo. false si el id no existe.
bool TargetModel::setLabel(qint64 id, const QString &text)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.label = text;
    emitChanged();
    return true;
}

// Cambia el contenido por segmentos del rotulo de un objetivo (texto y color de cada
// segmento) sin tocar su traza ni su historial. Vacio = vuelve al texto plano \a label.
// false si el id no existe.
bool TargetModel::setLabelContent(qint64 id, const QVector<TargetLabelLine> &content)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.labelContent = content;
    emitChanged();
    return true;
}

// Cambia el desplazamiento de la etiqueta de un objetivo. false si el id no existe.
bool TargetModel::setLabelOffset(qint64 id, const QPointF &offsetPx)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.labelOffsetPx = offsetPx;
    it->target.labelOffsetSet = true;
    emitChanged();
    return true;
}

// Quita el desplazamiento propio de un objetivo: vuelve al por defecto.
bool TargetModel::clearLabelOffset(qint64 id)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.labelOffsetPx = QPointF(0.0, 0.0);
    it->target.labelOffsetSet = false;
    emitChanged();
    return true;
}

// Deja el desplazamiento propio exactamente como estaba (valor y marca).
bool TargetModel::restoreLabelOffset(qint64 id, const QPointF &offsetPx, bool set)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.labelOffsetPx = offsetPx;
    it->target.labelOffsetSet = set;
    emitChanged();
    return true;
}

// Cambia el desplazamiento por defecto de las etiquetas y repinta.
void TargetModel::setDefaultLabelOffsetPx(const QPointF &offsetPx)
{
    if (m_defaultLabelOffset == offsetPx)
        return;
    m_defaultLabelOffset = offsetPx;
    emitChanged();
}

// Cambia el halo por defecto de los rotulos y repinta. Un color invalido = el de siempre.
void TargetModel::setDefaultLabelHaloColor(const QColor &color)
{
    const QColor nuevo = color.isValid() ? color : QColor(255, 255, 255, 200);
    if (m_defaultLabelHalo == nuevo)
        return;
    m_defaultLabelHalo = nuevo;
    emitChanged();
}

// Cambia la escala global de color por altura y avisa para repintar.
void TargetModel::setDefaultTrailAltitudeScale(const AltitudeColorScale &scale)
{
    if (scale.isEmpty() && m_defaultTrailScale.isEmpty())
        return;
    m_defaultTrailScale = scale;
    emitChanged();
}

// Cambia el color del simbolo. La traza que seguia al simbolo se queda con el color de antes: el
// color del objetivo y el de su traza son cosas distintas.
bool TargetModel::setColor(qint64 id, const QColor &color)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end() || !color.isValid())
        return false;
    if (it->target.color == color)
        return true;
    if (!it->target.trailColor)
        it->target.trailColor = it->target.color;
    it->target.color = color;
    emitChanged();
    return true;
}

// Fija el color propio de la traza, o lo quita con uno invalido (vuelve a seguir al simbolo).
bool TargetModel::setTrailColor(qint64 id, const QColor &color)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.trailColor = color.isValid() ? std::optional<QColor>(color) : std::nullopt;
    emitChanged();
    return true;
}

// Traza en linea o por puntos: solo cambia el dibujo.
bool TargetModel::setTrailStyle(qint64 id, TargetTrailStyle style)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    if (it->target.trailStyle == style)
        return true;
    it->target.trailStyle = style;
    emitChanged();
    return true;
}

// Minutos sobre la traza: solo cambia el dibujo.
bool TargetModel::setTrailMinuteMarks(qint64 id, bool on)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    if (it->target.trailMinuteMarks == on)
        return true;
    it->target.trailMinuteMarks = on;
    emitChanged();
    return true;
}

// Fija (o reemplaza) un atributo libre de un objetivo. Es la via para colgar
// datos de dominio (AIS, ADS-B, telemetria...) sin que el modelo los interprete;
// quedan guardados dentro del MapTarget. false si el id no existe.
bool TargetModel::setAttribute(qint64 id, const QString &key, const QVariant &value)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return false;
    it->target.attributes.insert(key, value);
    emitChanged();
    return true;
}

// Devuelve el valor de un atributo del objetivo, o un QVariant invalido si no
// existe el id o la clave.
QVariant TargetModel::attribute(qint64 id, const QString &key) const
{
    auto it = m_targets.constFind(id);
    if (it == m_targets.constEnd())
        return {};
    return it->target.attributes.value(key);
}

// Elimina un objetivo (con su traza). false si no habia ninguno con ese id.
bool TargetModel::remove(qint64 id)
{
    if (m_targets.remove(id) == 0)
        return false;
    emitChanged();
    return true;
}

// Elimina TODOS los objetivos. No emite changed() si ya estaba vacio.
void TargetModel::clear()
{
    if (m_targets.isEmpty())
        return;
    m_targets.clear();
    emitChanged();
}

// Vacia la traza de un objetivo dejando solo su posicion actual como semilla.
void TargetModel::clearTrail(qint64 id)
{
    auto it = m_targets.find(id);
    if (it == m_targets.end())
        return;
    it->trail.clear();
    it->trail.append(it->target.position);
    it->trailTimes = { { it->lastMsecs, it->lastMsecs } };
    emitChanged();
}

// Devuelve el objetivo de un id, o nullopt si no existe.
std::optional<MapTarget> TargetModel::target(qint64 id) const
{
    auto it = m_targets.constFind(id);
    if (it == m_targets.constEnd())
        return std::nullopt;
    return it->target;
}

// Copia todos los objetivos (sin sus trazas) en un vector para la vista.
QVector<MapTarget> TargetModel::targets() const
{
    QVector<MapTarget> out;
    out.reserve(m_targets.size());
    for (const Entry &e : m_targets)
        out.append(e.target);
    return out;
}

// Devuelve la traza (rastro de posiciones) de un objetivo, vacia si no existe.
QVector<QGeoCoordinate> TargetModel::trail(qint64 id) const
{
    auto it = m_targets.constFind(id);
    if (it == m_targets.constEnd())
        return {};
    return it->trail;
}

// Historial completo (desde el origen) de un objetivo, con sus horas. Vacio si
// el id no existe.
QVector<TargetTrackPoint> TargetModel::history(qint64 id) const
{
    QVector<TargetTrackPoint> out;
    auto it = m_targets.constFind(id);
    if (it == m_targets.constEnd())
        return out;
    out.reserve(it->history.size());
    for (const HistoryPoint &p : it->history)
        out.append({ p.coordinate(),
                     QDateTime::fromMSecsSinceEpoch(p.msecs).toUTC() });
    return out;
}

// Origen: el primer punto del historial (donde se vio por primera vez).
TargetTrackPoint TargetModel::origin(qint64 id) const
{
    auto it = m_targets.constFind(id);
    if (it == m_targets.constEnd() || it->history.isEmpty())
        return {};
    const HistoryPoint &p = it->history.first();
    return { p.coordinate(), QDateTime::fromMSecsSinceEpoch(p.msecs).toUTC() };
}

// Cambia el tope del historial (minimo 2: origen y posicion actual) y aclara ya
// los historiales que lo superen.
void TargetModel::setHistoryMaxPoints(int maxPoints)
{
    m_historyMax = qMax(2, maxPoints);
    for (Entry &e : m_targets)
        aclararHistoria(e);
}

// Cambia la distancia minima entre puntos anotados (negativa = 0). Solo afecta
// a los puntos que lleguen a partir de ahora.
void TargetModel::setHistoryMinDistance(double meters)
{
    m_historyMinDist = qMax(0.0, meters);
}

// Fija el limite de puntos de traza para TODOS los objetivos y reajusta las
// trazas actuales al nuevo limite (< 0 ilimitada, 0 sin traza, > 0 ultimas N).
void TargetModel::setTrailMaxPoints(int maxPoints)
{
    // < 0 = traza ilimitada (toda); 0 = sin traza; > 0 = ultimas N posiciones.
    m_trailMax = maxPoints;
    for (Entry &e : m_targets)
        podarTraza(e);
    emitChanged();
}

// Hora de la ultima posicion de un objetivo (0 si no existe).
qint64 TargetModel::lastUpdateMsecs(qint64 id) const
{
    const auto it = m_targets.constFind(id);
    return it != m_targets.cend() ? it->lastMsecs : 0;
}

// Velocidad por la traza: del punto mas antiguo del historial dentro de la
// ventana (o, si no hay, del ultimo anterior a ella) a la posicion actual. El
// historial no anota movimientos de menos de historyMinDistance, asi que un
// objetivo que se para deja de crecer: con la posicion actual y su hora la
// estima baja sola a 0 en vez de quedarse con la ultima velocidad.
bool TargetModel::estimateVelocity(qint64 id, qint64 windowMs, double *speed,
                                   double *course) const
{
    const auto it = m_targets.constFind(id);
    if (it == m_targets.cend())
        return false;
    const Entry &e = *it;
    const qint64 ahora = e.lastMsecs;
    const HistoryPoint *desde = nullptr;
    for (int i = int(e.history.size()) - 1; i >= 0; --i) {
        const HistoryPoint &h = e.history.at(i);
        if (h.msecs >= ahora)
            continue;                      // el punto de esta misma posicion
        if (desde && h.msecs < ahora - windowMs)
            break;                         // ya tenemos el mas antiguo de la ventana
        desde = &h;
        if (h.msecs < ahora - windowMs)
            break;                         // ninguno en la ventana: el anterior
    }
    if (!desde)
        return false;
    const QGeoCoordinate origen(desde->lat, desde->lon);
    const double dist = origen.distanceTo(e.target.position);
    const double dt = double(ahora - desde->msecs) / 1000.0;
    if (dt <= 0.0)
        return false;
    if (speed)
        *speed = dist < m_historyMinDist ? 0.0 : dist / dt;
    if (course)
        *course = dist > 0.0 ? origen.azimuthTo(e.target.position) : e.target.headingDeg;
    return true;
}

// Avisa de un cambio, o lo anota si hay un lote abierto (se avisa una sola vez al cerrarlo).
void TargetModel::emitChanged()
{
    if (m_lote > 0)
        m_cambioEnLote = true;
    else
        emit changed();
}

// Abre un lote: mientras dure, los cambios no emiten `changed` (cada emision hace trabajar a
// quien escucha: p. ej. recorrer todas las entidades con dueno). Se puede anidar.
void TargetModel::beginBatch()
{
    ++m_lote;
}

// Cierra un lote; con el ultimo, si hubo cambios, emite `changed` UNA vez.
void TargetModel::endBatch()
{
    if (m_lote == 0)
        return;
    if (--m_lote == 0 && m_cambioEnLote) {
        m_cambioEnLote = false;
        emit changed();
    }
}

} // namespace libmapa
