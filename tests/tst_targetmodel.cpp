#include "widget/TargetLayer.h"
#include "widget/TargetModel.h"

#include <QSignalSpy>
#include <QtTest>

using namespace libmapa;

//! Tests del modelo de objetivos moviles, sin ventanas.
class TstTargetModel : public QObject
{
    Q_OBJECT

private slots:
    void altitudeScaleBands();
    void altitudeRunsGroupContiguousBands();
    void symbolColorKeepsTrailColorAndZeroAltitude();
    void trailTimesFollowTheTrail();
    void minuteMarksInterpolateBetweenPositions();
    void historyAndRebuiltTrailKeepAltitude();
    void assignsIdAndOpensTrail();
    void updateStreamsPositionsIntoTrail();
    void capsTrailLength();
    void trailOptionsWholeOrNone();
    void updateRejectsUnknownOrInvalid();
    void labelAndRemoveAndClear();
    void carriesKindAndAttributes();
    void scalesToManyTargets();
    //! El historial guarda todo desde el ORIGEN aunque la traza dibujada sea corta.
    void historyKeepsOriginBeyondTrail();
    //! Al pasar del tope se aclara, pero origen y ultimo punto no se pierden.
    void historyThinningKeepsOriginAndLast();
    //! Distancia minima, horas dadas por la app y borrado.
    void historyTimesMinDistanceAndRemoval();
    //! La app siembra el historial (con hora): entra tal cual y alimenta la traza.
    void seededHistoryReplacesAndFeedsTrail();
    //! Visibilidad, halo, atributos y longitud de traza POR OBJETIVO.
    void perTargetFlagsAttributesAndTrailLength();
    //! Halo por defecto de los rotulos y el propio de cada objetivo.
    void defaultLabelHaloAndOwnOverride();
    void estimatesVelocityFromTrack();
    //! Offset de rotulo por defecto frente al propio: marca, quitar, restaurar.
    void labelOffsetDefaultOwnAndRestore();
    //! Cambiar el rotulo por segmentos de un objetivo ya creado (el estado que cambia de
    //! color) conserva su traza y avisa; un id que no existe da false.
    void labelContentCanChangeAfterCreation();
};

static MapTarget objetivo(double lat, double lon, const QString &etq = QString())
{
    MapTarget t;
    t.position = QGeoCoordinate(lat, lon);
    t.label = etq;
    return t;
}

void TstTargetModel::assignsIdAndOpensTrail()
{
    TargetModel m;
    QSignalSpy cambios(&m, &TargetModel::changed);

    const qint64 id = m.upsert(objetivo(23.0, -82.0, QStringLiteral("A")));
    QVERIFY(id > 0);
    QCOMPARE(m.count(), 1);
    QVERIFY(cambios.count() >= 1);

    // La posicion inicial abre la traza.
    QCOMPARE(m.trail(id).size(), 1);

    // Un id propio se respeta y no colisiona con los autoasignados.
    MapTarget conId = objetivo(23.1, -82.1);
    conId.id = 5000;
    QCOMPARE(m.upsert(conId), qint64(5000));
    QVERIFY(m.upsert(objetivo(23.2, -82.2)) > 5000);
}

void TstTargetModel::updateStreamsPositionsIntoTrail()
{
    TargetModel m;
    const qint64 id = m.upsert(objetivo(23.0, -82.0));

    QVERIFY(m.update(id, QGeoCoordinate(23.01, -82.0), 90.0));
    QVERIFY(m.update(id, QGeoCoordinate(23.02, -82.0)));   // sin rumbo: se conserva

    const auto t = m.target(id);
    QVERIFY(t.has_value());
    QCOMPARE(t->position, QGeoCoordinate(23.02, -82.0));
    QCOMPARE(t->headingDeg, 90.0);                          // el ultimo valido
    QCOMPARE(m.trail(id).size(), 3);                        // inicial + 2
}

void TstTargetModel::capsTrailLength()
{
    TargetModel m;
    m.setTrailMaxPoints(4);
    const qint64 id = m.upsert(objetivo(23.0, -82.0));
    for (int i = 1; i <= 10; ++i)
        m.update(id, QGeoCoordinate(23.0 + i * 0.001, -82.0));

    QCOMPARE(m.trail(id).size(), 4);       // acotada
    // Conserva las ULTIMAS posiciones.
    QCOMPARE(m.trail(id).last(), QGeoCoordinate(23.01, -82.0));

    // Reducir el maximo poda de inmediato.
    m.setTrailMaxPoints(2);
    QCOMPARE(m.trail(id).size(), 2);
}

void TstTargetModel::trailOptionsWholeOrNone()
{
    TargetModel m;
    const qint64 id = m.upsert(objetivo(23.0, -82.0));

    // Toda la traza (ilimitada): se guardan todas las posiciones.
    m.setTrailMaxPoints(-1);
    for (int i = 1; i <= 50; ++i)
        m.update(id, QGeoCoordinate(23.0 + i * 0.001, -82.0));
    QCOMPARE(m.trail(id).size(), 51);          // inicial + 50

    // Sin traza: se vacia y no crece.
    m.setTrailMaxPoints(0);
    QCOMPARE(m.trail(id).size(), 0);
    m.update(id, QGeoCoordinate(23.1, -82.0));
    QCOMPARE(m.trail(id).size(), 0);

    // Un tope concreto vuelve a acotar.
    m.setTrailMaxPoints(10);
    for (int i = 1; i <= 30; ++i)
        m.update(id, QGeoCoordinate(23.1 + i * 0.001, -82.0));
    QCOMPARE(m.trail(id).size(), 10);
}

void TstTargetModel::updateRejectsUnknownOrInvalid()
{
    TargetModel m;
    const qint64 id = m.upsert(objetivo(23.0, -82.0));
    QVERIFY(!m.update(9999, QGeoCoordinate(23.0, -82.0)));       // no existe
    QVERIFY(!m.update(id, QGeoCoordinate(200.0, -82.0)));        // invalida
    QCOMPARE(m.upsert(objetivo(0.0, 0.0)) > 0 ? 0 : -1, 0);      // (0,0) es valido
    MapTarget malo;                                             // sin posicion
    QCOMPARE(m.upsert(malo), qint64(-1));
}

void TstTargetModel::labelAndRemoveAndClear()
{
    TargetModel m;
    const qint64 id = m.upsert(objetivo(23.0, -82.0));
    QVERIFY(m.setLabel(id, QStringLiteral("Buque 1")));
    QCOMPARE(m.target(id)->label, QStringLiteral("Buque 1"));

    QVERIFY(m.remove(id));
    QVERIFY(!m.remove(id));
    QCOMPARE(m.count(), 0);

    m.upsert(objetivo(23.0, -82.0));
    m.upsert(objetivo(23.1, -82.1));
    m.clear();
    QCOMPARE(m.count(), 0);
}

void TstTargetModel::carriesKindAndAttributes()
{
    // El modelo es agnostico del dominio: lleva 'kind' y un saco de atributos
    // libres (AIS/ADS-B/telemetria) sin interpretarlos, para que el mismo
    // MapTarget sirva a un buque, una aeronave o un UAV.
    TargetModel m;

    MapTarget t = objetivo(23.0, -82.0, QStringLiteral("Buque 1"));
    t.kind = QStringLiteral("buque");
    t.attributes.insert(QStringLiteral("mmsi"), QStringLiteral("224123000"));
    t.attributes.insert(QStringLiteral("eslora_m"), 180);
    const qint64 id = m.upsert(t);
    QVERIFY(id > 0);

    // upsert guarda kind y atributos completos.
    auto g = m.target(id);
    QVERIFY(g.has_value());
    QCOMPARE(g->kind, QStringLiteral("buque"));
    QCOMPARE(g->attributes.value(QStringLiteral("mmsi")).toString(),
             QStringLiteral("224123000"));
    QCOMPARE(g->attributes.value(QStringLiteral("eslora_m")).toInt(), 180);

    // La via rapida de tiempo real (update de posicion) NO pierde los atributos.
    QVERIFY(m.update(id, QGeoCoordinate(23.01, -82.0), 45.0));
    g = m.target(id);
    QCOMPARE(g->attributes.value(QStringLiteral("mmsi")).toString(),
             QStringLiteral("224123000"));

    // set/get de un atributo en caliente.
    QVERIFY(m.setAttribute(id, QStringLiteral("rumbo_ais"), 270));
    QCOMPARE(m.attribute(id, QStringLiteral("rumbo_ais")).toInt(), 270);

    // Atributo o id inexistentes -> QVariant invalido; set sobre id ausente -> false.
    QVERIFY(!m.attribute(id, QStringLiteral("no_existe")).isValid());
    QVERIFY(!m.attribute(9999, QStringLiteral("mmsi")).isValid());
    QVERIFY(!m.setAttribute(9999, QStringLiteral("x"), 1));
}

void TstTargetModel::scalesToManyTargets()
{
    // Requisito: cientos de objetivos simultaneos. Se comprueba que el modelo
    // los mantiene y actualiza sin degenerar; el dibujo se mide aparte.
    TargetModel m;
    m.setTrailMaxPoints(200);

    const int N = 250;
    QVector<qint64> ids;
    ids.reserve(N);
    for (int i = 0; i < N; ++i)
        ids.append(m.upsert(objetivo(20.0 + i * 0.01, -80.0 - i * 0.01,
                                     QStringLiteral("T%1").arg(i))));
    QCOMPARE(m.count(), N);

    // 20 actualizaciones por objetivo = 5000 posiciones.
    for (int paso = 1; paso <= 20; ++paso)
        for (int i = 0; i < N; ++i)
            QVERIFY(m.update(ids[i],
                QGeoCoordinate(20.0 + i * 0.01 + paso * 0.001, -80.0 - i * 0.01)));

    QCOMPARE(m.count(), N);
    for (qint64 id : ids)
        QVERIFY(m.trail(id).size() <= 200);     // traza acotada en todos
}

// Traza dibujada de 10 puntos, 500 actualizaciones: el historial las tiene todas
// y su primer punto es donde se dio de alta el objetivo.
void TstTargetModel::historyKeepsOriginBeyondTrail()
{
    TargetModel m;
    m.setTrailMaxPoints(10);
    const qint64 id = m.upsert(objetivo(20.0, -80.0));
    for (int i = 1; i <= 500; ++i)
        QVERIFY(m.update(id, QGeoCoordinate(20.0 + i * 0.001, -80.0)));

    QCOMPARE(m.trail(id).size(), 10);                 // lo que se dibuja: corto
    const QVector<TargetTrackPoint> h = m.history(id);
    QCOMPARE(h.size(), 501);                          // el historial: todo
    QCOMPARE(h.first().position, QGeoCoordinate(20.0, -80.0));
    QCOMPARE(m.origin(id).position, QGeoCoordinate(20.0, -80.0));
    QVERIFY(qAbs(h.last().position.latitude() - 20.5) < 1e-9);
}

// Tope de 100 puntos con 1000 actualizaciones: nunca pasa del tope, conserva el
// origen y la ultima posicion, y sigue cubriendo todo el recorrido (los
// intermedios van ordenados de sur a norte).
void TstTargetModel::historyThinningKeepsOriginAndLast()
{
    TargetModel m;
    m.setHistoryMaxPoints(100);
    const qint64 id = m.upsert(objetivo(10.0, -70.0));
    for (int i = 1; i <= 1000; ++i)
        m.update(id, QGeoCoordinate(10.0 + i * 0.001, -70.0));

    const QVector<TargetTrackPoint> h = m.history(id);
    QVERIFY(h.size() <= 100);
    QVERIFY(h.size() >= 40);
    QCOMPARE(h.first().position, QGeoCoordinate(10.0, -70.0));
    QVERIFY(qAbs(h.last().position.latitude() - 11.0) < 1e-9);
    for (int i = 1; i < int(h.size()); ++i)
        QVERIFY(h[i].position.latitude() > h[i - 1].position.latitude());

    // Bajar el tope aclara en el acto, sin perder los extremos.
    m.setHistoryMaxPoints(2);
    QCOMPARE(m.history(id).size(), 2);
    QCOMPARE(m.history(id).first().position, QGeoCoordinate(10.0, -70.0));
}

// Un objetivo parado (o casi) no llena el historial; la hora de la app se
// respeta (la del ORIGEN incluida); al borrar el objetivo su historial se va.
void TstTargetModel::historyTimesMinDistanceAndRemoval()
{
    TargetModel m;
    m.setHistoryMinDistance(10.0);
    const QDateTime t0 = QDateTime::fromMSecsSinceEpoch(1700000000000LL).toUTC();
    const qint64 id = m.upsert(objetivo(23.0, -82.0), t0);
    for (int i = 0; i < 50; ++i)                      // ~1 m: por debajo de 10 m
        m.update(id, QGeoCoordinate(23.0 + 0.00001 * (i % 2), -82.0),
                 std::numeric_limits<double>::quiet_NaN(), t0.addSecs(i));
    QCOMPARE(m.history(id).size(), 1);

    m.update(id, QGeoCoordinate(23.01, -82.0), 90.0, t0.addSecs(60));   // ~1.1 km
    const QVector<TargetTrackPoint> h = m.history(id);
    QCOMPARE(h.size(), 2);
    QCOMPARE(h.first().time, t0);
    QCOMPARE(m.origin(id).time, t0);
    QCOMPARE(h.last().time, t0.addSecs(60));

    // Sin hora de la app: la actual.
    const qint64 otro = m.upsert(objetivo(1.0, 1.0));
    QVERIFY(qAbs(m.origin(otro).time.secsTo(QDateTime::currentDateTimeUtc())) < 5);

    QVERIFY(m.remove(id));
    QVERIFY(m.history(id).isEmpty());
    QVERIFY(!m.origin(id).isValid());
}

// Velocidad por la traza: 10 m/s al este durante 60 s, con la ventana de 30 s
// usa el tramo reciente; al pararse, la estima baja a 0; recien creado no hay.
void TstTargetModel::estimatesVelocityFromTrack()
{
    TargetModel m;
    MapTarget t;
    t.position = QGeoCoordinate(20.0, -80.0);
    const QDateTime t0 = QDateTime::fromMSecsSinceEpoch(1760000000000LL).toUTC();
    const qint64 id = m.upsert(t, t0);
    double v = -1.0, rumbo = -1.0;
    QVERIFY(!m.estimateVelocity(id, 30000, &v, &rumbo));     // un solo punto
    QCOMPARE(m.lastUpdateMsecs(id), t0.toMSecsSinceEpoch());

    for (int s = 1; s <= 60; ++s)
        m.update(id, t.position.atDistanceAndAzimuth(10.0 * s, 90.0),
                 std::numeric_limits<double>::quiet_NaN(), t0.addSecs(s));
    QVERIFY(m.estimateVelocity(id, 30000, &v, &rumbo));
    QVERIFY(qAbs(v - 10.0) < 0.05);
    QVERIFY(qAbs(rumbo - 90.0) < 0.5);

    // Gira al norte: con 30 s de ventana, a los 30 s la estima ya es el norte.
    const QGeoCoordinate giro = m.target(id)->position;
    for (int s = 1; s <= 30; ++s)
        m.update(id, giro.atDistanceAndAzimuth(10.0 * s, 0.0),
                 std::numeric_limits<double>::quiet_NaN(), t0.addSecs(60 + s));
    QVERIFY(m.estimateVelocity(id, 30000, &v, &rumbo));
    QVERIFY(qAbs(v - 10.0) < 0.2);
    QVERIFY(qAbs(rumbo) < 1.0 || qAbs(rumbo - 360.0) < 1.0);

    // Se para: la misma posicion 40 s mas tarde (el historial no crece).
    const QGeoCoordinate quieto = m.target(id)->position;
    m.update(id, quieto, std::numeric_limits<double>::quiet_NaN(), t0.addSecs(130));
    QVERIFY(m.estimateVelocity(id, 30000, &v, &rumbo));
    QCOMPARE(v, 0.0);

    QVERIFY(!m.estimateVelocity(999, 30000, &v, &rumbo));
}

void TstTargetModel::labelOffsetDefaultOwnAndRestore()
{
    TargetModel m;
    const qint64 id = m.upsert(objetivo(23.0, -82.0, QStringLiteral("A")));
    QSignalSpy cambios(&m, &TargetModel::changed);

    // Al principio no hay offset por defecto y el objetivo no tiene el suyo.
    QCOMPARE(m.defaultLabelOffsetPx(), QPointF(0.0, 0.0));
    QVERIFY(!m.target(id)->labelOffsetSet);
    QCOMPARE(m.effectiveLabelOffset(*m.target(id)), QPointF(0.0, 0.0));

    // Un offset por defecto lo ven los que no fijaron el suyo; avisa al repintar,
    // pero repetir el mismo valor no repinta.
    m.setDefaultLabelOffsetPx(QPointF(-31.0, -31.0));
    QCOMPARE(cambios.size(), 1);
    m.setDefaultLabelOffsetPx(QPointF(-31.0, -31.0));
    QCOMPARE(cambios.size(), 1);
    QCOMPARE(m.effectiveLabelOffset(*m.target(id)), QPointF(-31.0, -31.0));

    // Fijar el propio lo marca y manda sobre el de por defecto, incluso un (0,0)
    // fijado a proposito (pegar el rotulo al simbolo).
    QVERIFY(m.setLabelOffset(id, QPointF(10.0, 20.0)));
    QVERIFY(m.target(id)->labelOffsetSet);
    QCOMPARE(m.effectiveLabelOffset(*m.target(id)), QPointF(10.0, 20.0));
    QVERIFY(m.setLabelOffset(id, QPointF(0.0, 0.0)));
    QCOMPARE(m.effectiveLabelOffset(*m.target(id)), QPointF(0.0, 0.0));

    // Quitarlo vuelve al de por defecto.
    QVERIFY(m.clearLabelOffset(id));
    QVERIFY(!m.target(id)->labelOffsetSet);
    QCOMPARE(m.effectiveLabelOffset(*m.target(id)), QPointF(-31.0, -31.0));

    // Un offset suelto sin marca (como lo dejan las apps antiguas) cuenta como propio.
    MapTarget viejo = objetivo(23.1, -82.1, QStringLiteral("B"));
    viejo.labelOffsetPx = QPointF(5.0, 6.0);
    const qint64 idViejo = m.upsert(viejo);
    QVERIFY(!m.target(idViejo)->labelOffsetSet);
    QCOMPARE(m.effectiveLabelOffset(*m.target(idViejo)), QPointF(5.0, 6.0));

    // Restaurar deja valor y marca exactos, y los ids desconocidos fallan.
    QVERIFY(m.setLabelOffset(idViejo, QPointF(50.0, 60.0)));
    QVERIFY(m.restoreLabelOffset(idViejo, QPointF(5.0, 6.0), false));
    QCOMPARE(m.target(idViejo)->labelOffsetPx, QPointF(5.0, 6.0));
    QVERIFY(!m.target(idViejo)->labelOffsetSet);
    QVERIFY(!m.setLabelOffset(999, QPointF()));
    QVERIFY(!m.clearLabelOffset(999));
    QVERIFY(!m.restoreLabelOffset(999, QPointF(), false));
}

void TstTargetModel::labelContentCanChangeAfterCreation()
{
    TargetModel m;
    const qint64 id = m.upsert(objetivo(23.0, -82.0, QStringLiteral("A")));
    m.upsert([&] { MapTarget t = *m.target(id); t.position = QGeoCoordinate(23.1, -82.0); return t; }());
    const int puntos = int(m.trail(id).size());
    QSignalSpy cambios(&m, &TargetModel::changed);

    TargetLabelLine l;
    l.segments.append({ QStringLiteral("E046"), QColor(0, 70, 200) });
    l.segments.append({ QStringLiteral("EMER"), QColor(200, 0, 0) });
    QVERIFY(m.setLabelContent(id, { l }));
    QCOMPARE(cambios.size(), 1);
    QCOMPARE(m.target(id)->labelContent.size(), 1);
    QCOMPARE(m.target(id)->labelContent.first().segments.at(1).color, QColor(200, 0, 0));
    QCOMPARE(int(m.trail(id).size()), puntos);       // la traza sigue ahi

    QVERIFY(m.setLabelContent(id, {}));                      // vuelve al texto plano
    QVERIFY(m.target(id)->labelContent.isEmpty());
    QVERIFY(!m.setLabelContent(9999, { l }));
}

// Historial sembrado por la app: se guarda tal cual (sin la distancia minima), con sus
// horas; la traza dibujada es su final; y lo que llega despues continua desde ahi.
void TstTargetModel::seededHistoryReplacesAndFeedsTrail()
{
    TargetModel m;
    m.setHistoryMinDistance(50.0);            // la siembra NO debe recortar por distancia
    m.setTrailMaxPoints(5);
    const QDateTime t0 = QDateTime::fromMSecsSinceEpoch(1700000000000LL).toUTC();

    QVector<TargetTrackPoint> puntos;
    for (int i = 0; i < 20; ++i)              // ~11 m entre puntos
        puntos.append({QGeoCoordinate(23.0 + 0.0001 * i, -82.0), t0.addSecs(i)});
    puntos.append({QGeoCoordinate(), t0.addSecs(99)});                    // invalido
    puntos.append({QGeoCoordinate(24.0, -82.0), QDateTime()});            // sin hora

    QVERIFY(!m.setHistory(77, puntos));       // no existe

    // El objetivo esta donde acaba la historia: no se duplica el ultimo punto.
    const qint64 id = m.upsert(objetivo(23.0019, -82.0), t0.addSecs(19));
    QVERIFY(m.setHistory(id, puntos));
    const QVector<TargetTrackPoint> h = m.history(id);
    QCOMPARE(h.size(), 20);
    QCOMPARE(h.first().time, t0);
    QCOMPARE(m.origin(id).time, t0);
    QCOMPARE(h.last().time, t0.addSecs(19));
    QCOMPARE(m.lastUpdateMsecs(id), t0.addSecs(19).toMSecsSinceEpoch());
    QCOMPARE(m.trail(id).size(), 5);
    QVERIFY(m.trail(id).last().distanceTo(QGeoCoordinate(23.0019, -82.0)) < 0.5);
    QVERIFY(m.trail(id).first().distanceTo(QGeoCoordinate(23.0015, -82.0)) < 0.5);

    // Con hora, la velocidad estimada sale de la historia sembrada (~11 m/s).
    double vel = 0.0, rumbo = 0.0;
    QVERIFY(m.estimateVelocity(id, 10000, &vel, &rumbo));
    QVERIFY2(vel > 9.0 && vel < 13.0, qPrintable(QString::number(vel)));

    // Lo siguiente continua el historial.
    QVERIFY(m.update(id, QGeoCoordinate(23.05, -82.0), 0.0, t0.addSecs(60)));
    QCOMPARE(m.history(id).size(), 21);
    QCOMPARE(m.origin(id).time, t0);

    // Si el objetivo NO esta en el ultimo punto, su posicion actual cierra el historial.
    const qint64 otro = m.upsert(objetivo(30.0, -70.0), t0.addSecs(500));
    QVERIFY(m.setHistory(otro, puntos));
    QCOMPARE(m.history(otro).size(), 21);
    QVERIFY(m.history(otro).last().position.distanceTo(QGeoCoordinate(30.0, -70.0)) < 0.5);
    QCOMPARE(m.history(otro).last().time, t0.addSecs(500));

    // Por encima del tope se aclara una vez; origen y ultimo se conservan.
    m.setHistoryMaxPoints(8);
    QVERIFY(m.setHistory(id, puntos));
    QVERIFY(m.history(id).size() <= 8);
    QCOMPARE(m.history(id).first().time, t0);
    QVERIFY(m.history(id).last().position.distanceTo(QGeoCoordinate(23.05, -82.0)) < 0.5);
}

// Lo que es propio de cada objetivo: ocultarlo, el halo del rotulo, borrar un atributo (de
// verdad, no con un QVariant invalido) y una longitud de traza que manda sobre la global
// solo para mostrar: el historial no cambia, y al ampliarla se rehace desde el.
void TstTargetModel::perTargetFlagsAttributesAndTrailLength()
{
    TargetModel m;
    m.setTrailMaxPoints(5);
    const QDateTime t0 = QDateTime::fromMSecsSinceEpoch(1700000000000LL).toUTC();
    const qint64 id = m.upsert(objetivo(23.0, -82.0), t0);
    for (int i = 1; i <= 30; ++i)                      // ~11 m entre puntos: todos entran
        m.update(id, QGeoCoordinate(23.0 + 0.0001 * i, -82.0), 0.0, t0.addSecs(i));
    QCOMPARE(m.history(id).size(), 31);
    QCOMPARE(m.trail(id).size(), 5);                   // la global
    QVERIFY(m.target(id)->visible);

    // --- Atributos ----------------------------------------------------------------
    QVERIFY(m.setAttribute(id, QStringLiteral("estado"), QStringLiteral("activo")));
    QVERIFY(m.target(id)->attributes.contains(QStringLiteral("estado")));
    QVERIFY(m.removeAttribute(id, QStringLiteral("estado")));
    QVERIFY(!m.target(id)->attributes.contains(QStringLiteral("estado")));   // la clave se va
    QVERIFY(!m.removeAttribute(id, QStringLiteral("estado")));               // idempotente
    QVERIFY(!m.removeAttribute(99, QStringLiteral("estado")));               // no existe

    // --- Visibilidad y halo -------------------------------------------------------
    QSignalSpy cambios(&m, &TargetModel::changed);
    QVERIFY(m.setVisible(id, false));
    QVERIFY(!m.target(id)->visible);
    QCOMPARE(cambios.count(), 1);
    QVERIFY(m.setVisible(id, false));                  // sin cambio: no avisa otra vez
    QCOMPARE(cambios.count(), 1);
    QCOMPARE(m.history(id).size(), 31);                // ocultar no es borrar
    QVERIFY(m.setVisible(id, true));
    QVERIFY(!m.setVisible(99, false));

    QVERIFY(!m.target(id)->labelHaloColor.has_value());
    QVERIFY(m.setLabelHaloColor(id, QColor(0, 0, 0, 180)));
    QCOMPARE(*m.target(id)->labelHaloColor, QColor(0, 0, 0, 180));
    QVERIFY(m.setLabelHaloColor(id, std::nullopt));
    QVERIFY(!m.target(id)->labelHaloColor.has_value());
    QVERIFY(!m.setLabelHaloColor(99, QColor(Qt::red)));

    // --- Longitud de traza propia -------------------------------------------------
    QCOMPARE(m.effectiveTrailLength(id), 5);
    QCOMPARE(m.effectiveTrailLength(99), 5);           // un id que no existe: la global
    QVERIFY(!m.setTrailLength(99, 10));

    // Ampliar: se rehace desde el historial (sus ultimos 20 puntos), hasta la posicion actual.
    QVERIFY(m.setTrailLength(id, 20));
    QCOMPARE(m.effectiveTrailLength(id), 20);
    QCOMPARE(m.trail(id).size(), 20);
    QVERIFY(m.trail(id).last().distanceTo(m.target(id)->position) < 0.5);
    QVERIFY(m.trail(id).first().distanceTo(QGeoCoordinate(23.0 + 0.0001 * 11, -82.0)) < 0.5);
    QCOMPARE(m.history(id).size(), 31);                // el historial no se toca

    // Mas que el historial: los que haya. Toda (< 0): igual.
    QVERIFY(m.setTrailLength(id, 100));
    QCOMPARE(m.trail(id).size(), 31);
    QVERIFY(m.setTrailLength(id, -1));
    QCOMPARE(m.trail(id).size(), 31);

    // Acortar recorta; cambiar la global no toca al que tiene la suya.
    QVERIFY(m.setTrailLength(id, 10));
    QCOMPARE(m.trail(id).size(), 10);
    m.setTrailMaxPoints(3);
    QCOMPARE(m.trail(id).size(), 10);
    QCOMPARE(m.effectiveTrailLength(id), 10);

    // Las actualizaciones siguientes respetan la propia.
    for (int i = 31; i <= 40; ++i)
        m.update(id, QGeoCoordinate(23.0 + 0.0001 * i, -82.0), 0.0, t0.addSecs(i));
    QCOMPARE(m.trail(id).size(), 10);
    QCOMPARE(m.history(id).size(), 41);

    // Sin traza propia: ni se guarda, y al quitarla vuelve la global (rehecha desde el historial).
    QVERIFY(m.setTrailLength(id, 0));
    QVERIFY(m.trail(id).isEmpty());
    m.update(id, QGeoCoordinate(23.01, -82.0), 0.0, t0.addSecs(60));
    QVERIFY(m.trail(id).isEmpty());
    QVERIFY(m.setTrailLength(id, std::nullopt));
    QCOMPARE(m.effectiveTrailLength(id), 3);
    QCOMPARE(m.trail(id).size(), 3);
    QVERIFY(m.trail(id).last().distanceTo(QGeoCoordinate(23.01, -82.0)) < 0.5);

    // Con la global en "sin traza", el que trae la suya sigue dibujando la suya; y un
    // objetivo nuevo la lleva ya puesta en su MapTarget.
    m.setTrailMaxPoints(0);
    QVERIFY(m.trail(id).isEmpty());
    MapTarget propio = objetivo(24.0, -82.0);
    propio.trailLength = 4;
    const qint64 id2 = m.upsert(propio, t0);
    for (int i = 1; i <= 8; ++i)
        m.update(id2, QGeoCoordinate(24.0 + 0.0001 * i, -82.0), 0.0, t0.addSecs(i));
    QCOMPARE(m.trail(id2).size(), 4);
    QVERIFY(m.trail(id).isEmpty());                    // el otro sigue la global: ninguna
}

// El halo por defecto vale para los objetivos que no fijaron el suyo; el propio manda; un color
// invalido vuelve al blanco de siempre; avisa para repintar solo si cambia.
void TstTargetModel::defaultLabelHaloAndOwnOverride()
{
    TargetModel m;
    const QColor deSiempre(255, 255, 255, 200);
    QCOMPARE(m.defaultLabelHaloColor(), deSiempre);
    const qint64 id = m.upsert(objetivo(23.0, -82.0));
    QCOMPARE(m.effectiveLabelHaloColor(*m.target(id)), deSiempre);

    QSignalSpy cambios(&m, &TargetModel::changed);
    m.setDefaultLabelHaloColor(QColor(0, 0, 0, 255));
    QCOMPARE(cambios.count(), 1);
    m.setDefaultLabelHaloColor(QColor(0, 0, 0, 255));          // igual: no avisa otra vez
    QCOMPARE(cambios.count(), 1);
    QCOMPARE(m.effectiveLabelHaloColor(*m.target(id)), QColor(0, 0, 0, 255));

    // El propio manda sobre el por defecto; quitarlo devuelve el por defecto.
    QVERIFY(m.setLabelHaloColor(id, QColor(200, 0, 0, 128)));
    QCOMPARE(m.effectiveLabelHaloColor(*m.target(id)), QColor(200, 0, 0, 128));
    QVERIFY(m.setLabelHaloColor(id, std::nullopt));
    QCOMPARE(m.effectiveLabelHaloColor(*m.target(id)), QColor(0, 0, 0, 255));

    // Un objetivo nuevo nace con el por defecto, sin que nadie le guarde el halo.
    const qint64 id2 = m.upsert(objetivo(24.0, -82.0));
    QVERIFY(!m.target(id2)->labelHaloColor.has_value());
    QCOMPARE(m.effectiveLabelHaloColor(*m.target(id2)), QColor(0, 0, 0, 255));

    // Alfa 0 = sin halo; un color invalido = el de siempre.
    m.setDefaultLabelHaloColor(QColor(0, 0, 0, 0));
    QCOMPARE(m.defaultLabelHaloColor().alpha(), 0);
    m.setDefaultLabelHaloColor(QColor());
    QCOMPARE(m.defaultLabelHaloColor(), deSiempre);
}

// Escala de dos bandas en metros [0,1000) y [1000,3000): bordes, fuera de rango y NaN.
void TstTargetModel::altitudeScaleBands()
{
    AltitudeColorScale e;
    QVERIFY(e.isEmpty());
    QCOMPARE(e.bandFor(500.0), -1);
    e.bands = { { 0.0, 1000.0, Qt::green }, { 1000.0, 3000.0, Qt::red } };
    QCOMPARE(e.bandFor(0.0), 0);
    QCOMPARE(e.bandFor(999.9), 0);
    QCOMPARE(e.bandFor(1000.0), 1);          // el maximo es excluyente
    QCOMPARE(e.bandFor(2999.0), 1);
    QCOMPARE(e.bandFor(3000.0), -1);         // fuera de toda banda
    QCOMPARE(e.bandFor(-5.0), -1);
    QCOMPARE(e.bandFor(std::numeric_limits<double>::quiet_NaN()), -1);
    QCOMPARE(e.colorFor(1500.0), QColor(Qt::red));
    QVERIFY(!e.colorFor(5000.0).isValid());
    // Banda abierta por arriba (maximo infinito por defecto).
    e.bands.append({ 3000.0, std::numeric_limits<double>::infinity(), Qt::blue });
    QCOMPARE(e.bandFor(12000.0), 2);
}

// Traza de 7 puntos a 100, 200, 1100, 1200, (sin altura), 300, 400 m. Segmentos por altura
// media: 150(b0) 650(b0) 1150(b1) NaN NaN 350(b0): tramos [0-2]b0, [2-3]b1, [3-5]-1, [5-6]b0.
void TstTargetModel::altitudeRunsGroupContiguousBands()
{
    AltitudeColorScale e;
    e.bands = { { 0.0, 1000.0, Qt::green }, { 1000.0, 3000.0, Qt::red } };
    const QVector<double> alturas = { 100, 200, 1100, 1200,
                                      std::numeric_limits<double>::quiet_NaN(), 300, 400 };
    QVector<QGeoCoordinate> traza;
    for (int i = 0; i < alturas.size(); ++i) {
        QGeoCoordinate c(22.0 + i * 0.001, -80.0);
        if (!std::isnan(alturas.at(i)))
            c.setAltitude(alturas.at(i));
        traza.append(c);
    }
    const auto tramos = TargetLayer::altitudeRuns(traza, e);
    QCOMPARE(tramos.size(), 4);
    QCOMPARE(tramos[0].first, 0); QCOMPARE(tramos[0].last, 2); QCOMPARE(tramos[0].band, 0);
    QCOMPARE(tramos[1].first, 2); QCOMPARE(tramos[1].last, 3); QCOMPARE(tramos[1].band, 1);
    QCOMPARE(tramos[2].first, 3); QCOMPARE(tramos[2].last, 5); QCOMPARE(tramos[2].band, -1);
    QCOMPARE(tramos[3].first, 5); QCOMPARE(tramos[3].last, 6); QCOMPARE(tramos[3].band, 0);
    // Menos de 2 puntos: nada que dibujar.
    QVERIFY(TargetLayer::altitudeRuns({}, e).isEmpty());
    QVERIFY(TargetLayer::altitudeRuns({ traza.first() }, e).isEmpty());
}

// La altura viaja por el historial: la da updateTarget o setHistory, sale en history() y en la
// traza rehecha al ampliarla (antes se perdia: el punto guardaba solo lat, lon y hora).
void TstTargetModel::historyAndRebuiltTrailKeepAltitude()
{
    TargetModel m;
    m.setHistoryMinDistance(0.0);
    MapTarget t;
    t.position = QGeoCoordinate(22.0, -80.0, 500.0);
    const qint64 id = m.upsert(t, QDateTime::fromMSecsSinceEpoch(1700000000000LL));
    QVERIFY(m.update(id, QGeoCoordinate(22.001, -80.0, 650.0), 0.0,
                     QDateTime::fromMSecsSinceEpoch(1700000010000LL)));
    QVERIFY(m.update(id, QGeoCoordinate(22.002, -80.0), 0.0,      // sin altura
                     QDateTime::fromMSecsSinceEpoch(1700000020000LL)));
    const auto h = m.history(id);
    QCOMPARE(h.size(), 3);
    QCOMPARE(h[0].position.altitude(), 500.0);
    QCOMPARE(h[1].position.altitude(), 650.0);
    QVERIFY(std::isnan(h[2].position.altitude()));
    QCOMPARE(m.origin(id).position.altitude(), 500.0);

    // Historial sembrado por la app (cambio de pantalla): la traza que se dibuja lo conserva.
    QVector<TargetTrackPoint> sembrada;
    for (int i = 0; i < 4; ++i)
        sembrada.append({ QGeoCoordinate(21.9 + i * 0.001, -80.0, 100.0 * (i + 1)),
                          QDateTime::fromMSecsSinceEpoch(1700000000000LL + i * 1000) });
    MapTarget t2;
    t2.position = sembrada.last().position;
    const qint64 id2 = m.upsert(t2, sembrada.last().time);
    QVERIFY(m.setHistory(id2, sembrada));
    QCOMPARE(m.trail(id2).size(), 4);
    QCOMPARE(m.trail(id2).first().altitude(), 100.0);
    // Acortar y volver a ampliar la traza la rehace desde el historial, con altura.
    QVERIFY(m.setTrailLength(id2, 1));
    QVERIFY(m.setTrailLength(id2, std::nullopt));
    QCOMPARE(m.trail(id2).size(), 4);
    QCOMPARE(m.trail(id2).at(1).altitude(), 200.0);

    // Escala propia: vacia = un solo color aunque haya global; sin fijar = la global.
    AltitudeColorScale e;
    AltitudeColorScale global;
    global.bands = { { 0.0, 500.0, Qt::blue } };
    m.setDefaultTrailAltitudeScale(global);
    QCOMPARE(m.effectiveTrailAltitudeScale(*m.target(id2)).bands.size(), 1);
    QVERIFY(m.setTrailAltitudeScale(id2, e));
    QVERIFY(m.effectiveTrailAltitudeScale(*m.target(id2)).isEmpty());
    QVERIFY(m.setTrailAltitudeScale(id2, std::nullopt));
    QCOMPARE(m.effectiveTrailAltitudeScale(*m.target(id2)).colorFor(0.0), QColor(Qt::blue));
    // Altura 0 es un dato; NaN no lo es.
    QVERIFY(!m.effectiveTrailAltitudeScale(*m.target(id2)).colorFor(qQNaN()).isValid());
    e.bands = { { 0.0, 1000.0, Qt::green } };
    QVERIFY(m.setTrailAltitudeScale(id2, e));
    QCOMPARE(m.target(id2)->trailAltitudeScale->bands.size(), 1);
    QVERIFY(!m.setTrailAltitudeScale(99999, e));
}

// setColor cambia el simbolo y la traza conserva el color de antes; el historial distingue la altura
// 0 (medida) de NaN (sin dato).
void TstTargetModel::symbolColorKeepsTrailColorAndZeroAltitude()
{
    TargetModel m;
    MapTarget t;
    t.position = QGeoCoordinate(22.0, -80.0, 0.0);
    t.color = Qt::red;
    const qint64 id = m.upsert(t);
    QVERIFY(m.setColor(id, Qt::green));
    QCOMPARE(m.target(id)->color, QColor(Qt::green));
    QCOMPARE(*m.target(id)->trailColor, QColor(Qt::red));
    QVERIFY(m.setColor(id, Qt::blue));                       // la traza sigue con el primero
    QCOMPARE(*m.target(id)->trailColor, QColor(Qt::red));
    QVERIFY(m.setTrailColor(id, QColor()));                  // vuelve a seguir al simbolo
    QVERIFY(!m.target(id)->trailColor.has_value());
    QVERIFY(!m.setColor(id, QColor()));
    QVERIFY(!m.setColor(99999, Qt::red));
    QVERIFY(!m.setTrailColor(99999, Qt::red));

    QVERIFY(m.update(id, QGeoCoordinate(22.1, -80.0)));
    const auto h = m.history(id);
    QCOMPARE(h.size(), 2);
    QCOMPARE(h.at(0).position.type(), QGeoCoordinate::Coordinate3D);
    QCOMPARE(h.at(0).position.altitude(), 0.0);
    QCOMPARE(h.at(1).position.type(), QGeoCoordinate::Coordinate2D);
}

// Cada punto de la traza tiene su hora por todos los caminos que la cambian.
void TstTargetModel::trailTimesFollowTheTrail()
{
    TargetModel m;
    const qint64 t0 = 1700000000000LL;
    const auto hora = [t0](int s) { return QDateTime::fromMSecsSinceEpoch(t0 + s * 1000); };
    const auto comprueba = [&m](qint64 id) {
        const TargetModel::Entry &e = *m.entries().constFind(id);
        return e.trail.size() == e.trailTimes.size();
    };
    MapTarget t;
    t.position = QGeoCoordinate(22.0, -80.0);
    const qint64 id = m.upsert(t, hora(0));
    for (int i = 1; i <= 20; ++i)
        QVERIFY(m.update(id, QGeoCoordinate(22.0 + i * 0.001, -80.0), qQNaN(), hora(i * 10)));
    // Quieto un rato: la traza no crece, se alarga la estancia en el ultimo punto.
    QVERIFY(m.update(id, QGeoCoordinate(22.02, -80.0), qQNaN(), hora(500)));
    QCOMPARE(m.trail(id).size(), 21);
    QCOMPARE(m.entries()[id].trailTimes.last().arrival, t0 + 200000);
    QCOMPARE(m.entries()[id].trailTimes.last().departure, t0 + 500000);
    QVERIFY(comprueba(id));
    QVERIFY(m.setTrailLength(id, 5));                         // acortar
    QVERIFY(comprueba(id));
    QCOMPARE(m.entries()[id].trailTimes.first().arrival, t0 + 160000);
    QVERIFY(m.setTrailLength(id, -1));                        // ampliar desde el historial
    QVERIFY(comprueba(id));
    QCOMPARE(m.trail(id).size(), 21);
    QCOMPARE(m.entries()[id].trailTimes.first().arrival, t0);
    QCOMPARE(m.entries()[id].trailTimes.last().departure, t0 + 500000);
    m.setTrailMaxPoints(3);
    QVERIFY(m.setTrailLength(id, std::nullopt));
    QVERIFY(comprueba(id));
    QCOMPARE(m.trail(id).size(), 3);
    QVERIFY(m.setTrailLength(id, 0));
    QVERIFY(comprueba(id));
    QVERIFY(m.setTrailLength(id, 10));
    QVERIFY(m.setHistory(id, m.history(id)));
    QVERIFY(comprueba(id));
    m.clearTrail(id);
    QVERIFY(comprueba(id));

    QVERIFY(m.setTrailStyle(id, TargetTrailStyle::Points));
    QVERIFY(m.setTrailMinuteMarks(id, true));
    QVERIFY(m.target(id)->trailStyle == TargetTrailStyle::Points && m.target(id)->trailMinuteMarks);
    QVERIFY(!m.setTrailStyle(99999, TargetTrailStyle::Points));
    QVERIFY(!m.setTrailMinuteMarks(99999, true));
}

// Origen 12:33:24 y una posicion cada 48 s: los minutos 34, 35 y 36 caen entre posiciones, en la
// fraccion exacta de camino.
void TstTargetModel::minuteMarksInterpolateBetweenPositions()
{
    using TT = TargetModel::TrailTime;
    const qint64 doce33 = QDateTime(QDate(2026, 12, 30), QTime(12, 33), Qt::UTC).toMSecsSinceEpoch();
    const auto seg = [doce33](int s) { return TT{ doce33 + s * 1000, doce33 + s * 1000 }; };
    // 12:33:24, 12:34:12, 12:35:00 (en punto), 12:36:30
    auto m = TargetLayer::minuteMarks({ seg(24), seg(72), seg(120), seg(210) });
    QCOMPARE(m.size(), 3);
    QCOMPARE(m.at(0).msecs, doce33 + 60000);
    QCOMPARE(m.at(0).index, 1);
    QCOMPARE(m.at(0).fraction, 36.0 / 48.0);
    QCOMPARE(m.at(1).index, 2);
    QCOMPARE(m.at(1).fraction, 1.0);                          // coincide con una posicion: una sola marca
    QCOMPARE(m.at(2).index, 3);
    QCOMPARE(m.at(2).fraction, 60.0 / 90.0);

    // Varios minutos en un tramo; y quieto de 12:34:30 a 12:36:30: los minutos 35 y 36 en el punto.
    m = TargetLayer::minuteMarks({ seg(0), { doce33 + 90000, doce33 + 210000 }, seg(330) });
    QCOMPARE(m.size(), 5);
    QCOMPARE(m.at(0).fraction, 60.0 / 90.0);
    QCOMPARE(m.at(1).index, 1);
    QCOMPARE(m.at(1).fraction, 1.0);
    QCOMPARE(m.at(2).index, 1);
    QCOMPARE(m.at(3).index, 2);
    QCOMPARE(m.at(3).fraction, 30.0 / 120.0);                 // desde la SALIDA, no desde la llegada
    QCOMPARE(m.at(4).fraction, 90.0 / 120.0);

    // Horas que no avanzan, hueco enorme (hora mala) y casos vacios: nada.
    QVERIFY(TargetLayer::minuteMarks({ seg(300), seg(0) }).isEmpty());
    QVERIFY(TargetLayer::minuteMarks({ TT{ 0, 0 }, seg(0) }).isEmpty());
    QVERIFY(TargetLayer::minuteMarks({}).isEmpty());
    QVERIFY(TargetLayer::minuteMarks({ seg(24) }).isEmpty());
}

QTEST_MAIN(TstTargetModel)
#include "tst_targetmodel.moc"
