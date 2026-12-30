#ifndef LIBMAPA_WIDGET_OVERLAYMODEL_H_
#define LIBMAPA_WIDGET_OVERLAYMODEL_H_

#include "libmapa/MapFeature.h"

#include <QHash>
#include <QMap>
#include <QSet>
#include <QObject>
#include <functional>
#include <QVector>
#include <optional>

namespace libmapa {

/*!
 * \brief Guarda las entidades y las capas. Sin dibujar nada.
 *
 * Separado de la capa de dibujo a proposito: asi se puede probar toda la
 * gestion de entidades sin ventanas, y el dibujo solo tiene que preocuparse
 * de pintar lo que el modelo le diga.
 *
 * Los identificadores son enteros que asigna el modelo. La aplicacion nunca
 * maneja punteros a entidades, que era el problema de QList<CPunto*> y
 * QList<void*> en el codigo original: cualquiera podia quedarse un puntero y
 * usarlo despues de que la lista lo hubiera borrado.
 */
class OverlayModel : public QObject
{
    Q_OBJECT

public:
    explicit OverlayModel(QObject *parent = nullptr);

    // --- Capas -----------------------------------------------------------
    bool addLayer(const QString &id, const QString &displayName = QString(),
                  int zOrder = 0);
    bool removeLayer(const QString &id);
    bool hasLayer(const QString &id) const;

    //! Capas ordenadas por zOrder ascendente: la ultima se pinta encima.
    QVector<LayerInfo> layers() const;
    std::optional<LayerInfo> layer(const QString &id) const;

    bool setLayerVisible(const QString &id, bool visible);
    bool setLayerEditable(const QString &id, bool editable);
    bool setLayerSelectable(const QString &id, bool selectable);
    bool setLayerZOrder(const QString &id, int z);
    bool setLayerZoomRange(const QString &id, int minZoom, int maxZoom);

    // --- Entidades -------------------------------------------------------
    /*!
     * \brief Anade una entidad y devuelve su identificador.
     *
     * Si \a feature.layerId esta vacio va a la capa por defecto. Si la capa
     * no existe, se crea: es mas util que fallar por un nombre nuevo.
     */
    qint64 addFeature(MapFeature feature);

    bool updateFeature(const MapFeature &feature);
    bool removeFeature(qint64 id);
    /*!
     * \brief Anade varias entidades de una vez: UN paso de deshacer y UNA senal
     *        \ref changed (y \ref layersChanged), en vez de una por entidad.
     *
     * Devuelve un id por entidad, en el mismo orden; las de geometria invalida no
     * entran y llevan -1. Cada alta avisa ademas con \ref featureAdded, que es barato
     * (lo escucha la persistencia); lo caro, el repintado, ocurre una sola vez.
     */
    QVector<qint64> addFeatures(const QVector<MapFeature> &features);
    void clearLayer(const QString &layerId);
    /*!
     * \brief Borra todas las entidades de un tipo (opcionalmente solo de una capa).
     *
     * Un solo paso de deshacer y una sola senal \ref changed. Devuelve cuantas se
     * borraron. Con \a layerId vacio mira todas las capas.
     */
    int clearType(const QString &type, const QString &layerId = QString());
    //! Cuantas entidades hay de cada tipo (de una capa o de todas). Las sin tipo
    //! se cuentan bajo la clave vacia.
    QMap<QString, int> typeCounts(const QString &layerId = QString()) const;
    //! Oculta o muestra todas las entidades de un tipo, sin tocar su visibilidad
    //! propia ni la de su capa. Es un FILTRO DE VISTA: no se guarda ni se deshace.
    void setTypeVisible(const QString &type, bool visible);
    bool isTypeVisible(const QString &type) const { return !m_tiposOcultos.contains(type); }
    QStringList hiddenTypes() const { return QStringList(m_tiposOcultos.constBegin(), m_tiposOcultos.constEnd()); }
    void clear();

    /*!
     * \brief Suspende una entidad (o la devuelve): sigue en el modelo pero no se ve.
     *
     * Es un FILTRO DE VISTA, como \ref setTypeVisible: no se guarda ni se deshace, y
     * no toca MapFeature::visible. Lo usa el cambio de pantalla de objetivos para
     * conservar los circulos y sectores cuyo objetivo no esta (MapView::sincronizaDuenos).
     * Si estaba seleccionada, deja de estarlo. false si no existe o ya estaba asi.
     */
    bool setFeatureSuspended(qint64 id, bool suspended);
    bool isFeatureSuspended(qint64 id) const { return m_suspendidas.contains(id); }
    //! ¿Se muestra? Ni su tipo esta oculto ni ella suspendida. NO mira
    //! MapFeature::visible ni la capa: eso lo comprueba quien dibuja.
    bool isFeatureShown(const MapFeature &f) const
    {
        return !m_tiposOcultos.contains(f.type) && !m_suspendidas.contains(f.id);
    }

    std::optional<MapFeature> feature(qint64 id) const;
    QVector<MapFeature> features() const;
    QVector<MapFeature> featuresInLayer(const QString &layerId) const;
    /*!
     * \brief Recorre las entidades de una capa (orden de id) sin copiarlas.
     *
     * \a fn devuelve false para parar. No debe modificar el modelo. Es lo que
     * usan el dibujo y las pruebas de acierto del raton.
     */
    void forEachInLayer(const QString &layerId,
                        const std::function<bool(const MapFeature &)> &fn) const;
    QVector<MapFeature> featuresOfType(const QString &type) const;
    int count() const { return static_cast<int>(m_features.size()); }

    // --- Geometria, para editar ------------------------------------------
    //! Con \a part (>= 0) el indice es de ESA parte de una entidad multi-parte (o la
    //! 0 de una de una sola parte); con -1, solo geometrias de una parte, como siempre.
    bool moveVertex(qint64 id, int index, const QGeoCoordinate &to, int part = -1);
    bool insertVertex(qint64 id, int index, const QGeoCoordinate &at, int part = -1);
    bool removeVertex(qint64 id, int index, int part = -1);
    bool moveFeature(qint64 id, double deltaLat, double deltaLon);
    //! Fija el desplazamiento de la ETIQUETA (px) de una entidad. false si no
    //! existe. Lo usa el arrastre del rotulo; persiste como cualquier cambio.
    bool setLabelOffset(qint64 id, const QPointF &offsetPx);

    // --- Deshacer y rehacer ----------------------------------------------
    /*!
     * \brief Marca el inicio de una accion deshacible.
     *
     * Se guarda una instantanea del estado completo. Con centenares de
     * entidades el coste es despreciable frente a la alternativa: un sistema
     * de comandos con su inverso para cada operacion, que hay que escribir y
     * mantener para cada tipo de edicion, y donde un inverso mal calculado
     * corrompe los datos sin avisar.
     *
     * Las operaciones que modifican el modelo la llaman solas. Se expone para
     * poder agrupar varias en un solo paso: arrastrar un vertice genera
     * decenas de moveVertex y debe deshacerse de una vez.
     */
    void beginUndoGroup();
    void endUndoGroup();

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool undo();
    bool redo();
    void clearUndoHistory();
    /*!
     * \brief Saca una capa de deshacer/rehacer (capas TEMPORALES: resultados de
     *        analisis, rutas de una reproduccion, capas fijas del paquete).
     *
     * Sus altas, bajas y vaciados no apilan nada, y al deshacer o rehacer se
     * conserva su contenido ACTUAL: una instantanea antigua no la hace
     * desaparecer ni reaparecer.
     */
    void setLayerUndoable(const QString &layerId, bool undoable);
    bool isLayerUndoable(const QString &layerId) const { return !m_sinDeshacer.contains(layerId); }
    int undoDepth() const { return static_cast<int>(m_undo.size()); }

    // --- Carga masiva ----------------------------------------------------
    /*!
     * \brief Sustituye TODO el contenido de una vez.
     *
     * Emite una sola senal 'changed' en vez de una por entidad, que con
     * cientos de ellas dispararia otros tantos repintados.
     */
    void setContents(const QVector<MapFeature> &features,
                     const QVector<LayerInfo> &layers = {});

    // --- Seleccion -------------------------------------------------------
    void setSelected(qint64 id);
    void clearSelection();
    qint64 selectedId() const { return m_selected; }

    //! Nombre de la capa a la que van las entidades sin capa indicada.
    static QString defaultLayerId() { return QStringLiteral("default"); }

    //! Ids de los circulos y sectores que tienen dueno (MapFeature::originTargetId o
    //! originFeatureId): los que hay que mantener sobre su dueno.
    QVector<qint64> ownedFeatureIds() const;
    /*!
     * \brief Quita los circulos y sectores cuyo dueno es alguno de estos objetivos, tambien los
     *        suspendidos. Devuelve cuantas entidades quito.
     *
     * Un solo aviso de cambio y sin paso de deshacer: es limpieza de la app, no una edicion, y
     * deshacerla devolveria sectores sin objetivo.
     */
    int removeOwnedByTargets(const QSet<qint64> &targetIds);
    //! Lleva el centro de un circulo o sector a \a center sin apilar un paso de deshacer (es
    //! seguir a su dueno, no una edicion). false si no existe o no es redondo.
    bool moveCenter(qint64 id, const QGeoCoordinate &center);

signals:
    //! Algo cambio y hay que repintar. Una sola senal: al que dibuja no le
    //! importa si fue un alta, una edicion o un cambio de visibilidad.
    void changed();

    void featureAdded(qint64 id);
    void featureUpdated(qint64 id);
    void featureRemoved(qint64 id);
    void selectionChanged(qint64 id);
    void layersChanged();
    //! Una entidad paso a estar suspendida o dejo de estarlo (\ref setFeatureSuspended).
    void featureSuspendedChanged(qint64 id, bool suspended);

private:
    QHash<qint64, MapFeature> m_features;
    QHash<QString, LayerInfo> m_layers;
    //! Indice capa -> ids ordenados, que se reconstruye solo cuando cambia quien
    //! pertenece a que capa (ver forEachInLayer).
    mutable QHash<QString, QVector<qint64>> m_idxCapa;
    mutable bool m_idxSucio = true;
    void reconstruirIndice() const;
    // Apoyo de las operaciones de vertice por parte (ver moveVertex).
    static const QVector<QGeoCoordinate> *vertexList(const MapFeature &f, int part);
    static QVector<QGeoCoordinate> *vertexListMutable(MapFeature &f, int part);
    static void syncFirstPart(MapFeature &f, int part);
    qint64 m_nextId = 1;
    qint64 m_selected = -1;

    struct Snapshot {
        QHash<qint64, MapFeature> features;
        QHash<QString, LayerInfo> layers;
        qint64 nextId = 1;
    };
    Snapshot snapshot() const;
    void restore(const Snapshot &s);
    void pushUndo();

    QVector<Snapshot> m_undo;
    QVector<Snapshot> m_redo;
    int m_groupDepth = 0;
    int m_maxUndo = 50;
    QSet<QString> m_sinDeshacer;   //!< Capas fuera de deshacer/rehacer.
    QSet<QString> m_tiposOcultos;  //!< Tipos ocultos por el filtro de vista.
    QSet<qint64> m_suspendidas;    //!< Entidades suspendidas (existen, no se ven).
};

} // namespace libmapa

#endif // LIBMAPA_WIDGET_OVERLAYMODEL_H_
