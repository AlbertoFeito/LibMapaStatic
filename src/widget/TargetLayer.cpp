#include "widget/TargetLayer.h"
#include "widget/LabelPaint.h"

#include "geo/MapDecor.h"
#include "widget/LabelPlacement.h"
#include "widget/MapView.h"

#include <QDateTime>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>
#include <QPolygonF>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace libmapa {

namespace {
// Aspecto de la traza de los objetivos (la de un solo color y la de escala de altura).
constexpr int kAlfaTrazaUnica = 140;        // alfa del color unico: la traza no tapa el mapa
constexpr double kAnchoTraza = 1.5;         // grosor en pixeles
constexpr double kDecimacionTrazaPx = 2.0;  // se saltan puntos a menos de esto del anterior

constexpr double kDiametroPuntoTraza = 4.0;    // traza por puntos
constexpr double kDecimacionPuntosPx = 5.0;    // mas juntos que esto, los puntos serian una linea

// Puntos (en pixeles) que se pintan de una traza por puntos: sin los pegados al anterior.
void anadePunto(QPolygonF &puntos, const QPointF &p)
{
    if (puntos.isEmpty() || QLineF(puntos.last(), p).length() >= kDecimacionPuntosPx)
        puntos.append(p);
}

// Pluma redonda: drawPoints con ella pinta discos.
QPen plumaDePuntos(const QColor &color, double diametro)
{
    return QPen(color, diametro, Qt::SolidLine, Qt::RoundCap);
}

// Color de la traza y del recorrido: el propio o, si no se fijo, el del simbolo.
QColor trailColorOf(const MapTarget &t)
{
    return t.trailColor.value_or(t.color);
}
} // namespace

TargetLayer::TargetLayer(QCustomPlot *parent, TargetModel *model)
    : QCPLayerable(parent)
    , m_model(model)
{
    setAntialiased(true);

    // Agrupa las actualizaciones: aunque lleguen decenas de posiciones por
    // segundo, se repinta como mucho una vez cada 33 ms (~30 fps).
    m_repintar.setSingleShot(true);
    m_repintar.setInterval(33);
    connect(&m_repintar, &QTimer::timeout, this, [this] {
        QCPLayer *capa = layer();
        if (!capa)
            return;
        // La capa esta en modo BUFFERED (lo fija MapView): esto repinta SOLO
        // esta capa y recompone, sin rehacer teselas ni entidades.
        capa->replot();
    });

    if (m_model) {
        connect(m_model, &TargetModel::changed,
                this, &TargetLayer::programarRepintado);
    }
}

TargetLayer::~TargetLayer() = default;

// Inyecta la funcion que convierte lat/lon a coordenadas de EJE (la proyeccion
// de Mercator la aporta MapView). Sin ella se usa lon/lat directo como respaldo.
void TargetLayer::setAxisMapper(
    std::function<QPointF(const QGeoCoordinate &)> toAxis)
{
    m_toAxis = std::move(toAxis);
    programarRepintado();
}

// Registra el proveedor de simbolos de la aplicacion. Al cambiarlo se repinta
// para que el nuevo juego de iconos se vea de inmediato.
void TargetLayer::setSymbolProvider(TargetSymbolProvider provider)
{
    m_symbolProvider = std::move(provider);
    programarRepintado();
}

// Fija el objetivo resaltado y repinta.
void TargetLayer::setSelected(qint64 id)
{
    if (m_selected == id)
        return;
    m_selected = id;
    programarRepintado();
}

// Fija el formulario agarrado (o ninguno) y repinta. No toca la seleccion del
// objetivo: agarrar su formulario y elegir el objetivo son gestos distintos.
void TargetLayer::setLabelSelected(qint64 id)
{
    if (m_labelSelected == id)
        return;
    m_labelSelected = id;
    programarRepintado();
}

// Enciende/apaga el historial del objetivo seleccionado y repinta.
void TargetLayer::setSelectedHistoryVisible(bool on)
{
    if (m_historyVisible == on)
        return;
    m_historyVisible = on;
    programarRepintado();
}

// Fija el nivel de detalle para escalar a miles: topes de etiquetas y trazas.
void TargetLayer::setDetailBudget(int maxLabels, int maxTrails)
{
    m_labelBudget = maxLabels;
    m_trailBudget = maxTrails;
    programarRepintado();
}

// Pide un repintado coalescido: arranca el temporizador de 33 ms si no corre ya,
// de modo que una rafaga de actualizaciones se dibuje una sola vez (~30 fps).
void TargetLayer::programarRepintado()
{
    if (!m_repintar.isActive())
        m_repintar.start();
}

// Coordenada geografica -> pixel de pantalla: primero a eje (via m_toAxis) y
// luego a pixel con los ejes de QCustomPlot. Punto nulo si no hay plot o la
// coordenada no es valida.
QPointF TargetLayer::screenPos(const QGeoCoordinate &c) const
{
    QCustomPlot *plot = parentPlot();
    if (!plot || !c.isValid())
        return {};
    const QPointF eje = m_toAxis ? m_toAxis(c)
                                 : QPointF(c.longitude(), c.latitude());
    return QPointF(plot->xAxis->coordToPixel(eje.x()),
                   plot->yAxis->coordToPixel(eje.y()));
}

// Gancho de QCustomPlot: aplica el hint de antialiasing de esta capa.
void TargetLayer::applyDefaultAntialiasingHint(QCPPainter *painter) const
{
    applyAntialiasingHint(painter, mAntialiased, QCP::aeAll);
}

// Pinta los objetivos visibles en dos pasadas para escalar a MILES:
//   1) culling: recoge solo los que caen en pantalla (con margen) y su posicion.
//   2) nivel de detalle: si hay demasiados visibles, se dejan de dibujar las
//      etiquetas y/o las trazas (que a esa densidad son una mancha ilegible y
//      lo mas caro de pintar); el simbolo se dibuja siempre.
// Asi, pocos objetivos salen con todo el detalle y miles siguen fluidos.
void TargetLayer::draw(QCPPainter *painter)
{
    QCustomPlot *plot = parentPlot();
    if (!plot || !m_model)
        return;

    // --- Pasada 1: culling ---------------------------------------------------
    const QRectF margen = QRectF(plot->viewport()).adjusted(-256, -256, 256, 256);
    m_visibles.clear();
    for (const TargetModel::Entry &e : m_model->entries()) {
        if (!e.target.position.isValid())
            continue;
        if (!e.target.visible)
            continue;                          // oculto a mano: ni se dibuja ni se agrupa
        if (!m_filterDim && m_filteredOut.contains(e.target.id))
            continue;                          // oculto por el filtro de la app
        const QPointF pos = screenPos(e.target.position);
        if (margen.contains(pos))
            m_visibles.append({&e, pos});
    }

    // --- Agrupacion: los montones se dibujan como un circulo con el numero ---
    // La rejilla se ancla en un punto fijo del mundo (0,0 geografico) pasado a
    // pixeles: al desplazar el mapa los grupos no cambian, solo al cambiar de
    // zoom. El seleccionado y los atenuados quedan siempre sueltos.
    m_clusterHits.clear();
    m_clustered.clear();
    const MapView *vista = qobject_cast<const MapView *>(plot);
    const bool agrupar = m_clustering.enabled
        && (m_clustering.maxZoom < 0 || !vista || vista->zoom() <= m_clustering.maxZoom);
    if (agrupar) {
        QVector<QPointF> pts;
        QVector<int> indices;            // posicion en m_visibles de cada punto
        for (int i = 0; i < m_visibles.size(); ++i) {
            const qint64 id = m_visibles.at(i).first->target.id;
            if (id == m_selected || (m_filterDim && m_filteredOut.contains(id)))
                continue;
            pts.append(m_visibles.at(i).second);
            indices.append(i);
        }
        const double celda = std::clamp(m_clustering.cellPixels, 16, 512);
        const auto grupos = MapDecor::clusterPoints(pts, celda,
                                                    std::max(2, m_clustering.minTargets),
                                                    screenPos(QGeoCoordinate(0.0, 0.0)));
        for (const MapDecor::PointCluster &g : grupos) {
            ClusterHit h;
            h.center = g.center;
            h.radius = 11.0 + 4.0 * std::log10(double(g.members.size()));
            for (int k : g.members) {
                const qint64 id = m_visibles.at(indices.at(k)).first->target.id;
                h.ids.append(id);
                m_clustered.insert(id);
            }
            m_clusterHits.append(h);
        }
        if (!m_clustered.isEmpty()) {
            QVector<std::pair<const TargetModel::Entry *, QPointF>> sueltos;
            sueltos.reserve(m_visibles.size() - m_clustered.size());
            for (const auto &v : m_visibles)
                if (!m_clustered.contains(v.first->target.id))
                    sueltos.append(v);
            m_visibles = sueltos;
        }
    }

    // --- Nivel de detalle segun cuantos hay visibles -------------------------
    const int visibles = int(m_visibles.size());
    const bool conEtiquetas = m_labelBudget > 0 && visibles <= m_labelBudget;
    const bool conTrazas    = m_trailBudget > 0 && visibles <= m_trailBudget;

    m_lastDrawn = visibles;
    m_lastLabels = 0;
    m_lastTrails = 0;
    m_labelCells.clear();
    m_lastMinuteLabels.clear();
    m_labelBoxes.clear();   // cajas de etiqueta de este frame, para hit-test

    // Historial del seleccionado, debajo de todo y FUERA del culling: aunque el
    // objetivo este fuera de pantalla, su recorrido (y su origen) puede cruzarla.
    if (m_historyVisible && m_selected >= 0) {
        const auto it = m_model->entries().constFind(m_selected);
        if (it != m_model->entries().constEnd() && it->target.visible)
            drawHistory(painter, *it);
    }

    // --- Pasada 2: dibujo ----------------------------------------------------
    for (const auto &v : m_visibles) {
        const bool sel = (v.first->target.id == m_selected);
        // Atenuado por el filtro: tenue, sin traza ni rotulo (salvo si esta
        // seleccionado, que se ve normal: lo ha elegido el usuario).
        const bool tenue = m_filterDim && !sel && m_filteredOut.contains(v.first->target.id);
        if (tenue) {
            painter->save();
            painter->setOpacity(0.25);
        }
        // Atenuado por antiguedad (opt-in): solo la opacidad; el seleccionado se ve normal.
        const auto edad = (!tenue && !sel && !m_ageOpacity.isEmpty())
                              ? m_ageOpacity.constFind(v.first->target.id)
                              : m_ageOpacity.constEnd();
        const bool porEdad = edad != m_ageOpacity.constEnd();
        if (porEdad) {
            painter->save();
            painter->setOpacity(edad.value());
        }
        const bool sinRotuloPorClase = !m_labelKindsHidden.isEmpty()
                                       && m_labelKindsHidden.contains(v.first->target.kind);
        // Por puntos o con minutos: lo pidio el operador, no lo apaga el presupuesto.
        const bool trazaPedida = v.first->target.trailStyle != TargetTrailStyle::Line
                                 || v.first->target.trailMinuteMarks;
        drawTarget(painter, *v.first, v.second, (conTrazas || trazaPedida) && !tenue,
                   conEtiquetas && !tenue && !sinRotuloPorClase, sel, m_labelCells);
        if (tenue || porEdad)
            painter->restore();
    }

    // Los grupos, encima de los sueltos (son lo que resume la escena).
    for (const ClusterHit &h : m_clusterHits)
        drawCluster(painter, h.center, int(h.ids.size()));

    // Alertas de proximidad, ENCIMA de los objetivos (son el aviso que no debe
    // quedar tapado) y fuera del culling: el punto de encuentro puede estar en
    // pantalla aunque los dos objetivos aun no lo esten.
    if (!m_proximity.isEmpty())
        drawProximity(painter);
}

// Cambia la agrupacion y repinta.
void TargetLayer::setClustering(const TargetClustering &c)
{
    m_clustering = c;
    programarRepintado();
}

// Grupo bajo el pixel (el mas cercano a su centro si se solapan), o vacio.
QVector<qint64> TargetLayer::clusterAt(const QPoint &pixel) const
{
    const ClusterHit *mejor = nullptr;
    double mejorD = 0.0;
    for (const ClusterHit &h : m_clusterHits) {
        const double d = QLineF(h.center, QPointF(pixel)).length();
        if (d <= h.radius + 2.0 && (!mejor || d < mejorD)) {
            mejor = &h;
            mejorD = d;
        }
    }
    return mejor ? mejor->ids : QVector<qint64>();
}

// Un grupo: circulo del color de la agrupacion con halo claro y el numero de
// objetivos dentro. El radio crece con el logaritmo del numero (10 o 1000 se
// distinguen sin que los grandes tapen el mapa).
void TargetLayer::drawCluster(QPainter *painter, const QPointF &center, int count) const
{
    const double r = 11.0 + 4.0 * std::log10(double(count));
    const QColor c = m_clustering.color;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(c.red(), c.green(), c.blue(), 70));
    painter->drawEllipse(center, r + 5.0, r + 5.0);
    painter->setBrush(c);
    painter->setPen(QPen(Qt::white, 1.5));
    painter->drawEllipse(center, r, r);
    QFont f = painter->font();
    f.setPointSizeF(count >= 1000 ? 7.0 : 8.5);
    f.setBold(true);
    painter->setFont(f);
    painter->setPen(Qt::white);
    painter->drawText(QRectF(center.x() - r, center.y() - r, 2 * r, 2 * r), Qt::AlignCenter,
                      QString::number(count));
    painter->restore();
}

// Guarda que objetivos no pasan el filtro y como mostrarlos, y repinta si cambio.
void TargetLayer::setFilteredOut(const QSet<qint64> &ids, bool dim)
{
    if (ids == m_filteredOut && dim == m_filterDim)
        return;
    m_filteredOut = ids;
    m_filterDim = dim;
    programarRepintado();
}

// Guarda las clases sin rotulo y repinta si cambio.
void TargetLayer::setLabelKindsHidden(const QSet<QString> &kinds)
{
    if (kinds == m_labelKindsHidden)
        return;
    m_labelKindsHidden = kinds;
    programarRepintado();
}

// Guarda la opacidad por antiguedad de cada objetivo y repinta si cambio.
void TargetLayer::setAgeOpacity(const QHash<qint64, double> &opacity)
{
    if (opacity == m_ageOpacity)
        return;
    m_ageOpacity = opacity;
    programarRepintado();
}

// Guarda las lineas CPA de los pares en alerta y pide repintar.
void TargetLayer::setProximityLines(const QVector<ProximityLine> &lines)
{
    m_proximity = lines;
    programarRepintado();
}

// Cada par en alerta: discontinua de cada objetivo a donde estara en el CPA, la
// distancia minima entre esos dos puntos en continua (con un punto en cada
// extremo) y el rotulo en su centro. Lo que se ve es "por donde se cruzan y a
// cuanto", sin tener que leer numeros.
void TargetLayer::drawProximity(QPainter *painter) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QFont f = painter->font();
    f.setPointSizeF(8.0);
    f.setBold(true);
    painter->setFont(f);
    const QFontMetrics fm(f);
    const QColor c = m_proximityColor;
    QVector<QRectF> ocupadas;          // rotulos ya puestos en este dibujado

    for (const ProximityLine &l : m_proximity) {
        const auto ia = m_model->entries().constFind(l.a);
        const auto ib = m_model->entries().constFind(l.b);
        if (ia == m_model->entries().constEnd() || ib == m_model->entries().constEnd())
            continue;
        // Con un extremo oculto no se dibuja por donde se cruzan (la alerta sigue en
        // proximityAlerts y en sus senales: solo se silencia el dibujo).
        if (!ia->target.visible || !ib->target.visible)
            continue;
        const QPointF pa = screenPos(ia->target.position);
        const QPointF pb = screenPos(ib->target.position);
        const QPointF ca = l.cpaA.isValid() ? screenPos(l.cpaA) : pa;
        const QPointF cb = l.cpaB.isValid() ? screenPos(l.cpaB) : pb;

        QPen discontinua(c, 1.6, Qt::DashLine);
        painter->setPen(discontinua);
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(pa, ca);
        painter->drawLine(pb, cb);

        painter->setPen(QPen(QColor(255, 255, 255, 190), 5.0, Qt::SolidLine, Qt::RoundCap));
        painter->drawLine(ca, cb);
        painter->setPen(QPen(c, 2.6, Qt::SolidLine, Qt::RoundCap));
        painter->drawLine(ca, cb);
        painter->setBrush(c);
        painter->setPen(QPen(Qt::white, 1.2));
        painter->drawEllipse(ca, 3.5, 3.5);
        painter->drawEllipse(cb, 3.5, 3.5);

        if (!l.label.isEmpty()) {
            const QPointF medio = (ca + cb) / 2.0;
            const QRectF caja(medio.x() + 6.0, medio.y() - fm.height() - 4.0,
                              fm.horizontalAdvance(l.label) + 8.0, fm.height() + 3.0);
            // Con muchas alertas juntas, un rotulo que pisaria a otro se omite:
            // la linea sigue viendose y el detalle esta en proximityAlerts().
            const QRectF holgada = caja.adjusted(-2.0, -2.0, 2.0, 2.0);
            if (std::any_of(ocupadas.cbegin(), ocupadas.cend(),
                            [&holgada](const QRectF &r) { return r.intersects(holgada); }))
                continue;
            ocupadas.append(caja);
            LabelPaint::caja(painter, caja,
                             LabelPaint::elegir(m_labelBox.background, QColor(255, 255, 255, 225)),
                             LabelPaint::elegir(m_labelBox.borderColor, c),
                             m_labelBox.borderColor.isValid() ? m_labelBox.borderWidth : 1.0, 3.0);
            LabelPaint::texto(painter, caja, l.label, c.darker(140), m_labelBox.haloColor,
                              m_labelBox.haloWidth);
        }
    }
    painter->restore();
}

// Dibuja el historial completo de un objetivo, del ORIGEN a la posicion actual:
// linea del color del objetivo sobre un halo blanco (se ve sobre cualquier
// fondo), decimada a ~1.5 px (o puntos, si su traza va por puntos), y en el origen un cuadro con la hora en que se vio
// por primera vez. Es lo que permite saber de donde vino.
void TargetLayer::drawHistory(QPainter *painter, const TargetModel::Entry &e) const
{
    if (e.history.isEmpty())
        return;
    QPolygonF linea;
    linea.reserve(e.history.size() + 1);
    QPointF ultimo;
    for (const TargetModel::HistoryPoint &h : e.history) {
        const QPointF p = screenPos(QGeoCoordinate(h.lat, h.lon));
        if (linea.isEmpty() || QLineF(ultimo, p).length() >= 1.5) {
            linea.append(p);
            ultimo = p;
        }
    }
    // Hasta la posicion actual (el ultimo punto anotado puede ir un poco detras).
    linea.append(screenPos(e.target.position));

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(Qt::NoBrush);
    if (e.target.trailStyle == TargetTrailStyle::Points) {
        QPolygonF puntos;
        for (const QPointF &p : linea)
            anadePunto(puntos, p);
        painter->setPen(plumaDePuntos(QColor(255, 255, 255, 170), kDiametroPuntoTraza + 2.5));
        painter->drawPoints(puntos);
        painter->setPen(plumaDePuntos(trailColorOf(e.target), kDiametroPuntoTraza));
        painter->drawPoints(puntos);
    } else if (linea.size() >= 2) {
        QPen halo(QColor(255, 255, 255, 170), 4.5);
        halo.setJoinStyle(Qt::RoundJoin);
        painter->setPen(halo);
        painter->drawPolyline(linea);
        QPen pen(trailColorOf(e.target), 2.0);
        pen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(pen);
        painter->drawPolyline(linea);
    }

    if (e.target.trailMinuteMarks) {
        QVector<QPointF> puntos;
        QVector<TargetModel::TrailTime> horas;
        puntos.reserve(e.history.size() + 1);
        horas.reserve(e.history.size() + 1);
        for (const TargetModel::HistoryPoint &h : e.history) {
            puntos.append(screenPos(QGeoCoordinate(h.lat, h.lon)));
            horas.append({ h.msecs, h.msecs });
        }
        const TargetModel::HistoryPoint &u = e.history.last();
        if (u.lat == e.target.position.latitude() && u.lon == e.target.position.longitude()) {
            horas.last().departure = std::max(u.msecs, e.lastMsecs);
        } else {
            puntos.append(screenPos(e.target.position));
            horas.append({ e.lastMsecs, e.lastMsecs });
        }
        drawMinuteMarks(painter, puntos, horas, trailColorOf(e.target));
    }

    // Marca del origen: cuadro hueco + "origen HH:mm:ss" (hora local).
    const TargetModel::HistoryPoint &o = e.history.first();
    const QPointF po = screenPos(QGeoCoordinate(o.lat, o.lon));
    const QRectF cuadro(po.x() - 5.0, po.y() - 5.0, 10.0, 10.0);
    painter->setPen(QPen(Qt::white, 4.0));
    painter->drawRect(cuadro);
    painter->setPen(QPen(trailColorOf(e.target).darker(130), 2.0));
    painter->drawRect(cuadro);
    const QString txt = tr("origen %1").arg(
        QDateTime::fromMSecsSinceEpoch(o.msecs).toString(QStringLiteral("HH:mm:ss")));
    QFont f = painter->font();
    f.setPointSizeF(8.0);
    painter->setFont(f);
    const QFontMetrics fm(f);
    const QRectF caja(po.x() + 8.0, po.y() - fm.height() / 2.0 - 1.0,
                      fm.horizontalAdvance(txt) + 6.0, fm.height() + 2.0);
    painter->fillRect(caja, QColor(255, 255, 255, 200));
    painter->setPen(Qt::black);
    painter->drawText(caja, Qt::AlignCenter, txt);
    painter->restore();
}

// Tramos de una misma banda de altura: banda por la altura media de cada segmento, y un
// tramo nuevo cada vez que cambia (el punto del cambio cierra uno y abre el siguiente).
QVector<TargetLayer::TrailRun> TargetLayer::altitudeRuns(const QVector<QGeoCoordinate> &trail,
                                                         const AltitudeColorScale &scale)
{
    QVector<TrailRun> tramos;
    for (int i = 1; i < trail.size(); ++i) {
        const double a = trail.at(i - 1).altitude(), b = trail.at(i).altitude();
        // Sin altura en un extremo no hay media: el segmento va sin banda (NaN -> -1).
        const int banda = scale.bandFor((a + b) / 2.0);
        if (!tramos.isEmpty() && tramos.last().band == banda)
            tramos.last().last = i;
        else
            tramos.append({ i - 1, i, banda });
    }
    return tramos;
}

// Dibuja la traza por tramos de banda de altura, cada uno con su color (o el color unico del
// objetivo si no tiene banda), con el mismo grosor y la misma decimacion que la de un color. El
// ultimo punto de cada tramo se dibuja siempre, para que tramos vecinos queden unidos.
void TargetLayer::drawTrailByAltitude(QPainter *painter, const TargetModel::Entry &e) const
{
    const MapTarget &t = e.target;
    const AltitudeColorScale &escala = m_model->effectiveTrailAltitudeScale(t);
    const QVector<TrailRun> tramos = altitudeRuns(e.trail, escala);
    QColor colorUnico = trailColorOf(t);
    colorUnico.setAlpha(kAlfaTrazaUnica);
    painter->setBrush(Qt::NoBrush);
    painter->setRenderHint(QPainter::Antialiasing, false);
    bool dibujada = false;
    for (const TrailRun &tramo : tramos) {
        QPolygonF linea;
        linea.reserve(tramo.last - tramo.first + 1);
        for (int i = tramo.first; i <= tramo.last; ++i) {
            const QPointF p = screenPos(e.trail.at(i));
            if (linea.isEmpty() || i == tramo.last
                || QLineF(linea.last(), p).length() >= kDecimacionTrazaPx)
                linea.append(p);
        }
        if (linea.size() < 2)
            continue;
        QPen pen(tramo.band >= 0 ? escala.bands.at(tramo.band).color : colorUnico);
        pen.setWidthF(kAnchoTraza);
        painter->setPen(pen);
        painter->drawPolyline(linea);
        dibujada = true;
    }
    painter->setRenderHint(QPainter::Antialiasing, true);
    if (dibujada)
        ++m_lastTrails;
}

// Traza por puntos: uno por posicion recibida, sin linea. Con escala de altura, cada punto con el
// color de su propia banda; los seguidos del mismo color se pintan de una vez.
void TargetLayer::drawTrailPoints(QPainter *painter, const TargetModel::Entry &e) const
{
    const AltitudeColorScale &escala = m_model->effectiveTrailAltitudeScale(e.target);
    QColor colorUnico = trailColorOf(e.target);
    colorUnico.setAlpha(kAlfaTrazaUnica);
    QPolygonF puntos;
    int banda = -1;
    const auto pinta = [&] {
        if (puntos.isEmpty())
            return;
        painter->setPen(plumaDePuntos(banda >= 0 ? escala.bands.at(banda).color : colorUnico,
                                      kDiametroPuntoTraza));
        painter->drawPoints(puntos);
        puntos.clear();
    };
    QPointF ultimo;
    bool primero = true;
    for (const QGeoCoordinate &c : e.trail) {
        const QPointF p = screenPos(c);
        if (!primero && QLineF(ultimo, p).length() < kDecimacionPuntosPx)
            continue;
        const int b = escala.bandFor(c.altitude());
        if (b != banda) {
            pinta();
            banda = b;
        }
        puntos.append(p);
        ultimo = p;
        primero = false;
    }
    pinta();
    ++m_lastTrails;
}

// Minutos en punto de una traza. La hora en ms UTC es multiplo de 60 000 en cada minuto en punto,
// tambien en hora local (los husos son de minutos enteros).
QVector<TargetLayer::MinuteMark> TargetLayer::minuteMarks(
    const QVector<TargetModel::TrailTime> &times)
{
    constexpr qint64 kMinuto = 60 * 1000;
    constexpr qint64 kHuecoMaximo = 24 * 60 * kMinuto;
    QVector<MinuteMark> marcas;
    // Minutos en (desde, hasta]: repartidos por el camino a 'i' o, si esta quieto, en 'i'.
    const auto anade = [&marcas](int i, qint64 desde, qint64 hasta, bool quieto) {
        if (hasta <= desde || hasta - desde > kHuecoMaximo)
            return;
        qint64 m = desde - desde % kMinuto;
        while (m <= desde)
            m += kMinuto;
        for (; m <= hasta; m += kMinuto)
            marcas.append({ i, quieto ? 1.0 : double(m - desde) / double(hasta - desde), m });
    };
    for (int i = 0; i < times.size(); ++i) {
        if (i > 0)
            anade(i, times.at(i - 1).departure, times.at(i).arrival, false);
        anade(i, times.at(i).arrival, times.at(i).departure, true);
    }
    return marcas;
}

// Escribe los minutos sobre la traza: una rayita que la cruza y, al lado, el minuto (o la hora
// completa al cambiar de hora), en hora local. Cuando no caben, ganan los mas redondos; un minuto
// sin sitio para el texto conserva la rayita si no pisa a otra.
void TargetLayer::drawMinuteMarks(QPainter *painter, const QVector<QPointF> &points,
                                  const QVector<TargetModel::TrailTime> &times,
                                  const QColor &color) const
{
    QCustomPlot *plot = parentPlot();
    if (!plot || points.size() != times.size())
        return;
    struct Marca {
        QPointF p;
        QPointF normal;     // perpendicular a la traza, unitaria
        QString texto;
        int rango;          // 0 = hora en punto ... 5 = minuto cualquiera
    };
    const QRectF pantalla = QRectF(plot->viewport()).adjusted(-20, -20, 20, 20);
    QVector<Marca> marcas;
    for (const MinuteMark &m : minuteMarks(times)) {
        const QPointF b = points.at(m.index);
        const QPointF a = m.index > 0 ? points.at(m.index - 1) : b;
        const QPointF p = a + (b - a) * m.fraction;
        if (!pantalla.contains(p))
            continue;
        const double largo = QLineF(a, b).length();
        const QPointF n = largo > 0.1 ? QPointF(-(b - a).y(), (b - a).x()) / largo : QPointF(1.0, 0.0);
        const QTime hora = QDateTime::fromMSecsSinceEpoch(m.msecs).time();
        const int min = hora.minute();
        const int rango = min == 0 ? 0 : min % 30 == 0 ? 1 : min % 15 == 0 ? 2
                        : min % 10 == 0 ? 3 : min % 5 == 0 ? 4 : 5;
        marcas.append({ p, n, hora.toString(min == 0 ? QStringLiteral("HH:mm") : QStringLiteral("mm")),
                        rango });
    }
    if (marcas.isEmpty())
        return;
    std::stable_sort(marcas.begin(), marcas.end(),
                     [](const Marca &x, const Marca &y) { return x.rango < y.rango; });

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(Qt::NoBrush);
    QFont f = painter->font();
    f.setPointSizeF(8.0);
    f.setBold(false);
    painter->setFont(f);
    const QFontMetricsF fm(f);
    QColor tinta = color.darker(130);
    tinta.setAlpha(255);
    QVector<QRectF> ocupadas;       // rotulos ya puestos
    QVector<QPointF> rayitas;
    for (const Marca &m : marcas) {
        const bool pegada = std::any_of(rayitas.cbegin(), rayitas.cend(), [&m](const QPointF &q) {
            return QLineF(q, m.p).length() < 4.0;
        });
        if (pegada)
            continue;
        rayitas.append(m.p);
        const double media = m.rango == 0 ? 6.0 : 4.0;
        painter->setPen(QPen(QColor(255, 255, 255, 190), 3.5));
        painter->drawLine(m.p - m.normal * media, m.p + m.normal * media);
        painter->setPen(QPen(tinta, 1.5));
        painter->drawLine(m.p - m.normal * media, m.p + m.normal * media);

        const QSizeF tam(fm.horizontalAdvance(m.texto) + 2.0, fm.height());
        // Separacion a la que la caja no toca la rayita, venga la traza en la direccion que venga.
        const double lejos = media + 2.0 + std::abs(m.normal.x()) * tam.width() / 2.0
                             + std::abs(m.normal.y()) * tam.height() / 2.0;
        const QPointF centro = m.p + m.normal * lejos;
        const QRectF caja(centro.x() - tam.width() / 2.0, centro.y() - tam.height() / 2.0,
                          tam.width(), tam.height());
        if (std::any_of(ocupadas.cbegin(), ocupadas.cend(),
                        [&caja](const QRectF &q) { return q.intersects(caja); }))
            continue;
        ocupadas.append(caja);
        LabelPaint::texto(painter, caja, m.texto, tinta, QColor(255, 255, 255, 220), 1.5);
        m_lastMinuteLabels.append(m.texto);
    }
    painter->restore();
}

// Dibuja UN objetivo ya situado en 'pos': su traza (si drawTrail), su simbolo
// (icono de la app o galon por defecto) y su etiqueta (si drawLabel y la celda
// de pantalla esta libre: declutter). El culling ya lo hizo draw().
void TargetLayer::drawTarget(QPainter *painter, const TargetModel::Entry &e,
                             const QPointF &pos, bool drawTrail, bool drawLabel,
                             bool selected, QSet<qint64> &labelCells) const
{
    const MapTarget &t = e.target;

    // Halo del objetivo resaltado: un aro bajo el simbolo para que se vea cual
    // esta seleccionado.
    if (selected) {
        const double rr = m_symbolPx * 1.9;
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(255, 210, 0), 2.2));
        painter->drawEllipse(pos, rr, rr);
    }

    // --- Traza -------------------------------------------------------------
    if (drawTrail && t.trailVisible && e.trail.size() >= 2
        && t.trailStyle == TargetTrailStyle::Points) {
        drawTrailPoints(painter, e);
    } else if (drawTrail && t.trailVisible && e.trail.size() >= 2
        && !m_model->effectiveTrailAltitudeScale(t).isEmpty()) {
        drawTrailByAltitude(painter, e);
    } else if (drawTrail && t.trailVisible && e.trail.size() >= 2) {
        // Decimacion: se saltan los puntos que caen a menos de 2 px del ultimo
        // dibujado. Al alejar el zoom una traza larga son muchos puntos pegados;
        // dibujar la mitad no se nota y ahorra la mayor parte del coste.
        QPolygonF linea;
        linea.reserve(e.trail.size());
        QPointF ultimo;
        bool primero = true;
        for (const QGeoCoordinate &c : e.trail) {
            const QPointF p = screenPos(c);
            if (primero || QLineF(ultimo, p).length() >= kDecimacionTrazaPx) {
                linea.append(p);
                ultimo = p;
                primero = false;
            }
        }
        if (linea.size() >= 2) {
            QColor colorTraza = trailColorOf(t);
            colorTraza.setAlpha(kAlfaTrazaUnica);
            QPen pen(colorTraza);
            pen.setWidthF(kAnchoTraza);
            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);
            // La traza sin suavizado: con miles de objetivos es donde mas se nota.
            painter->setRenderHint(QPainter::Antialiasing, false);
            painter->drawPolyline(linea);
            painter->setRenderHint(QPainter::Antialiasing, true);
            ++m_lastTrails;
        }
    }

    // Minutos sobre la traza; los del resaltado ya los puso su recorrido completo (drawHistory).
    if (drawTrail && t.trailVisible && t.trailMinuteMarks && !(selected && m_historyVisible)) {
        QVector<QPointF> puntos;
        puntos.reserve(e.trail.size());
        for (const QGeoCoordinate &c : e.trail)
            puntos.append(screenPos(c));
        drawMinuteMarks(painter, puntos, e.trailTimes, trailColorOf(t));
    }

    // --- Simbolo -----------------------------------------------------------
    // Si la app registro un proveedor y devuelve un icono, lo dibuja ella (la
    // libreria solo lo coloca, lo gira por el rumbo si se pide y lo escala). Si
    // no hay proveedor o el icono es nulo, se cae al galon por defecto.
    const double r = m_symbolPx;
    TargetSymbol sym;
    if (m_symbolProvider)
        sym = m_symbolProvider(t);

    if (!sym.icon.isNull()) {
        // Icono de la app. El devicePixelRatio permite iconos nitidos en HiDPI:
        // el tamano logico es width()/dpr.
        const double dpr = sym.icon.devicePixelRatio();
        const double w = sym.icon.width() / dpr * sym.scale;
        const double h = sym.icon.height() / dpr * sym.scale;
        painter->save();
        painter->translate(pos);
        if (sym.rotateWithHeading)
            painter->rotate(t.headingDeg);
        // El anchor (0..1) dice que punto del icono cae sobre la posicion.
        const QRectF destino(-w * sym.anchor.x(), -h * sym.anchor.y(), w, h);
        painter->drawPixmap(destino, sym.icon, QRectF(sym.icon.rect()));
        painter->restore();
    } else {
        // Galon por defecto: apunta al norte y se gira en horario segun el rumbo.
        // En pantalla la Y crece hacia abajo y QPainter::rotate gira en horario
        // para angulos positivos, asi que el norte queda arriba.
        painter->save();
        painter->translate(pos);
        painter->rotate(t.headingDeg);
        QPolygonF simbolo;
        simbolo << QPointF(0.0, -r)              // proa
                << QPointF(r * 0.7, r * 0.8)     // popa derecha
                << QPointF(0.0, r * 0.4)         // muesca
                << QPointF(-r * 0.7, r * 0.8);   // popa izquierda
        painter->setPen(QPen(Qt::black, 0.8));
        painter->setBrush(t.color);
        painter->drawPolygon(simbolo);
        painter->restore();
    }

    // --- Etiqueta (multilinea: un parametro por linea) ---------------------
    // El objetivo seleccionado muestra SIEMPRE su etiqueta (salta el presupuesto
    // y el declutter), para poder leer sus datos aunque este en una zona densa.
    // El formulario agarrado tampoco desaparece a mitad del arrastre.
    const QVector<TargetLabelLine> lineas = labelLinesOf(t);
    const bool agarrado = t.id == m_labelSelected;
    // El rotulo fijado (labelPinned) tambien salta ambos: es el operador quien lo quiere siempre.
    const bool fijado = t.labelPinned;
    if ((drawLabel || selected || agarrado || fijado) && t.labelVisible && !lineas.isEmpty()) {
        if (!selected && !agarrado && !fijado) {
            // Declutter: una sola etiqueta por celda de pantalla (~40 px). Si ya
            // hay una etiqueta en la celda de este objetivo, se omite la suya
            // para que a densidad alta no se solapen en una mancha ilegible.
            const double CELDA = 40.0;
            const qint64 celda = qint64(std::floor(pos.x() / CELDA)) * 100000
                               + qint64(std::floor(pos.y() / CELDA));
            if (labelCells.contains(celda))
                return;
            labelCells.insert(celda);
        }
        ++m_lastLabels;

        // Fuente del rotulo: la del mapa o, si se pidio, la monoespaciada del
        // sistema con el mismo tamano (las columnas quedan alineadas).
        const QFont fuenteBase = painter->font();
        QFont fuente = fuenteBase;
        if (m_labelFormat.monospace) {
            fuente = QFontDatabase::systemFont(QFontDatabase::FixedFont);
            fuente.setPointSizeF(fuenteBase.pointSizeF() > 0.0 ? fuenteBase.pointSizeF()
                                                               : fuente.pointSizeF());
        }
        painter->setFont(fuente);
        const QFontMetricsF fm(fuente);
        const double h = fm.height();
        const double ancho = fm.horizontalAdvance(QLatin1Char('0'));   // una columna

        // Reparto del texto en columnas: cada segmento con su texto ya cortado y
        // su posicion x dentro de la caja; el ancho de la linea es hasta donde
        // llega el ultimo.
        struct Trozo { QString texto; QColor color; double x; };
        QVector<QVector<Trozo>> filas;
        double anchoMax = 0.0;
        for (const TargetLabelLine &linea : lineas) {
            QVector<Trozo> fila;
            double x = 0.0;
            int restantes = m_labelFormat.maxChars > 0 ? m_labelFormat.maxChars : -1;
            for (int k = 0; k < linea.segments.size(); ++k) {
                QString texto = linea.segments.at(k).text;
                const int columnas = (linea.segments.size() > 1
                                      && k < m_labelFormat.segmentChars.size())
                                         ? m_labelFormat.segmentChars.at(k) : 0;
                if (columnas > 0)
                    texto = texto.left(columnas);
                if (restantes >= 0) {
                    texto = texto.left(restantes);
                    restantes -= int(texto.size());
                }
                fila.append({texto, linea.segments.at(k).color, x});
                // Con columna reservada el segmento ocupa SIEMPRE su ancho (aunque
                // este vacio); si no, lo que mide su texto.
                x += columnas > 0 ? columnas * ancho : fm.horizontalAdvance(texto);
            }
            anchoMax = std::max(anchoMax, x);
            filas.append(fila);
        }
        if (m_labelFormat.maxChars > 0 && m_labelFormat.monospace)
            anchoMax = m_labelFormat.maxChars * ancho;      // caja de ancho fijo

        // Colocacion de la caja. Classic: arranca a la derecha del simbolo y el
        // desplazamiento la mueve. Hanging: cuelga del punto (posicion + offset)
        // por la esquina mas cercana al objetivo.
        const QPointF off = m_model ? m_model->effectiveLabelOffset(t) : t.labelOffsetPx;
        const QSizeF tam(anchoMax, h * std::max(1, int(filas.size())));
        QRectF caja;
        QPointF finGuia;
        if (m_labelFormat.placement == TargetLabelPlacement::Hanging && !off.isNull()) {
            const QPointF ancla = pos + off;
            switch (labelCornerFor(off)) {
            case LabelCorner::BottomRight:
                caja = QRectF(ancla - QPointF(tam.width(), tam.height()), tam); break;
            case LabelCorner::BottomLeft:
                caja = QRectF(ancla - QPointF(0.0, tam.height()), tam); break;
            case LabelCorner::TopLeft:
                caja = QRectF(ancla, tam); break;
            case LabelCorner::TopRight:
                caja = QRectF(ancla - QPointF(tam.width(), 0.0), tam); break;
            }
            finGuia = ancla;
        } else {
            caja = QRectF(QPointF(pos.x() + r + 3.0 + off.x(), pos.y() + r * 0.5 + off.y()), tam);
            finGuia = caja.center();
        }
        m_labelBoxes.append({t.id, caja});

        // Linea guia del simbolo a la etiqueta cuando esta desplazada.
        if (off.manhattanLength() > 1.0) {
            painter->setPen(QPen(t.color, 1.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawLine(pos, finGuia);
        }

        // Formulario agarrado: un marco del color de seleccion alrededor de la caja,
        // para ver QUE se esta moviendo sin perder los colores propios del texto.
        if (agarrado) {
            painter->setBrush(QColor(255, 255, 255, 170));
            painter->setPen(QPen(m_labelSelectionColor, 1.5));
            painter->drawRect(caja.adjusted(-3.0, -2.0, 3.0, 2.0));
        }

        const QColor porDefecto = (selected || agarrado) ? m_labelSelectionColor
                                                         : QColor(Qt::black);
        const QColor halo = m_model ? m_model->effectiveLabelHaloColor(t)
                                    : t.labelHaloColor.value_or(QColor(255, 255, 255, 200));
        double y = caja.top() + fm.ascent();
        for (const QVector<Trozo> &fila : filas) {
            for (const Trozo &trozo : fila) {
                const QPointF a(caja.left() + trozo.x, y);
                // Un halo detras del texto para que se lea sobre el mapa: blanco
                // semitransparente de siempre o el color propio del objetivo (alfa 0 =
                // sin halo). El mismo color para todos los segmentos del formulario.
                if (halo.alpha() > 0) {
                    painter->setPen(QPen(halo));
                    for (int dx = -1; dx <= 1; ++dx)
                        for (int dy = -1; dy <= 1; ++dy)
                            if (dx || dy)
                                painter->drawText(a + QPointF(dx, dy), trozo.texto);
                }
                painter->setPen(trozo.color.isValid() ? trozo.color : porDefecto);
                painter->drawText(a, trozo.texto);
            }
            y += h;
        }
        painter->setFont(fuenteBase);
    }
}

// Lineas del rotulo de un objetivo: su contenido por segmentos o, si no tiene, su
// texto plano partido por '\n' (un segmento sin color propio por linea).
QVector<TargetLabelLine> TargetLayer::labelLinesOf(const MapTarget &t)
{
    if (!t.labelContent.isEmpty())
        return t.labelContent;
    QVector<TargetLabelLine> lineas;
    const QStringList partes = t.label.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &texto : partes) {
        TargetLabelLine l;
        l.segments.append({texto, QColor()});
        lineas.append(l);
    }
    return lineas;
}

// Caja del rotulo de un objetivo en el ultimo frame (nula si no se dibujo).
QRectF TargetLayer::labelRectOf(qint64 id) const
{
    for (int i = int(m_labelBoxes.size()) - 1; i >= 0; --i)
        if (m_labelBoxes[i].first == id)
            return m_labelBoxes[i].second;
    return QRectF();
}

// Cambia el aspecto comun de los rotulos y repinta.
void TargetLayer::setLabelFormat(const TargetLabelFormat &format)
{
    m_labelFormat = format;
    programarRepintado();
}

// Cambia el color del texto del rotulo del objetivo seleccionado y repinta.
void TargetLayer::setLabelSelectionColor(const QColor &color)
{
    m_labelSelectionColor = color.isValid() ? color : QColor(Qt::black);
    programarRepintado();
}

// Objetivo cuya etiqueta dibujada contiene el pixel. Se recorre al reves (la
// ultima dibujada queda encima) sobre las cajas del ultimo frame.
qint64 TargetLayer::labelAt(const QPoint &pixel) const
{
    const QPointF p(pixel);
    for (int i = int(m_labelBoxes.size()) - 1; i >= 0; --i)
        if (m_labelBoxes[i].second.contains(p))
            return m_labelBoxes[i].first;
    return -1;
}

} // namespace libmapa
