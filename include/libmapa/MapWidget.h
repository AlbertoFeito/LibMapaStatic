#ifndef LIBMAPA_MAPWIDGET_H_
#define LIBMAPA_MAPWIDGET_H_

#include "libmapa/Coordinates.h"
#include "libmapa/DataPackage.h"
#include "libmapa/GeoFile.h"
#include "libmapa/VectorFormats.h"
#include "libmapa/Elevation.h"
#include "libmapa/MapFeature.h"
#include "libmapa/MapTarget.h"
#include "libmapa/TargetSymbol.h"
#include "libmapa/MapTypes.h"
#include "libmapa/Places.h"
#include "libmapa/Proximity.h"
#include "libmapa/libmapa_export.h"

#include <QGeoCoordinate>
#include <QImage>
#include <QMap>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <QVariant>
#include <QWidget>
#include <limits>
#include <memory>
#include <optional>

namespace libmapa {

//! Ajustes de arranque del widget.
struct MapConfig
{
    /*!
     * \brief Carpeta del PAQUETE DE DATOS (la que contiene `mapa.json`), o la
     *        ruta del propio manifiesto. Es la forma recomendada:
     *
     *     cfg.dataDir = QCoreApplication::applicationDirPath() + "/datos";
     *
     * Con eso salen las capas base, la elevacion, las capas fijas, la BD de
     * entidades del usuario y el punto de arranque. Cualquier otro campo de
     * esta estructura que se rellene a mano TIENE PRIORIDAD sobre el paquete.
     * Vacio = sin paquete (configuracion clasica con datasetsFile).
     */
    QString dataDir;

    /*!
     * \brief Ruta al datasets.json generado por probe_db.
     *
     * Ahi estan las convenciones de cada BD: el mapeo de zoom, el esquema del
     * eje Y, el nivel de fondo garantizado y el relleno tipico. Nada de eso
     * se cablea en el codigo.
     */
    QString datasetsFile;

    //! Carpeta con ficheros de elevacion SRTM `.hgt` (nombres tipo `N19W077.hgt`) o,
    //! si no hay `.hgt`, con GeoTIFF (`.tif`/`.tiff`). Vacia = sin elevacion por
    //! carpeta. Opcional.
    QString elevationDir;

    //! Base de datos de elevacion (`.sqlitedb` generada por `dem_to_db`) o un
    //! fichero GeoTIFF (`.tif`/`.tiff`, en grados o Web Mercator). Si viene, TIENE
    //! PRIORIDAD sobre elevationDir. Vacia = no se usa. Opcional.
    QString elevationDbFile;

    //! Base de datos de BUSQUEDA de lugares (`lugares.sqlitedb`, la genera
    //! `osm_lugares_a_sqlitedb.py`). Si viene, TIENE PRIORIDAD sobre la del paquete
    //! (`"places"` en mapa.json). Vacia = la del paquete, o sin busqueda. Opcional.
    QString placesDbFile;

    //! Base de datos de ENTIDADES (puntos/lineas/poligonos dibujados). Si viene,
    //! el widget la carga al abrir y guarda SOLO lo que se dibuje/edite/borre
    //! (con antirebote). Vacia = sin persistencia automatica. Opcional.
    QString featuresDbFile;

    //! Guardado AUTOMATICO de entidades. Por defecto true (compatibilidad): si
    //! \a featuresDbFile viene vacio y se abre un paquete, se usa el fichero de
    //! entidades del paquete y se autoguarda ahi. Ponlo en \c false para que la
    //! app lleve un GUARDADO EXPLICITO (cargar/guardar a mano con
    //! loadFeaturesFrom/saveFeaturesTo): entonces NO se usa el fichero del
    //! paquete ni se autoguarda nada, aunque se abra un paquete.
    bool autosaveFeatures = true;

    QString initialLayerId;                    //!< Vacio = el del paquete o el primero del JSON.
    //! Invalido = el del paquete ("start.center"), o La Habana si no hay paquete.
    QGeoCoordinate initialCenter;
    int initialZoom = -1;                      //!< < 0 = el del paquete, o 10.

    int cacheMiB = 128;         //!< Memoria para teselas ya decodificadas.
    int debounceMs = 80;        //!< Agrupacion de peticiones al arrastrar.

    //! Color de las zonas sin ninguna tesela. Azul mar por defecto: las BD no
    //! guardan teselas de oceano abierto y ese color ES el mapa correcto.
    QColor noDataColor = QColor(0x9d, 0xd3, 0xdf);
};

/*!
 * \brief Widget de mapa embebible.
 *
 * Se usa asi, y esto es todo lo que hace falta:
 *
 *     libmapa::MapConfig cfg;
 *     cfg.dataDir = QCoreApplication::applicationDirPath() + "/datos";
 *
 *     auto *mapa = new libmapa::MapWidget(cfg, this);
 *     ui->contenedor->layout()->addWidget(mapa);
 *
 *     connect(ui->btnSat, &QPushButton::clicked, mapa, [mapa]{
 *         mapa->setBaseLayerId("satelital");
 *     });
 *
 * El motor de dibujo es QCustomPlot, pero NO aparece en esta cabecera. En el
 * codigo original, cmapaplot.h hacia #include "qcustomplot.h" y CMapaPlot
 * heredaba publicamente de QCustomPlot: cualquier proyecto que usara la
 * libreria se tragaba 300 KB de cabecera y veia doscientos metodos que no
 * deberia tocar. Aqui QCustomPlot queda dentro del PIMPL.
 *
 * Quien quiera acceso directo al QCustomPlot interno para dibujar sus propias
 * capas puede pedirlo con customPlot(), pero es una salida de emergencia
 * explicita, no la via normal.
 */
class LIBMAPA_EXPORT MapWidget : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(QString baseLayerId READ baseLayerId WRITE setBaseLayerId
                   NOTIFY baseLayerChanged)
    Q_PROPERTY(int zoom READ zoom WRITE setZoom NOTIFY zoomChanged)

public:
    explicit MapWidget(const MapConfig &config, QWidget *parent = nullptr);
    ~MapWidget() override;

    //! false si no se pudo abrir ninguna base de datos de mapas.
    bool isReady() const;
    QString lastError() const;

    //! Paquete de datos abierto (nombre, version, atribucion...). Invalido si el
    //! widget se configuro sin MapConfig::dataDir.
    DataPackageInfo packageInfo() const;

    /*!
     * \brief Problemas encontrados en los datos al abrir el paquete, uno por
     *        linea ("satelital: ..."). Vacio = todo bien.
     *
     * Con MapConfig::dataDir el widget hace una comprobacion RAPIDA (milisegundos)
     * de lo que dejaria el mapa en blanco sin decir nada: que falte un fichero,
     * que una base no abra o que sus imagenes no se puedan decodificar (falta el
     * plugin de imagen de Qt al desplegar). El mapa arranca igual con lo que si
     * funciona; la aplicacion decide si avisar. Para el informe completo,
     * con cobertura por zoom, esta la herramienta check_data.
     */
    QStringList dataWarnings() const;

    // --- Capa base -------------------------------------------------------
    QVector<BaseLayerInfo> availableBaseLayers() const;
    /*!
     * \brief Anade una capa base desde un fichero de teselas, con el mapa ya abierto.
     *
     * Vale un `.mbtiles` o una base de teselas `.sqlitedb`/`.db` (la libreria
     * detecta sola el esquema, el mapeo de zoom y el tamano de tesela, como
     * `probe_db`). La capa no se activa: usa \c setBaseLayerId con el id devuelto.
     *
     * \param id identificador de la capa; vacio = sale del nombre del fichero (y se
     *        hace unico si ya existe).
     * \return el id de la capa creada, o vacio si no se pudo; el motivo queda en
     *         \a error.
     */
    QString addBaseLayer(const QString &file, QString *error = nullptr,
                         const QString &id = QString());
    QString baseLayerId() const;
    bool setBaseLayerId(const QString &id);

    // --- Navegacion ------------------------------------------------------
    QGeoCoordinate center() const;
    void setCenter(const QGeoCoordinate &center);

    int zoom() const;
    void setZoom(int zoom);
    int minZoom() const;
    int maxZoom() const;

    //! Permite SOBRE-ZOOM por encima del maximo recomendado del dataset (hasta
    //! \a zoom). -1 restaura el limite normal. Pensado para herramientas de
    //! descarga (fill_map): navegar/enmarcar niveles altos (z15/16) que se van a
    //! bajar, aunque la base recomiende un maximo menor.
    void setMaxZoomOverride(int zoom);

    /*!
     * \brief Olvida las teselas en cache y vuelve a pedir las del viewport.
     *
     * Util despues de MODIFICAR la base de teselas por fuera (p. ej. tras
     * rellenar huecos con la herramienta de descarga): sin esto, la cache
     * seguiria mostrando lo de antes -incluidas las marcas de "no existe"-.
     */
    void reloadBaseLayer();

    /*!
     * \brief Grupos que se pueden encender y apagar de una capa base vectorial.
     *
     * Una capa de un MBTiles vectorial (pbf) se pinta con un estilo cuyas reglas
     * van por grupos: con el estilo por defecto, «Nombres de calles», «Nombres de
     * lugares», «Edificios», «Cimas» y «Limites administrativos». Cada uno se comporta como una capa mas.
     *
     * \param layerId capa base; vacio = la activa.
     * \return vacio si la capa no es vectorial (o no existe).
     */
    QVector<BaseLayerGroup> baseLayerGroups(const QString &layerId = QString()) const;

    /*!
     * \brief Muestra u oculta un grupo de una capa base vectorial.
     *
     * Las teselas de esa capa se vuelven a pintar sin (o con) ese grupo. El
     * estado de partida sale de "hiddenGroups" en mapa.json / datasets.json.
     * \return false si la capa no es vectorial o no tiene ese grupo.
     */
    bool setBaseLayerGroupVisible(const QString &group, bool visible,
                                  const QString &layerId = QString());

    /*!
     * \brief «Que hay aqui»: las entidades del MBTiles vectorial bajo un punto.
     *
     * Lee la tesela vectorial que contiene \a position (del overlay hibrido y de
     * la capa base, si son vectoriales) y devuelve las entidades a menos de
     * \a radiusMeters: calles, edificios, parques, lugares... con sus atributos
     * (tipo de via, superficie, altura del edificio, nombre...). Primero los
     * poligonos que contienen el punto y luego por cercania; si hay overlay, sus
     * entidades van antes que las de la base.
     *
     * \param radiusMeters  radio de busqueda; negativo = unos 8 pixeles al zoom actual.
     * \return vacio si ninguna capa visible es vectorial o no hay nada cerca.
     *         Bloquea lo que tarde una lectura de SQLite y un decodificado: pensado
     *         para un clic, no para llamarlo en bucle.
     */
    QVector<VectorFeatureInfo> vectorFeaturesAt(const QGeoCoordinate &position,
                                                double radiusMeters = -1.0) const;

    // --- Mapa hibrido: overlay de teselas vectoriales --------------------
    /*!
     * \brief Pone un MBTiles vectorial (pbf) ENCIMA de la capa base, sea cual sea.
     *
     * Es el «mapa hibrido»: el satelite (o el relieve, u OSM) con los nombres de
     * calles y lugares, las carreteras, los limites... del MBTiles vectorial
     * encima. Se pinta con fondo transparente y el estilo hibrido (rotulos
     * blancos con halo oscuro), o con \a styleFile. Cambiar de capa base no lo
     * toca. Sus grupos (calles, POI...) se encienden y apagan con
     * \c setVectorOverlayGroupVisible. Sustituye al overlay que hubiera.
     *
     * En el paquete de datos: "vectorOverlay": { "filePath": "cuba-osm.mbtiles" }.
     * \return false (motivo en \a error) si el fichero no es un MBTiles vectorial.
     */
    bool setVectorOverlay(const QString &file, QString *error = nullptr,
                          const QString &styleFile = QString());
    //! Quita el overlay vectorial.
    void clearVectorOverlay();
    bool hasVectorOverlay() const;
    //! Fichero del overlay vectorial (vacio si no hay).
    QString vectorOverlayFile() const;
    //! Muestra u oculta el overlay entero (sin olvidar sus grupos).
    void setVectorOverlayVisible(bool visible);
    bool isVectorOverlayVisible() const;
    //! Grupos del overlay que se pueden encender y apagar.
    QVector<BaseLayerGroup> vectorOverlayGroups() const;
    //! Muestra u oculta un grupo del overlay; false si no existe.
    bool setVectorOverlayGroupVisible(const QString &group, bool visible);

    //! Quita la marca que dejan SelectArea (el recuadro) o SelectPolygon (el
    //! contorno) tras emitir areaSelected / polygonSelected. Tambien se quitan
    //! solas al cambiar de herramienta.
    void clearAreaSelection();

    // --- Exportar la vista -----------------------------------------------
    /*!
     * \brief La vista actual como imagen, tal cual se ve.
     *
     * \a scale > 1 da mas pixeles por lado (lineas, textos y simbolos se
     * redibujan nitidos; las teselas se escalan). Imagen nula sin vista.
     */
    QImage renderImage(double scale = 1.0) const;

    /*!
     * \brief Guarda la vista actual en un fichero de imagen o PDF.
     *
     * El formato sale de la extension: .pdf, o cualquier formato de imagen de
     * Qt con escritura (.png, .jpg, .bmp, .tif...). En PDF las entidades, los
     * objetivos, la escala y la cuadricula van como VECTORES (se imprimen
     * nitidos a cualquier tamaño) y el pie indica la escala de impresion
     * (1:N) de la hoja. Titulo, pie, notas y atribucion: \ref MapExportOptions.
     * Escritura atomica: o queda el fichero completo, o no se toca.
     *
     * \return false con el motivo en \a error si no se pudo.
     */
    bool exportView(const QString &path,
                    const MapExportOptions &options = MapExportOptions(),
                    QString *error = nullptr);

    void zoomIn();
    void zoomOut();
    void fitBounds(const QGeoCoordinate &northWest,
                   const QGeoCoordinate &southEast);

    //! Extension visible ahora mismo.
    QGeoCoordinate visibleNorthWest() const;
    QGeoCoordinate visibleSouthEast() const;

    // --- Capas de entidades ----------------------------------------------
    /*!
     * \brief Crea una capa. Si ya existe, no hace nada y devuelve false.
     *
     * "Pueden existir varias de cada uno" se resuelve creando las capas que
     * hagan falta: una para zonas prohibidas, otra para puntos de interes,
     * otra para areas de vigilancia. La libreria no impone ninguna.
     */
    bool addFeatureLayer(const QString &id, const QString &displayName = QString(),
                         int zOrder = 0);
    bool removeFeatureLayer(const QString &id);
    QVector<LayerInfo> featureLayers() const;
    bool setFeatureLayerVisible(const QString &id, bool visible);
    /*!
     * \brief Permite o impide elegir con el ratón las entidades de una capa.
     *
     * Las capas fijas del paquete (overlays) arrancan NO seleccionables y ocultas:
     * son decoración de fondo (provincias, aguas, curvas de nivel) y un polígono
     * grande se llevaba el clic de lo que hay encima. Una app que quiera pincharlas
     * las activa con esto (o con \c "selectable": true en el overlay del mapa.json);
     * y las muestra con \ref setFeatureLayerVisible. Ver \c LayerInfo::selectable.
     */
    bool setFeatureLayerSelectable(const QString &id, bool selectable);
    bool setFeatureLayerZOrder(const QString &id, int zOrder);

    //! Fija el rango de zoom [minZoom, maxZoom] en que la capa se dibuja y se
    //! puede seleccionar (−1 = sin límite por ese lado). Fuera del rango la capa
    //! se oculta: pensado para capas de detalle (curvas de nivel) que estorban a
    //! vista general. En el paquete se declara con "minZoom"/"maxZoom" del overlay.
    bool setFeatureLayerZoomRange(const QString &id, int minZoom, int maxZoom);

    //! Marca una capa como TEMPORAL: se excluye del guardado (\a saveFeaturesTo),
    //! como las capas fijas del paquete. Para resultados de análisis o marcadores
    //! auxiliares que no deben persistir. \a transient=false la vuelve guardable.
    //! Una capa temporal tampoco entra en deshacer/rehacer: sus cambios no se
    //! apilan y un deshacer del usuario no la hace desaparecer ni reaparecer.
    void setFeatureLayerTransient(const QString &id, bool transient = true);

    // --- Entidades -------------------------------------------------------
    //! Devuelve el identificador asignado, o -1 si la geometria no es valida.
    qint64 addFeature(const MapFeature &feature);
    bool updateFeature(const MapFeature &feature);
    bool removeFeature(qint64 id);
    /*!
     * \brief Anade varias entidades de una vez, con UN solo repintado y UN solo
     *        paso de deshacer.
     *
     * Devuelve un id por entidad en el mismo orden (-1 en las de geometria
     * invalida, que no entran). Con miles de entidades es mucho mas rapido que
     * llamar a \ref addFeature una a una.
     */
    QVector<qint64> addFeatures(const QVector<MapFeature> &features);
    /*!
     * \brief Cuantas entidades hay de cada tipo (\ref MapFeature::type), de una
     *        capa o de todas. Las sin tipo cuentan bajo la clave vacia.
     *
     * Una capa hace de «categoria» y el tipo de «entidad»: filtrar, contar y borrar
     * por las dos cubre «mostrar solo los aerodromos internos» sin campos nuevos.
     */
    QMap<QString, int> featureTypeCounts(const QString &layerId = QString()) const;
    /*!
     * \brief Borra todas las entidades de un tipo (de una capa o de todas).
     *
     * Un solo repintado y un solo paso de deshacer. Devuelve cuantas borro.
     */
    int clearFeaturesOfType(const QString &type, const QString &layerId = QString());
    /*!
     * \brief Oculta o muestra todas las entidades de un tipo, sin tocar su
     *        visibilidad propia ni la de su capa.
     *
     * Es un filtro de vista: no se guarda, no se deshace y no afecta a las
     * consultas (\ref features, \ref featuresOfType), solo a lo que se ve y se
     * puede elegir con el raton.
     */
    void setFeatureTypeVisible(const QString &type, bool visible);
    bool isFeatureTypeVisible(const QString &type) const;
    //! Tipos ocultos ahora mismo por \ref setFeatureTypeVisible.
    QStringList hiddenFeatureTypes() const;
    void clearFeatureLayer(const QString &layerId);
    void clearFeatures();

    std::optional<MapFeature> feature(qint64 id) const;
    QVector<MapFeature> features() const;
    QVector<MapFeature> featuresInLayer(const QString &layerId) const;
    //! Filtra por la etiqueta de dominio que puso la aplicacion.
    QVector<MapFeature> featuresOfType(const QString &type) const;
    int featureCount() const;

    // --- Edicion de geometria --------------------------------------------
    //! Operaciones de vertice. Con \a part (>= 0) el \a index es de ESA parte de una
    //! entidad multi-parte (\ref MapFeature::parts) o la 0 de una de una sola parte; con
    //! -1, solo entidades de una sola parte, como siempre. Un circulo o un arco
    //! solo admite mover su vertice (el centro).
    bool moveVertex(qint64 id, int index, const QGeoCoordinate &to, int part = -1);
    bool insertVertex(qint64 id, int index, const QGeoCoordinate &at, int part = -1);
    bool removeVertex(qint64 id, int index, int part = -1);
    bool moveFeature(qint64 id, double deltaLat, double deltaLon);

    // --- Deshacer y rehacer ----------------------------------------------
    bool canUndo() const;
    bool canRedo() const;
    bool undo();
    bool redo();
    void clearUndoHistory();

    // --- Guardar y cargar ------------------------------------------------
    /*!
     * \brief Vuelca todas las entidades y capas a un fichero SQLite (manual).
     *
     * Volcado COMPLETO (borra y reescribe). Es la via manual: la app decide
     * cuando. Para guardado AUTOMATICO ver \ref setFeaturesDbFile.
     */
    bool saveFeaturesTo(const QString &databasePath);
    bool loadFeaturesFrom(const QString &databasePath);

    // --- Persistencia automatica de entidades ----------------------------
    /*!
     * \brief Enciende el guardado AUTOMATICO de entidades en \a databasePath.
     *
     * Si el fichero existe, lo carga ahora (reemplaza el contenido). A partir de
     * aqui, cada alta/edicion/borrado de entidad o capa se guarda SOLO, con un
     * pequeno antirebote que agrupa las rafagas (p.ej. arrastrar un vertice).
     * Cadena vacia = apaga la persistencia automatica (no borra el fichero).
     * Se puede fijar tambien al arrancar con \c MapConfig::featuresDbFile.
     *
     * NOTA: los OBJETIVOS en movimiento (TargetModel) no se persisten; esto es
     * solo para entidades dibujadas, que cambian a mano y en poco volumen.
     */
    void setFeaturesDbFile(const QString &databasePath);
    //! Fuerza un guardado inmediato al fichero de persistencia (si hay). Util al
    //! cerrar la app para no perder lo que estuviera en el antirebote.
    void saveFeaturesNow();

    // --- Ficheros .geo ---------------------------------------------------
    /*!
     * \brief Carga un fichero .geo como UNA sola entidad multi-parte.
     *
     * Un .geo puede llevar varios trazados separados por "0.0,0.0" (las aguas
     * jurisdiccionales son un anillo; "corredores" son parejas de lineas; las
     * divisiones administrativas, decenas de polilineas). Todo el fichero entra
     * como una unica entidad: si todos los trazados cierran es un poligono
     * multi-parte, si no una polilinea multi-parte. La capa se crea si no
     * existe.
     *
     * \return el identificador de la entidad creada, o -1 si el fichero no se
     *         pudo leer o no tenia trazados validos (el motivo queda en
     *         \a error).
     */
    qint64 loadGeoAsLayer(const QString &path, const QString &layerId,
                          const QString &displayName = QString(),
                          const FeatureStyle &style = FeatureStyle(),
                          QString *error = nullptr);

    /*!
     * \brief Carga las entidades de una BD vectorial (.sqlitedb con el esquema
     *        de VectorRepository) como una capa fija MÁS, sin reemplazar las
     *        entidades existentes (al revés que \a loadFeaturesFrom).
     *
     * Cada entidad conserva su estilo, etiqueta y atributos propios (p. ej. una
     * capa de curvas de nivel de \c dem_to_contours: índice gruesas+etiqueta, la
     * cota en \c atributos). Todas quedan bajo \a layerId. Pensada para capas de
     * solo lectura del paquete (overlays con fichero .sqlitedb); las entidades
     * siguen siendo seleccionables (para leer su cota), pero la capa no editable.
     *
     * \return el id de la primera entidad añadida, o -1 si la BD no abre o está
     *         vacía (el motivo queda en \a error).
     */
    qint64 loadFeaturesAsLayer(const QString &databasePath, const QString &layerId,
                               const QString &displayName = QString(),
                               QString *error = nullptr);

    /*!
     * \brief Importa un fichero GeoJSON, KML o GPX (segun su extension) como
     *        capa: cada entidad del fichero es una entidad del mapa.
     *
     * Conserva lo que traiga el fichero (nombre, descripcion, atributos y, en
     * GeoJSON/KML, el estilo; ver VectorFormats.h). La capa se crea si no existe
     * y las entidades se AÑADEN (no reemplazan lo que ya hubiera en ella).
     *
     * \return el id de la primera entidad añadida, o -1 si el fichero no se pudo
     *         leer o no tenia geometrias validas (el motivo queda en \a error).
     */
    qint64 importVectorFile(const QString &path, const QString &layerId,
                            const QString &displayName = QString(),
                            QString *error = nullptr);

    /*!
     * \brief Exporta entidades a GeoJSON, KML o GPX (segun la extension).
     *
     * Con \a layerId vacio exporta TODAS las entidades; si no, solo las de esa
     * capa. Para llevarlas a QGIS, Google Earth o un GPS. GPX no guarda
     * atributos ni estilo (sí nombre, descripcion y tipo).
     *
     * \return false si no hay nada que exportar o no se pudo escribir (el motivo
     *         queda en \a error).
     */
    bool exportVectorFile(const QString &path, const QString &layerId = QString(),
                          QString *error = nullptr);

    // --- Objetivos moviles (capa dinamica) -------------------------------
    /*!
     * \brief Da de alta o reemplaza un objetivo movil.
     *
     * Pensado para cientos de objetivos actualizandose en tiempo real. Van en
     * una capa propia que se repinta sola sin rehacer teselas ni entidades.
     * Si \a target.id es < 0 se asigna uno. Devuelve el identificador o -1.
     */
    //! \a time: hora del dato (p. ej. la del mensaje AIS); invalida = ahora.
    //! Es la hora del ORIGEN del historial si el objetivo es nuevo.
    qint64 addTarget(const MapTarget &target, const QDateTime &time = QDateTime());

    /*!
     * \brief Da de alta un objetivo CON su trayectoria ya recorrida.
     *
     * Para volver a mostrar una informacion que la app guardo (p. ej. al cambiar de
     * pantalla): \a history son sus puntos con hora, en orden de tiempo, del origen
     * al mas reciente. Equivale a \ref addTarget seguido de \ref setTargetHistory,
     * en un solo paso. La posicion actual es \a target.position.
     */
    qint64 addTarget(const MapTarget &target, const QVector<TargetTrackPoint> &history);

    /*!
     * \brief Sustituye el historial de un objetivo por el que da la app.
     *
     * Los puntos se guardan TAL CUAL (no se les aplica la distancia minima de
     * \ref setTargetHistoryMinDistance); se descartan los de posicion invalida o
     * sin hora. Si son mas que \ref setTargetHistoryLimit se aclaran una vez (el
     * origen y el ultimo se conservan): subir antes ese tope si se quieren todos.
     * La traza dibujada pasa a ser el final de ese historial y, si el ultimo punto
     * no es la posicion actual del objetivo, esta se anade al final. Las
     * actualizaciones siguientes (\ref updateTarget) continuan desde ahi.
     *
     * \return false si el objetivo no existe.
     */
    bool setTargetHistory(qint64 id, const QVector<TargetTrackPoint> &history);

    /*!
     * \brief Abre una CARGA de objetivos: mientras este abierta no se emiten las
     *        alertas de zona ni de proximidad.
     *
     * Para recargar una informacion entera (cambio de pantalla) sin que cada
     * objetivo que ya estaba dentro de una zona vuelva a dar la alarma. El estado
     * interno (quien esta en cada zona, pares en alerta, resaltado, lineas CPA) SI
     * se actualiza, asi que al cerrar \ref targetsInZone y \ref proximityAlerts
     * dicen la verdad y las transiciones siguientes se emiten con normalidad. No
     * se emiten \ref targetEnteredZone, \ref targetLeftZone,
     * \ref proximityAlertRaised ni \ref proximityAlertCleared (ni las de entidades
     * punto, \ref featureEnteredZone / \ref featureLeftZone, que puede provocar un
     * sector vigilado al reaparecer con su objetivo). Se puede anidar:
     * cada \c beginTargetLoad lleva su \ref endTargetLoad.
     *
     *     mapa->beginTargetLoad();
     *     mapa->clearTargets(true);                 // conserva sectores con dueno
     *     for (...) mapa->addTarget(objetivo, historia);
     *     mapa->endTargetLoad();
     */
    void beginTargetLoad();
    //! Cierra la carga abierta con \ref beginTargetLoad.
    void endTargetLoad();
    //! ¿Hay una carga de objetivos abierta?
    bool isLoadingTargets() const;

    /*!
     * \brief Da de alta o actualiza MUCHOS objetivos de una vez (cada uno con su historial).
     *
     * Equivale a llamar \ref addTarget(const MapTarget &, const QVector<TargetTrackPoint> &) con
     * cada uno, pero mucho mas barato: el mapa se repinta y las entidades con dueno se
     * sincronizan UNA vez, y las zonas, la proximidad y el filtro se evaluan UNA vez por objetivo
     * al final (con su historial ya puesto, del que sale la velocidad estimada), en vez de varias
     * a medida que se cargan. Las alertas se emiten con normalidad (envolver en
     * \ref beginTargetLoad si no se quieren).
     *
     * \return los ids, en el mismo orden (-1 donde la posicion no era valida).
     */
    QVector<qint64> addTargets(const QVector<TargetWithHistory> &targets);
    /*!
     * \brief REEMPLAZA todos los objetivos por \a targets: el cambio de pantalla en una llamada.
     *
     * Es \ref beginTargetLoad + \ref clearTargets(\a keepOwnedFeatures) + \ref addTargets +
     * \ref endTargetLoad: silencioso (no salta ninguna alarma de zona ni de proximidad por lo que
     * ya estaba dentro) y con los sectores con dueno suspendidos hasta que reaparezca su objetivo.
     * \a keepOwnedFeatures false los borra, como \ref clearTargets.
     */
    QVector<qint64> setTargets(const QVector<TargetWithHistory> &targets,
                               bool keepOwnedFeatures = true);

    //! Via rapida del tiempo real: nueva posicion (y rumbo) de un objetivo ya
    //! existente, anadiendola a su traza y a su historial. NaN en el rumbo lo
    //! deja como estaba; \a time es la hora del dato (invalida = ahora).
    bool updateTarget(qint64 id, const QGeoCoordinate &position,
                      double headingDeg = std::numeric_limits<double>::quiet_NaN(),
                      const QDateTime &time = QDateTime());

    bool setTargetLabel(qint64 id, const QString &text);
    //! Cambia el rotulo por segmentos de un objetivo ya existente (texto y color de cada
    //! segmento: el estado que pasa de «detectado» a «emergencia», por ejemplo) sin perder
    //! su traza ni su historial. Vacio = vuelve al texto plano de \ref setTargetLabel.
    //! false si el id no existe.
    bool setTargetLabelContent(qint64 id, const QVector<TargetLabelLine> &content);

    //! Desplazamiento de la ETIQUETA del objetivo respecto a su simbolo, en
    //! pixeles. Relativo: al moverse el objetivo la etiqueta lo sigue. Cuando no
    //! es nulo se traza una linea guia. false si el id no existe.
    //! Lo marca como PROPIO del objetivo (MapTarget::labelOffsetSet).
    bool setTargetLabelOffset(qint64 id, const QPointF &offsetPx);
    //! Quita el desplazamiento propio: el objetivo vuelve al por defecto.
    bool clearTargetLabelOffset(qint64 id);
    //! Desplazamiento por defecto de la etiqueta de los objetivos que no fijaron el
    //! suyo, en pixeles de pantalla (X a la derecha, Y hacia abajo). (0,0) al
    //! principio: pegada al simbolo, como siempre.
    QPointF defaultTargetLabelOffset() const;
    void setDefaultTargetLabelOffset(const QPointF &offsetPx);
    //! Aspecto comun de los rotulos de los objetivos: colocacion, fuente
    //! monoespaciada, ancho en caracteres y columnas por segmento. Ver
    //! \ref TargetLabelFormat; el valor por defecto es el rotulo de siempre.
    void setTargetLabelFormat(const TargetLabelFormat &format);
    TargetLabelFormat targetLabelFormat() const;
    //! Color del texto del rotulo del objetivo SELECCIONADO (en los segmentos sin
    //! color propio). Por defecto negro, como el resto del texto.
    void setTargetLabelSelectionColor(const QColor &color);
    QColor targetLabelSelectionColor() const;
    //! Caja del rotulo de un objetivo en pixeles, tal como se pinto en el ultimo
    //! repintado, o un rectangulo nulo si no se dibujo.
    QRect targetLabelRect(qint64 id) const;

    //! Cuelga (o reemplaza) un dato de dominio en un objetivo: AIS (mmsi, imo),
    //! ADS-B (callsign, squawk), telemetria de un UAV... La libreria los guarda
    //! y los devuelve tal cual, sin interpretarlos. false si el id no existe.
    bool setTargetAttribute(qint64 id, const QString &key, const QVariant &value);
    //! Valor de un atributo de un objetivo, o QVariant() invalido si no existe.
    QVariant targetAttribute(qint64 id, const QString &key) const;
    /*!
     * \brief Quita una clave de los atributos de un objetivo.
     *
     * La borra del mapa (no la deja con un QVariant() invalido, que obligaria a
     * comprobar \c isValid() en cada consumidor) y avisa para repintar: un dato obsoleto
     * deja de gobernar la simbologia sin reemplazar el objetivo entero (con
     * \ref addTarget se reevaluarian zonas y proximidad y se pisaria la hora de la
     * ultima actualizacion). Idempotente: repetirlo no cambia nada.
     *
     * \return false si el objetivo no existe o la clave no estaba.
     */
    bool removeTargetAttribute(qint64 id, const QString &key);

    /*!
     * \brief Muestra u oculta UN objetivo sin borrarlo (\ref MapTarget::visible).
     *
     * Oculto: no se dibuja ni se puede pinchar, y sus anillos, marcaciones, sectores y
     * circulos con dueno (quedan SUSPENDIDOS y reaparecen al mostrarlo) y las lineas de
     * alerta CPA tampoco se ven; sigue contando para las zonas vigiladas, las alertas
     * de proximidad (que se siguen emitiendo), \ref targets, \ref targetHistory y la
     * exportacion. Ocultar el objetivo resaltado le quita el resaltado
     * (\ref targetSelectionChanged con -1); al mostrarlo, hay que volver a seleccionarlo.
     * Manda sobre el filtro (\ref setTargetFilter) y se suma a \ref setTargetsVisible.
     *
     * \return false si el objetivo no existe.
     */
    bool setTargetVisible(qint64 id, bool visible);
    //! ¿Esta visible el objetivo (MapTarget::visible)? false si no existe. No mira el
    //! filtro, la agrupacion ni setTargetsVisible: solo el flag del propio objetivo.
    bool isTargetVisible(qint64 id) const;

    /*!
     * \brief Color PROPIO del halo del rotulo (formulario) de un objetivo.
     *
     * El halo blanco semitransparente de siempre no se lee si el texto es claro (un
     * objetivo blanco): con un halo oscuro, si. Un color valido lo sustituye; con alfa 0
     * no hay halo. El grosor (1 px) y la caja del raton no cambian. Se pinta igual en
     * todos los segmentos del formulario (\ref MapTarget::labelContent). No se persiste;
     * \ref updateTarget no lo toca. \return false si el objetivo no existe.
     */
    bool setTargetLabelHaloColor(qint64 id, const QColor &haloColor);
    //! Vuelve al halo por defecto (ver \ref setDefaultTargetLabelHaloColor). false si el
    //! objetivo no existe.
    bool clearTargetLabelHaloColor(qint64 id);
    /*!
     * \brief Halo por defecto de los rotulos de los objetivos que no fijaron el suyo.
     *
     * Con el mismo patron que \ref setDefaultTargetLabelOffset: los objetivos nuevos (y los que
     * se reconstruyen en un cambio de pantalla) nacen legibles sin que la app guarde el halo
     * en cada MapTarget. El color PROPIO de un objetivo (\ref setTargetLabelHaloColor) manda sobre
     * este. Un color invalido vuelve al blanco semitransparente de siempre; con alfa 0, sin halo.
     */
    void setDefaultTargetLabelHaloColor(const QColor &haloColor);
    //! Halo por defecto que se aplica: el que se fijo o, si no, el blanco de siempre
    //! (255, 255, 255, 200).
    QColor defaultTargetLabelHaloColor() const;
    //! Color propio del halo, o nullopt si usa el por defecto (o el objetivo no existe).
    std::optional<QColor> targetLabelHaloColor(qint64 id) const;

    //! Quita un objetivo. Si era el resaltado o el del formulario agarrado, deja
    //! de estarlo (se emiten \ref targetSelectionChanged /
    //! \ref targetLabelSelectionChanged). Sus circulos y sectores (los que lo tienen
    //! de dueno) se quitan con el.
    bool removeTarget(qint64 id);
    /*!
     * \brief Borra unos objetivos y TODO lo que cuelga de ellos, esten o no cargados.
     *
     * De cada id: el objetivo con su traza e historial, sus circulos y sectores con dueno
     * (MapFeature::originTargetId, tambien los SUSPENDIDOS por un cambio de pantalla), sus anillos y
     * las marcaciones que salen de el o llegan a el. Los demas ids no se tocan. Sirve para un
     * objetivo eliminado mientras su pantalla estaba oculta (un id) y para empezar de cero en
     * una pantalla (todos los suyos). No emite salidas de zona ni fin de alertas de proximidad,
     * como \ref removeTarget, y no deja paso de deshacer.
     *
     * \return cuantos elementos se borraron en total (objetivos, entidades, anillos y marcaciones).
     */
    int removeTargetsAndOwned(const QVector<qint64> &ids);
    /*!
     * \brief Quita todos los objetivos (y el resaltado, si lo habia).
     *
     * Con \a keepOwnedFeatures false (por defecto, como siempre) los circulos y
     * sectores con dueno en un objetivo (MapFeature::originTargetId) se quitan con
     * ellos. Con true quedan SUSPENDIDOS: siguen existiendo pero no se dibujan, no
     * se pueden pinchar ni cuentan como zona vigilada; cuando vuelve un objetivo
     * con el mismo id reaparecen sobre el. Es lo que usa un cambio de pantalla
     * (los ids deben ser unicos entre pantallas). Un \c clearTargets() posterior
     * sin conservar los quita tambien a ellos.
     */
    void clearTargets(bool keepOwnedFeatures = false);

    std::optional<MapTarget> target(qint64 id) const;
    QVector<MapTarget> targets() const;
    int targetCount() const;

    //! Registra como dibuja la APP el simbolo de cada objetivo: recibe el
    //! MapTarget (con kind/attributes) y devuelve un TargetSymbol (icono +
    //! rotacion por rumbo + escala). Sin proveedor, la libreria usa un galon por
    //! defecto. El juego de iconos lo trae la app, asi la libreria sigue siendo
    //! agnostica del dominio (buques, aeronaves, UAVs).
    void setTargetSymbolProvider(TargetSymbolProvider provider);

    //! Nivel de detalle para escalar a MILES de objetivos: si en un repintado
    //! hay mas visibles que \a maxLabels no se dibuja ninguna etiqueta (se
    //! solaparian), e igual con las trazas y \a maxTrails. El simbolo se dibuja
    //! siempre. Por defecto 150 y 400. Sube los topes si tu equipo va sobrado.
    void setTargetDetailBudget(int maxLabels, int maxTrails);

    //! Longitud de la traza de cada objetivo: < 0 = toda (ilimitada),
    //! 0 = sin traza, > 0 = las ultimas N posiciones (p. ej. 10, 100, 500).
    //! Es solo lo que se DIBUJA para todos; el historial completo va aparte.
    void setTargetTrailLength(int maxPoints);
    /*!
     * \brief Longitud PROPIA de la traza de un objetivo, que manda sobre la global.
     *
     * Mismos valores que \ref setTargetTrailLength (< 0 toda, 0 ninguna, N las ultimas N).
     * Es lo que se MUESTRA: el historial (\ref targetHistory, con su propio limite y su
     * distancia minima) no cambia nunca. Al ampliarla (de 100 a 500) la traza se
     * reconstruye desde el historial, sus ultimos N puntos, y se ve al momento; si el
     * historial tiene menos, los que haya. El tope global de trazas visibles
     * (\ref setTargetDetailBudget) sigue aplicando. No se persiste; \ref updateTarget no la
     * toca. \return false si el objetivo no existe.
     */
    bool setTargetTrailLengthFor(qint64 id, int maxPoints);
    //! Quita la longitud propia: el objetivo vuelve a la global. false si no existe.
    bool clearTargetTrailLengthFor(qint64 id);
    //! Longitud de traza que se aplica al objetivo: la propia o, si no la tiene, la
    //! global (tambien para un id que no existe).
    int targetTrailLengthFor(qint64 id) const;

    /*!
     * \brief Historial completo de un objetivo: todas sus posiciones con hora,
     *        desde que se vio por primera vez en el sistema hasta ahora.
     *
     * Se guarda mientras el objetivo exista (se pierde con \ref removeTarget o
     * \ref clearTargets: leelo antes si la app quiere archivarlo) y es
     * independiente de la traza dibujada (\ref setTargetTrailLength). El primer
     * punto es el ORIGEN. Al seleccionar un objetivo se dibuja entero, con el
     * origen marcado (\ref setSelectedTargetHistoryVisible).
     *
     * Memoria acotada: no se anotan puntos a menos de
     * \ref setTargetHistoryMinDistance metros del anterior (1 m por defecto) y,
     * pasado \ref setTargetHistoryLimit puntos (5000 por defecto), se aclaran
     * los intermedios — el origen y la ultima posicion nunca se pierden.
     */
    QVector<TargetTrackPoint> targetHistory(qint64 id) const;
    //! Origen de un objetivo: donde y cuando se vio por primera vez (invalido si
    //! no existe).
    TargetTrackPoint targetOrigin(qint64 id) const;
    void setTargetHistoryLimit(int maxPoints);
    /*!
     * \brief Tope actual de puntos del historial por objetivo (5000 por defecto).
     *
     * Conviene que quede con margen sobre los historiales que se cargan: al pasarlo se aclaran los
     * puntos intermedios y el historial baja a la mitad.
     */
    int targetHistoryLimit() const;
    void setTargetHistoryMinDistance(double meters);
    //! El objetivo seleccionado dibuja todo su historial desde el origen
    //! (activo por defecto).
    void setSelectedTargetHistoryVisible(bool on);
    /*!
     * \brief Exporta el historial de objetivos a GPX, con la hora de cada punto.
     *
     * Un track por objetivo (nombre = primera linea de su etiqueta, tipo =
     * su \c kind, y su id como extension libmapa:targetId), con el historial
     * completo desde el origen. Con \a ids vacio exporta todos. Se puede
     * reproducir en el tiempo en QGIS o GPXSee, o releer con parseGpxTracks.
     *
     * \return false si no hay ningun historial o no se pudo escribir (el motivo
     *         queda en \a error).
     */
    bool exportTargetHistory(const QString &path,
                             const QVector<qint64> &ids = QVector<qint64>(),
                             QString *error = nullptr);
    //! Muestra u oculta la capa de objetivos entera.
    void setTargetsVisible(bool visible);

    //! Objetivo movil mas cercano a un punto de la pantalla (coords del widget)
    //! dentro de \a tolerancePx, o -1. Para "clic en un objetivo -> sus datos".
    qint64 targetAt(const QPoint &pixelPos, double tolerancePx = 14.0) const;
    //! Resalta un objetivo (-1 = ninguno): un halo y su etiqueta forzada. Sin
    //! herramienta activa, un clic sobre un objetivo ya lo selecciona y emite
    //! \ref targetClicked; esto permite hacerlo tambien desde codigo.
    void setSelectedTarget(qint64 id);
    qint64 selectedTarget() const;
    //! Quita el resaltado del objetivo (equivale a setSelectedTarget(-1)). Para que
    //! la APP deseleccione cuando acabe una interaccion suya (al volver de un menu
    //! contextual, al cerrar una tarjeta, desde un boton «Deseleccionar»...), sin
    //! depender de que el usuario pulse Esc o haga clic en vacio.
    void clearSelectedTarget();

    /*!
     * \brief Formulario de objetivo AGARRADO (-1 = ninguno), aparte del objetivo.
     *
     * Agarrar el formulario y elegir el objetivo son gestos distintos: pulsar el
     * formulario con el boton de arrastre (\ref setTargetLabelDragButton) lo marca
     * como agarrado (un marco del color de seleccion y ese color en los segmentos
     * sin color propio) SIN resaltar el icono, y al soltar vuelve a -1. Tambien
     * vuelve a -1 con Esc, con un clic en vacio o en otro objetivo. Desde codigo
     * sirve para probarlo o para resaltar un formulario concreto.
     */
    void setTargetLabelSelected(qint64 id);
    qint64 targetLabelSelected() const;
    //! Equivale a setTargetLabelSelected(-1).
    void clearTargetLabelSelected();

    /*!
     * \brief Boton con el que se arrastra el formulario de un objetivo cuando no
     *        hay herramienta activa: Qt::LeftButton (por defecto) o Qt::RightButton.
     *
     * Con el derecho, el izquierdo queda libre para la herramienta activa y el clic
     * derecho sobre un formulario lo arrastra en vez de abrir el menu contextual;
     * sobre el icono, una entidad o el vacio sigue emitiendo \ref contextMenuRequested.
     * Otro boton se ignora.
     */
    void setTargetLabelDragButton(Qt::MouseButton button);
    Qt::MouseButton targetLabelDragButton() const;

    // --- Alertas de zona (objetivos que entran o salen de un area) --------
    /*!
     * \brief Vigila una entidad POLIGONAL como zona de alerta.
     *
     * Desde ese momento, cada vez que un objetivo movil entra o sale de ella se
     * emite \ref targetEnteredZone o \ref targetLeftZone. Que la zona sea
     * "prohibida", "de interes" o "de fondeo" lo decide la app (con el \c type
     * o los atributos de la entidad); la libreria solo hace la geometria.
     *
     * - Los objetivos que YA estan dentro al empezar a vigilar producen una
     *   entrada: asi la app se entera de lo que hay en la zona.
     * - "Dentro" es lo que se ve dentro en el mapa (lados rectos en la
     *   proyeccion del mapa). En una entidad multi-parte basta con una parte.
     * - Si la entidad cambia de forma (edicion, arrastre, deshacer), se
     *   reevalua y se emiten las entradas/salidas que provoque. Si se borra,
     *   se deja de vigilar sin emitir salidas.
     * - Borrar un objetivo (o \ref clearTargets) tampoco emite salidas: no se
     *   ha ido, ha dejado de existir. Una posicion invalida si lo saca.
     * - Tambien se vigilan las ENTIDADES PUNTO (marcadores que el operador pone
     *   o arrastra), con sus propias señales \ref featureEnteredZone /
     *   \ref featureLeftZone: los ids de entidad y de objetivo son espacios
     *   distintos. Cuenta su (primera) posicion; borrarla no es «salir».
     * - La vigilancia no se guarda con las entidades: la app la vuelve a pedir
     *   al cargar (p. ej. para todas las entidades de cierto \c type).
     *
     * Coste: cada actualizacion de un objetivo se compara con todas las zonas
     * vigiladas, con un descarte rapido por caja envolvente.
     *
     * \return false si no existe la entidad o no es un poligono.
     */
    bool watchZone(qint64 featureId);
    //! Deja de vigilar una zona (sin emitir salidas). false si no se vigilaba.
    bool unwatchZone(qint64 featureId);
    bool isZoneWatched(qint64 featureId) const;
    //! Ids de las entidades vigiladas como zona, ordenados.
    QVector<qint64> watchedZones() const;
    //! Objetivos que estan ahora dentro de una zona vigilada, ordenados.
    QVector<qint64> targetsInZone(qint64 featureId) const;
    //! Zonas vigiladas en las que esta ahora un objetivo, ordenadas.
    QVector<qint64> zonesOfTarget(qint64 targetId) const;
    //! Entidades PUNTO que estan ahora dentro de una zona vigilada, ordenadas.
    QVector<qint64> featuresInZone(qint64 zoneFeatureId) const;
    //! Zonas vigiladas en las que esta ahora una entidad punto, ordenadas.
    QVector<qint64> zonesOfFeature(qint64 featureId) const;
    /*!
     * \brief Consulta puntual: objetivos dentro de un poligono cualquiera.
     *
     * Para la zona que marca el usuario con SelectArea / SelectPolygon (o
     * cualquier otra), sin vigilarla ni crear entidad. Mismo criterio de
     * "dentro" que las alertas. Ids ordenados.
     */
    QVector<qint64> targetsInArea(const QVector<QGeoCoordinate> &polygon) const;
    //! Entidades con algun vertice dentro del poligono, ordenadas por id.
    QVector<qint64> featuresInArea(const QVector<QGeoCoordinate> &polygon) const;
    //! Resalte en el mapa (activo por defecto): una zona vigilada con algo
    //! dentro se pinta con borde ancho y velo del color de alerta, y cada
    //! entidad punto dentro de una zona lleva un aro. Los objetivos moviles los
    //! marca la app con su proveedor de simbolos (\ref zonesOfTarget).
    void setZoneAlertHighlight(bool on);
    bool isZoneAlertHighlight() const;
    void setZoneAlertColor(const QColor &color);

    // --- Alertas de proximidad (CPA/TCPA) ----------------------------------
    /*!
     * \brief Avisa de los pares de objetivos que van a pasar demasiado cerca.
     *
     * Un par entra en alerta si ya estan a menos de \a distanceMeters, o si
     * su punto de maximo acercamiento (CPA) cae por debajo de esa distancia en
     * los proximos \a horizonSeconds (TCPA). Se emite
     * \ref proximityAlertRaised al entrar y \ref proximityAlertCleared al
     * salir, y el mapa dibuja por donde se cruzan (\ref setProximityLinesVisible).
     *
     * - Se reevalua cada vez que se mueve cualquiera de los dos.
     * - Velocidad y rumbo: los que dé la app con \ref setTargetVelocity (p. ej.
     *   SOG/COG del AIS) o, si no, los estimados por la traza de los ultimos
     *   30 s. La libreria no interpreta MapTarget::speed (sus unidades son
     *   cosa de la app).
     * - Si las ultimas posiciones son de horas distintas, se compara llevando
     *   la mas antigua a la hora de la otra por estima.
     * - Borrar un objetivo no emite fin de alerta (ha dejado de existir).
     *
     * \a distanceMeters <= 0 apaga las alertas (las activas terminan con su
     * señal) y deja de calcular: sin alertas, coste cero. Cada movimiento cuesta
     * O(objetivos), con un descarte rapido de los que no pueden acercarse.
     */
    void setProximityAlert(double distanceMeters, double horizonSeconds = 600.0);
    double proximityAlertDistance() const;
    double proximityAlertHorizon() const;
    //! Pares en alerta ahora, ordenados.
    QVector<ProximityAlert> proximityAlerts() const;
    //! CPA/TCPA de dos objetivos cualesquiera, ahora (este o no activa la
    //! alerta). Invalido si alguno no existe.
    CpaResult targetCpa(qint64 targetA, qint64 targetB) const;
    /*!
     * \brief Velocidad (m/s) y rumbo (grados) de un objetivo, dados por la app.
     *
     * Para las alertas de proximidad: mandan sobre la estima por la traza.
     * Con \a speedMetersPerSecond NaN se vuelve a estimar. Se olvida al borrar
     * el objetivo. false si no existe. (Nudos: knotsToMetersPerSecond.)
     */
    bool setTargetVelocity(qint64 id, double speedMetersPerSecond, double courseDeg);
    /*!
     * \brief Velocidad VERTICAL (m/s, positiva = ascendiendo) de un objetivo, dada por la app.
     *
     * Solo cuenta para el CPA en 3D (\ref TargetKindProfile::useAltitude). Sin darla, se
     * toma 0 (vuelo nivelado): la libreria no estima la vertical por la traza porque el
     * historial no guarda altura. NaN la olvida. Se olvida al borrar el objetivo. false si no existe.
     */
    bool setTargetVerticalSpeed(qint64 id, double metersPerSecond);
    /*!
     * \brief Fija (o suelta) el rotulo de un objetivo: se dibuja SIEMPRE.
     *
     * Salta el declutter y el presupuesto de rotulos (como el objetivo seleccionado), el
     * atenuado del filtro y \ref setTargetLabelKindsHidden. No manda sobre
     * MapTarget::labelVisible = false ni sobre ocultar el objetivo. false si no existe.
     */
    bool setTargetLabelPinned(qint64 id, bool pinned);
    /*!
     * \brief Da a la traza de un objetivo un color por ALTURA (ver MapTarget::trailAltitudeScale).
     *
     * Necesita que la app de la altura en las posiciones (\c QGeoCoordinate::altitude, metros) en
     * addTarget / updateTarget o en el historial. Manda sobre la global
     * (\ref setDefaultTargetTrailAltitudeScale); una escala VACIA deja a este objetivo con un solo color.
     * Solo cambia el dibujo: el historial, las zonas y las alertas no. false si el objetivo no existe.
     */
    bool setTargetTrailAltitudeScale(qint64 id, const AltitudeColorScale &scale);
    //! Quita la escala propia: vuelve a valer la global (o el color unico si no hay global).
    bool clearTargetTrailAltitudeScale(qint64 id);
    /*!
     * \brief Escala de color por altura de TODOS los objetivos que no fijaron la suya.
     *
     * Se fija una vez y sobrevive al cambio de pantalla: no hay que repetirla en cada MapTarget.
     * Una escala vacia equivale a \ref clearDefaultTargetTrailAltitudeScale.
     */
    void setDefaultTargetTrailAltitudeScale(const AltitudeColorScale &scale);
    //! Quita la escala global: sin escala propia, la traza es de un solo color.
    void clearDefaultTargetTrailAltitudeScale();
    //! Escala global actual (vacia = ninguna).
    AltitudeColorScale defaultTargetTrailAltitudeScale() const;
    /*!
     * \brief Cambia el color del SIMBOLO de un objetivo (MapTarget::color), y solo ese.
     *
     * La traza conserva el color que tenia: si iba con el del simbolo, queda fijado como propio
     * (MapTarget::trailColor). No toca posicion, historial, zonas ni alertas. Con iconos de la app
     * (\ref setTargetSymbolProvider), el proveedor debe leer MapTarget::color. false si el objetivo
     * no existe o el color no es valido.
     */
    bool setTargetColor(qint64 id, const QColor &color);
    //! Color propio de la traza y del recorrido; invalido = vuelve a seguir al del simbolo. false
    //! si el objetivo no existe.
    bool setTargetTrailColor(qint64 id, const QColor &color);
    /*!
     * \brief Dibuja la traza de un objetivo en linea o por PUNTOS, uno por posicion recibida.
     *
     * Con escala de altura, cada punto toma el color de la banda de su altura. Los que caerian
     * pegados en pantalla (a menos de 5 px del anterior) no se pintan: al acercar el mapa aparecen.
     * Vale tambien para el recorrido del objetivo resaltado. false si el objetivo no existe.
     */
    bool setTargetTrailStyle(qint64 id, TargetTrailStyle style);
    /*!
     * \brief Escribe sobre la traza de un objetivo el MINUTO de cada instante.
     *
     * La marca cae donde estaba el objetivo en el segundo 00 de cada minuto, interpolando entre
     * las dos posiciones vecinas segun sus horas. Rotulo: el minuto («34», «35»...) y, al cambiar
     * de hora, la hora completa («13:00»); en hora LOCAL. Si no caben todos, se quedan los mas
     * redondos (horas, medias, cuartos...). Se combina con cualquier estilo de traza; cubre la traza
     * dibujada (\ref setTargetTrailLength) y, si es el resaltado, todo su recorrido. Entre dos
     * posiciones separadas mas de 24 horas no se interpola. false si el objetivo no existe.
     */
    bool setTargetTrailMinuteMarks(qint64 id, bool on);
    //! ¿Tiene el rotulo fijado? (false si no existe).
    bool isTargetLabelPinned(qint64 id) const;
    /*!
     * \brief Oculta el ROTULO (no el simbolo ni la traza) de los objetivos de estas clases.
     *
     * Para despejar un tipo de medio sin esconderlo. Los objetivos con el rotulo fijado, el
     * seleccionado y el formulario agarrado conservan el suyo. Lista vacia = todos como antes.
     */
    void setTargetLabelKindsHidden(const QStringList &kinds);
    QStringList targetLabelKindsHidden() const;

    // --- Perfil por tipo de medio y antiguedad de la informacion -------------
    /*!
     * \brief Define lo que la app decide de un tipo de medio (\ref MapTarget::kind).
     *
     * Dos cosas, ambas configurables y apagadas por defecto: si es un medio AEREO (el CPA
     * usa la altura; ver \ref TargetKindProfile::useAltitude) y a partir de cuantos segundos
     * sin posicion nueva su informacion es VIEJA o esta PERDIDA. Se reevalua en el acto
     * lo que depende de ello. Un reloj interno (1 s) vigila las edades mientras haya algun
     * umbral definido; sin ninguno, coste cero. Ver \ref targetAgeState.
     */
    void setTargetKindProfile(const QString &kind, const TargetKindProfile &profile);
    //! Quita el perfil de un tipo (vuelve a no tener altura ni umbrales).
    void removeTargetKindProfile(const QString &kind);
    //! Perfil de un tipo (todo apagado si no se definio).
    TargetKindProfile targetKindProfile(const QString &kind) const;
    /*!
     * \brief Antiguedad de la informacion de un objetivo segun el perfil de su tipo.
     *
     * Edad = hora actual menos la hora de su ULTIMA posicion (la que dio la app en
     * addTarget/updateTarget, o la actual si no dio ninguna). Sin umbrales para su tipo es
     * siempre Fresh. Un objetivo que no existe devuelve Fresh.
     */
    TargetAgeState targetAgeState(qint64 id) const;
    //! Segundos desde la ultima posicion del objetivo; NaN si no existe.
    double targetAgeSeconds(qint64 id) const;
    /*!
     * \brief Atenua en el mapa los objetivos viejos y perdidos (opt-in; apagado por defecto).
     *
     * Con \a enabled los Old se dibujan con \a oldOpacity y los Lost con \a lostOpacity (0..1);
     * la traza y el rotulo no cambian. \a enabled false lo devuelve todo a su aspecto original.
     * Un objetivo seleccionado se ve siempre normal.
     */
    void setTargetAgeDimming(bool enabled, double oldOpacity = 0.6, double lostOpacity = 0.3);
    /*!
     * \brief Reloj con el que se mide la edad (ms desde epoch, UTC). Por defecto, el del sistema.
     *
     * La app lo cambia para reproducir una grabacion (la hora de los datos, no la del PC) o
     * para probar. Vacio = el del sistema. No fuerza una reevaluacion: ver \ref refreshTargetAges.
     */
    void setTargetAgeClock(std::function<qint64()> nowMsecs);
    //! Reevalua ahora la antiguedad de todos los objetivos (la hace sola cada segundo).
    void refreshTargetAges();
    // --- Agrupacion de objetivos ------------------------------------------
    /*!
     * \brief Agrupa los objetivos cercanos en pantalla en un circulo con su
     *        numero (ver \ref TargetClustering). Desactivada por defecto.
     *
     * Solo cambia como se dibujan: los objetivos siguen existiendo y contando
     * para alertas y filtros. Un objetivo dentro de un grupo no se puede
     * pinchar suelto (\ref targetAt); el grupo emite \ref targetClusterClicked.
     */
    void setTargetClustering(const TargetClustering &clustering);
    TargetClustering targetClustering() const;
    //! Ids del grupo dibujado bajo \a pixelPos (coordenadas del widget), o vacio.
    QVector<qint64> targetClusterAt(const QPoint &pixelPos) const;

    // --- Filtro de objetivos ----------------------------------------------
    /*!
     * \brief Muestra solo los objetivos que cumplen \a filter (por clase,
     *        velocidad, zona o un criterio de la app); el resto se oculta o
     *        se atenua. Ver \ref TargetFilter.
     *
     * Se reevalua cada objetivo al moverse o al cambiar su velocidad, y todos
     * al cambiar el filtro. Un objetivo oculto no se puede pinchar
     * (\ref targetAt), pero sigue existiendo: cuenta para las alertas de zona
     * y de proximidad, y para \ref targets. Un filtro vacio quita el filtro.
     */
    void setTargetFilter(const TargetFilter &filter);
    void clearTargetFilter();
    bool hasTargetFilter() const;
    //! ¿Pasa el objetivo el filtro actual? true sin filtro; false si no existe.
    bool targetPassesFilter(qint64 id) const;
    //! Objetivos que NO pasan el filtro (ocultos o atenuados), ordenados.
    QVector<qint64> filteredOutTargets() const;

    //! Lineas de maximo acercamiento de los pares en alerta (activo por defecto).
    void setProximityLinesVisible(bool on);
    bool isProximityLinesVisible() const;
    void setProximityColor(const QColor &color);

    // --- Seleccion -------------------------------------------------------
    qint64 selectedFeature() const;
    void selectFeature(qint64 id);
    void clearSelection();

    //! Entidad bajo un punto de la pantalla, o -1. Es una CONSULTA (tooltips,
    //! lecturas de cota): mira tambien las capas fijas del paquete aunque no sean
    //! seleccionables (provincias, curvas...) y no cambia la seleccion. Lo que se
    //! puede ELEGIR con el raton es lo que devuelve \ref hitTest.
    qint64 featureAt(const QPoint &pixel, double tolerancePx = 8.0) const;
    //! Igual que \ref featureAt y, ademas, la PARTE de la entidad que cae bajo el pixel
    //! en \a subIndex (-1 si es de una sola parte o no hay entidad).
    qint64 featureAt(const QPoint &pixel, double tolerancePx, int *subIndex) const;
    //! TODAS las entidades que se pueden elegir bajo un punto de la pantalla, de
    //! arriba abajo (capa mas alta primero; en cada capa, la mas cercana primero).
    //! Es la lista que lleva \ref MapHit::features en \ref contextMenuRequested y
    //! \ref elementClicked. No cambia la seleccion.
    QVector<MapHitFeature> featuresAt(const QPoint &pixel, double tolerancePx = 8.0) const;
    //! Caja, en pixeles, del rotulo propio de la parte \a part de una entidad
    //! multi-parte (\ref PartInfo::name), o un rectangulo nulo si no lo tiene.
    QRect featurePartLabelRect(qint64 id, int part) const;
    /*!
     * \brief Todo lo que hay bajo un pixel: objetivo suelto, grupo de
     *        objetivos, entidad, anillos o marcacion, y la coordenada.
     *
     * Lo mismo que \ref targetAt, \ref targetClusterAt, \ref featureAt y el
     * hit-test de anillos/marcaciones en una sola llamada. Ver \ref MapHit.
     */
    MapHit hitTest(const QPoint &pixel) const;

    //! Entidad cuyo ROTULO cae bajo el pixel, o -1. Permite seleccionar/arrastrar
    //! la etiqueta por separado de la geometria.
    qint64 featureLabelAt(const QPoint &pixel) const;
    //! Caja del rotulo de una entidad, en pixeles del widget, tal como se ve ahora
    //! (con su LabelAnchor, su desplazamiento y su tamano de fuente), o un
    //! rectangulo nulo si la entidad no existe o no tiene rotulo visible.
    QRect featureLabelRect(qint64 id) const;
    //! Objetivo cuyo ROTULO dibujado cae bajo el pixel, o -1.
    qint64 targetLabelAt(const QPoint &pixel) const;
    //! Marcacion (\ref addBearingLine) cuyo ROTULO dibujado cae bajo el pixel, o -1.
    //! Usa lo pintado en el ultimo repintado: en un mapa que aun no se ha mostrado
    //! no hay rotulos que acertar.
    qint64 bearingLabelAt(const QPoint &pixel) const;
    //! Desplaza el rotulo de una marcacion respecto al centro de su linea (px).
    //! Una linea guia lo une a la marcacion. En pantalla se hace arrastrandolo
    //! con el raton. false si el id no es de una marcacion.
    bool setBearingLabelOffset(qint64 id, const QPointF &offsetPx);

    //! Fija el desplazamiento de la etiqueta de una entidad (px) y lo persiste.
    //! false si el id no existe.
    bool setFeatureLabelOffset(qint64 id, const QPointF &offsetPx);

    // --- Elevacion -------------------------------------------------------
    //! Cota del terreno (metros) en \a position leida del origen de elevacion
    //! configurado (carpeta `.hgt` o base de datos), o NaN si no hay dato (sin
    //! origen, tile ausente o hueco). Comprueba el resultado con std::isnan.
    double elevationAt(const QGeoCoordinate &position) const;
    //! Usa en caliente una CARPETA de ficheros `.hgt` o GeoTIFF como origen
    //! (vacia = quita). El formato lo reconoce la libreria por lo que haya dentro.
    void setElevationDir(const QString &dir);
    //! Usa en caliente una BASE DE DATOS `.sqlitedb` o un fichero GeoTIFF como
    //! origen (vacia = quita).
    void setElevationDb(const QString &dbFile);
    //! Que hay cargado como origen de elevacion, en una linea para mostrarla al
    //! usuario (p. ej. «42 GeoTIFF, lat 19.0..24.0, lon -85.0..-74.0»). Vacia si no
    //! hay elevacion utilizable: sin origen, o una carpeta sin `.hgt` ni GeoTIFF.
    QString elevationDescription() const;
    //! Problemas de la ultima carga de elevacion (p. ej. GeoTIFF ilegibles, o una
    //! carpeta sin datos), uno por elemento. Vacia si todo fue bien.
    QStringList elevationWarnings() const;

    // --- Busqueda de lugares ---------------------------------------------
    //! Usa en caliente una base de datos de lugares (vacia = quita la busqueda).
    void setPlacesDb(const QString &dbFile);
    //! ¿Hay un indice de lugares utilizable? (la app puede mostrar o no el buscador)
    bool hasPlaces() const;
    /*!
     * \brief Lugares cuyo nombre contiene todas las palabras de \a text, sin
     *        distinguir mayusculas ni tildes, mejores primero (ciudades antes que
     *        aldeas, y los que empiezan por lo escrito antes). Sin internet.
     *
     * Lista vacia si \a text esta vacio o no hay indice. Pensado para llamarlo
     * mientras se escribe: es una consulta indexada y tarda milisegundos.
     */
    QVector<Place> searchPlaces(const QString &text, int limit = 10) const;
    //! Centra el mapa en \a place con el zoom que le corresponde (ver
    //! \c Place::suggestedZoom, limitado al maximo de la capa activa).
    void goToPlace(const Place &place);

    // --- Busqueda de puntos de interes (MBTiles vectorial) -----------------
    //! ¿Hay alguna capa vectorial (el overlay hibrido o la base) donde buscar
    //! puntos de interes? A diferencia de \c hasPlaces, no hace falta ningun indice.
    bool canSearchPointsOfInterest() const;
    /*!
     * \brief Puntos de interes (farmacias, hospitales, gasolineras...) cuyo nombre o
     *        tipo casa con \a text, cerca del centro del mapa.
     *
     * Lee la capa `poi` de las teselas vectoriales (z14 o la mas alta que tenga el
     * MBTiles) a menos de \a radiusMeters del centro, del overlay hibrido y de la
     * base. Cada palabra de \a text tiene que estar en el nombre o en el tipo, en
     * espanol o ingles y sin tildes: «farmacia» da las farmacias aunque no tengan
     * nombre, y «hospital calixto» el hospital de ese nombre. Los que empiezan por
     * lo escrito van primero; luego, los mas cercanos al centro.
     *
     * Las teselas leidas se guardan, asi que solo la primera busqueda en una zona
     * tarda (decenas de ms por tesela); las siguientes, al teclear, son inmediatas.
     * Bloquea mientras lee: pensada para llamarla al teclear, no en un bucle grande.
     *
     * \param radiusMeters  radio de busqueda, acotado a 1-15 km.
     * \return vacio con menos de dos letras, sin capa vectorial o sin coincidencias.
     */
    QVector<PointOfInterest> searchPointsOfInterest(const QString &text, int limit = 12,
                                                    double radiusMeters = 6000.0) const;
    //! Centra el mapa en \a poi con zoom 17 (o el maximo de la capa activa).
    void goToPointOfInterest(const PointOfInterest &poi);

    // --- Busqueda de calles (MBTiles vectorial) ----------------------------
    //! ¿Hay alguna capa vectorial donde buscar calles? (como \c canSearchPointsOfInterest)
    bool canSearchStreets() const;
    /*!
     * \brief Calles cuyo nombre casa con \a text, cerca del centro del mapa.
     *
     * Lee la capa `transportation_name` de las teselas vectoriales (z14 o la mas alta
     * del MBTiles) que rodean el centro, del overlay hibrido y de la base. Cada palabra
     * de \a text (sin tildes ni mayusculas) tiene que estar en el nombre o en la
     * referencia; «calle», «avenida», «carretera»... son opcionales, asi que «calle
     * obispo» encuentra «Obispo». Los tramos del mismo nombre que se tocan forman UNA
     * calle (una avenida que las teselas cortan sale entera); dos «Calle 5» de barrios
     * distintos son dos. Primero las que empiezan por lo escrito, luego las que lo
     * contienen; dentro de cada grupo, las mas cercanas al centro.
     *
     * Como \c searchPointsOfInterest: la primera busqueda en una zona lee las teselas
     * y las siguientes salen de una cache; bloquea mientras lee.
     *
     * \param radiusMeters  radio de busqueda alrededor del centro, acotado a 1-15 km;
     *                      cuenta la distancia de la calle mas cercana al centro.
     * \return vacio con menos de dos letras, sin capa vectorial o sin coincidencias.
     */
    QVector<Street> searchStreets(const QString &text, int limit = 10,
                                  double radiusMeters = 6000.0) const;
    //! Encuadra la calle entera en el mapa (o la centra con zoom 17 si es muy corta).
    void goToStreet(const Street &street);
    //! Tope de teselas que lee \c importPointsOfInterest (unos 24.000 km2 a latitud
    //! de Cuba: una provincia grande entra, el pais entero no).
    static constexpr int kMaxPoiImportTiles = 5000;
    /*!
     * \brief Convierte en entidades (puntos) los POI de una zona: «todos los
     *        hospitales de la provincia».
     *
     * Lee la capa `poi` de las teselas vectoriales (overlay hibrido y base) que cubren
     * \a area (un poligono; un rectangulo son sus cuatro esquinas), se queda con los
     * que estan dentro y casan con \a text (misma regla que \c searchPointsOfInterest;
     * vacio = todos) y los anade a la capa \a layerId, que se crea si no existe. Cada
     * entidad lleva el nombre (o el tipo si no tiene), `type` = clase del MBTiles
     * ("hospital"), color por tema y los atributos `clase`, `subclase` y `tipo` (en
     * espanol). Con ellas se puede filtrar, vigilar, guardar o exportar
     * (\c exportVectorFile) como con cualquier otra entidad.
     *
     * Los que ya estan en la capa (mismo tipo, nombre y sitio) no se duplican: se puede
     * repetir o ampliar sin ensuciarla. Bloquea mientras lee; \a progress (opcional)
     * recibe (hechas, total) por cada fila de teselas y, si devuelve false, corta.
     *
     * \param maxFeatures  tope de entidades nuevas (el resto se cuenta en \c found y
     *                     se marca \c truncated).
     */
    PoiImportResult importPointsOfInterest(const QVector<QGeoCoordinate> &area, const QString &text,
                                           const QString &layerId,
                                           const std::function<bool(int, int)> &progress = nullptr,
                                           int maxFeatures = 5000);

    // --- Rutas sin conexion (MBTiles vectorial) -----------------------------
    //! Tope de teselas que lee \c findRoute para armar la red vial (unos 14.000 km2 a
    //! latitud de Cuba): una ruta de un centenar de km entra, de punta a punta del pais no.
    static constexpr int kMaxRouteTiles = 3000;     // = routeplanner::kMaxTiles
    /*!
     * \brief La ruta mas rapida en coche de \a from a \a to por la red vial del
     *        MBTiles vectorial (capa `transportation`), sin conexion.
     *
     * Lee las teselas z14 (o la mas alta del MBTiles) del rectangulo que une los dos
     * puntos con un margen, las cose en una red (una via que las teselas parten vuelve
     * a ser una) y busca el camino de menor tiempo con A*: tiempo por la velocidad media
     * de cada tipo de via (autopista 90, principal 60, calle 30 km/h...). Respeta el
     * sentido unico y las vias cerradas al coche (`access` = no/private). Si no hay camino,
     * repite una vez con mas margen (un camino que rodea una bahia queda fuera del primero).
     *
     * Limites: las teselas de OpenMapTiles no traen giros prohibidos ni limites de velocidad
     * reales, asi que el tiempo es una estimacion. Los puntos se enganchan a la via mas
     * cercana (hasta 500 m). Bloquea mientras lee: \a progress (opcional) recibe (filas
     * leidas, filas totales) y, si devuelve false, corta con un error.
     *
     * \return la ruta; \c RouteResult::error dice por que si no la hay (sin capa vectorial,
     *         puntos lejos de toda via, demasiado largo, sin camino...).
     */
    RouteResult findRoute(const QGeoCoordinate &from, const QGeoCoordinate &to,
                          const std::function<bool(int, int)> &progress = nullptr) const;

    /*!
     * \brief Contorno de los destinos a los que \c findRoute se atreve a ir desde \a from
     *        (hasta \c kMaxRouteTiles teselas): \a bearings puntos, uno por rumbo desde el norte
     *        en sentido horario. Vacio sin mapa vectorial. Es el rectangulo de lectura, no un
     *        circulo, y no promete que haya camino: solo que no saldra «ruta demasiado larga».
     */
    QVector<QGeoCoordinate> routeReach(const QGeoCoordinate &from, int bearings = 72) const;

    //! Perfil de elevacion del terreno a lo largo de una ruta (polilinea): la
    //! cota en cada lugar, muestreada cada \c params.stepMeters (30 m por
    //! defecto), con distancia total y desniveles. Perfil vacio si no hay origen
    //! de elevacion o la ruta tiene menos de dos puntos validos.
    ElevationProfile elevationProfile(
        const QVector<QGeoCoordinate> &path,
        const ElevationProfileParams &params = ElevationProfileParams()) const;

    //! Visibilidad directa entre \a a y \a b con altura de antena en cada extremo
    //! (metros sobre el terreno). Corrige la curvatura+refraccion de la Tierra
    //! (radio efectivo 4/3 por defecto; ver \c LineOfSightParams). Indica si hay
    //! vision, la holgura minima y el punto critico. Resultado invalido
    //! (isValid()==false) si no hay origen de elevacion o falta la cota de un
    //! extremo.
    LineOfSightResult lineOfSight(
        const QGeoCoordinate &a, const QGeoCoordinate &b,
        double antennaA = 0.0, double antennaB = 0.0,
        const LineOfSightParams &params = LineOfSightParams()) const;

    //! Viewshed 360 grados desde \a origin: por azimut, el angulo de cierre del
    //! terreno (horizonte y picos) y hasta donde se ve un objetivo a
    //! \c ViewshedParams::targetHeight (zona de visibilidad). Corrige la
    //! curvatura 4/3 (configurable). Resultado invalido (isValid()==false) si no
    //! hay origen de elevacion o falta la cota del origen.
    //! \a progress (opcional) se invoca tras cada azimut con (rayos hechos,
    //! total); si devuelve false se cancela (resultado invalido). Para barras de
    //! progreso cancelables en alcances largos.
    Viewshed viewshed(
        const QGeoCoordinate &origin,
        const ViewshedParams &params = ViewshedParams(),
        const ViewshedProgress &progress = ViewshedProgress()) const;

    // --- Herramientas ----------------------------------------------------
    MapTool activeTool() const;
    void setActiveTool(MapTool tool);

    //! Capa donde van las entidades que se creen con el raton.
    void setActiveFeatureLayer(const QString &id);
    QString activeFeatureLayer() const;

    //! Estilo y tipo de dominio de las entidades que se creen a partir de ahora.
    void setDraftStyle(const FeatureStyle &style);
    void setDraftType(const QString &type);

    //! Tope de vertices del trazado punto a punto (−1 = sin límite). Al llegar al
    //! tope se ignoran los clics; el límite queda en la entidad (atributo
    //! \c max_vertices) para que la edicion posterior también lo respete. Para un
    //! «area objetivo» de ≤10 puntos: setDraftMaxVertices(10).
    void setDraftMaxVertices(int n);

    //! true mientras hay una geometria a medio trazar.
    bool isDrawing() const;
    //! Cierra el trazado en curso. Devuelve el identificador, o -1.
    qint64 finishDrawing();
    //! Descarta el trazado en curso.
    bool cancelDrawing();

    // --- Escala grafica y cuadricula de coordenadas -----------------------
    /*!
     * \brief Escala grafica en la esquina inferior izquierda (oculta por defecto).
     *
     * Barra de longitud redonda (1-2-5 x 10^n) medida en el CENTRO de la vista:
     * en Mercator la escala cambia con la latitud, y el centro es donde se mira.
     */
    void setScaleBarVisible(bool on);
    bool isScaleBarVisible() const;
    //! Metros/kilometros (por defecto) o millas nauticas.
    void setScaleBarUnits(ScaleUnits units);
    ScaleUnits scaleBarUnits() const;

    // --- Anillos de distancia y marcaciones ------------------------------
    /*!
     * \brief Pone anillos de distancia (VRM) alrededor de un punto o de un
     *        objetivo (al que siguen al moverse). Ver \ref RangeRings.
     *
     * Rotulados en las unidades de la escala (\ref setScaleBarUnits). Si el
     * objetivo deja de existir, los anillos no se dibujan (siguen guardados).
     * \return su id (comun con las marcaciones), o -1 sin vista.
     */
    qint64 addRangeRings(const RangeRings &rings);
    bool updateRangeRings(qint64 id, const RangeRings &rings);
    /*!
     * \brief Pone una linea de marcacion (EBL) entre puntos u objetivos, o desde
     *        uno con un rumbo y una longitud. Ver \ref BearingLine.
     *
     * Muestra el rumbo verdadero y la distancia ("045° · 5.2 NM"), que se
     * actualizan solos si los extremos son objetivos que se mueven.
     * \return su id, o -1 si no tiene longitud (el mismo objetivo o el mismo
     * punto en los dos extremos) o no hay vista. Si mas tarde dos objetivos
     * coinciden, la linea simplemente no se dibuja mientras tanto.
     */
    qint64 addBearingLine(const BearingLine &line);
    bool updateBearingLine(qint64 id, const BearingLine &line);
    //! Quita unos anillos o una marcacion. false si el id no existe.
    bool removeRangeMark(qint64 id);
    void clearRangeMarks();
    //! Ids de anillos y marcaciones, ordenados.
    QVector<qint64> rangeMarks() const;
    //! Los anillos con ese id (vacio si no existen o es una marcacion).
    std::optional<RangeRings> rangeRings(qint64 id) const;
    //! La marcacion con ese id (vacio si no existe o son anillos).
    std::optional<BearingLine> bearingLine(qint64 id) const;
    /*!
     * \brief Separacion (m) con la que se dibujan ahora unos anillos.
     *
     * La fija o, si son automaticos (\c spacingMeters = 0), la que toca al zoom
     * actual: cambia al acercar o alejar. 0 si no existen o no se pueden
     * resolver.
     */
    double rangeRingsSpacing(qint64 id) const;
    //! Rumbo verdadero (grados) y distancia (m) actuales de una marcacion.
    //! false si no existe o algun extremo no se puede resolver ahora.
    bool bearingLineMeasure(qint64 id, double *bearingDeg, double *distanceMeters) const;

    /*!
     * \brief Que lineas marcan su primer y su ultimo punto.
     *
     * Inicio con un circulo verde y fin con un cuadrado rojo. La linea
     * SELECCIONADA lleva ademas los rotulos "inicio" y "fin" con su hora, si
     * la tiene (atributos \c time_start / \c time_end, que pone la lectura de
     * GPX). Por defecto \ref RouteEndpoints::Routes: siempre las rutas y
     * tracks leidos de GPX, y cualquier linea al seleccionarla.
     */
    void setRouteEndpoints(RouteEndpoints mode);
    RouteEndpoints routeEndpoints() const;
    //! Resolucion del mapa en el centro de la vista, en metros por pixel
    //! (0 si aun no hay vista). Es el dato con el que se dibuja la escala.
    double metersPerPixel() const;

    /*!
     * \brief Cuadricula de meridianos y paralelos con su rotulo (oculta por defecto).
     *
     * La separacion se elige sola segun el zoom, en pasos de carta (grados,
     * 30', 10', 1', 30"...), y cada linea se rotula en el borde con esa
     * precision (23°30'N). Va encima de las entidades y debajo de los objetivos.
     */
    void setGraticuleVisible(bool on);
    bool isGraticuleVisible() const;
    //! Color de lineas y rotulos (p. ej. claro sobre la capa satelital).
    void setGraticuleColor(const QColor &color);
    QColor graticuleColor() const;
    /*!
     * \brief Caja de los rotulos que NO son de una entidad: anillos y marcaciones,
     *        cuadricula y alertas de proximidad.
     *
     * Fondo, borde y halo, ver \ref LabelBoxStyle. Por defecto (colores invalidos)
     * cada capa conserva su caja de siempre. Los rotulos de las entidades se
     * configuran en su estilo: FeatureStyle::labelBackground, labelBorderColor y
     * labelHaloColor. La caja que usa el raton para agarrar un rotulo no cambia.
     */
    void setLabelBoxStyle(const LabelBoxStyle &style);
    LabelBoxStyle labelBoxStyle() const;
    //! Cuadricula geografica (por defecto) o UTM: lineas de este/norte
    //! constantes de cada zona visible, cada 100 km .. 100 m segun el zoom,
    //! con los limites de zona marcados. Las conversiones, en Coordinates.h.
    void setGraticuleMode(GraticuleMode mode);
    GraticuleMode graticuleMode() const;

    // --- Diagnostico -----------------------------------------------------
    //! Porcentaje de la pantalla resuelto con teselas propias (no ancestros).
    double exactCoverage() const;
    void setDebugGridVisible(bool visible);

    /*!
     * \brief Mancha de COBERTURA: que zonas de un zoom OBJETIVO hay ya en la BD.
     *
     * Dibuja una capa traslucida FIJA (visible aunque se mire a un zoom menor)
     * que agrega la cobertura del zoom objetivo a una rejilla gruesa y la colorea
     * por completitud (ambar = a medias, verde = llena). A diferencia de la
     * rejilla de depuracion, no depende del zoom actual de la vista.
     */
    void setCoverageVisible(bool on);
    bool isCoverageVisible() const;
    //! Zoom cuya cobertura se muestra. Recomputa si la mancha esta visible.
    void setCoverageZoom(int targetZoom);
    int coverageZoom() const;
    //! Vuelve a consultar la BD y redibuja la mancha (p.ej. tras una descarga).
    void refreshCoverage();

    /*!
     * \brief Relieve sombreado (hillshade) calculado EN VIVO del DEM local.
     *
     * Capa que sombrea el terreno segun un sol virtual (sin conexion: solo usa el
     * origen de elevacion). Se recalcula sola al desplazar/hacer zoom (con un
     * pequeno retardo). \c setHillshadeColored activa un tintado por altura
     * (hipsometrico) en vez del gris translucido. Sin origen de elevacion la capa
     * queda vacia.
     */
    void setHillshadeVisible(bool on);
    bool isHillshadeVisible() const;
    //! Sol: azimut (0=N, 90=E) y altura sobre el horizonte, en grados.
    void setHillshadeSun(double azimuthDeg, double altitudeDeg);
    //! Intensidad del sombreado en [0,1] (gris) u opacidad del tintado (color).
    void setHillshadeOpacity(double opacity);
    //! Exageracion vertical del relieve (1 = real; 2–3 resalta terreno suave).
    void setHillshadeExaggeration(double zFactor);
    //! true = tintado por altura (hipsometrico); false = gris sobre la base.
    void setHillshadeColored(bool on);
    //! Recalcula el relieve para la vista actual (lo hace solo al mover la vista).
    void refreshHillshade();

    /*!
     * \brief Geografico -> coordenadas de los ejes del QCustomPlot interno.
     *
     * IMPRESCINDIBLE para cualquier overlay dibujado con coordenadas de eje
     * (QCPCurve, QCPItemEllipse, QCPItemLine...). El eje X va en grados de
     * longitud, pero el Y NO va en grados de latitud: va en "grados de
     * Mercator", porque el eje de QCustomPlot es lineal y la proyeccion no lo
     * es. Pasarle la latitud directamente deforma el mapa: a 23 grados el
     * desfase es de 0.64 y a 60 de 15.5.
     *
     *     QCPItemEllipse *punto = new QCPItemEllipse(plot);
     *     const QPointF c = mapa->toAxisCoords(coordenada);
     *     punto->topLeft->setCoords(c.x() - r, c.y() + r);
     *     punto->bottomRight->setCoords(c.x() + r, c.y() - r);
     */
    QPointF toAxisCoords(const QGeoCoordinate &position) const;
    QGeoCoordinate fromAxisCoords(const QPointF &axisPoint) const;

    /*!
     * \brief QCustomPlot interno, para dibujar capas propias.
     *
     * Devuelve QWidget* a proposito: quien lo necesite hara el cast y
     * asumira la dependencia en SU codigo, sin imponersela a los demas.
     */
    QWidget *customPlot() const;

signals:
    //! La informacion de un objetivo cambio de estado de antiguedad (Fresh/Old/Lost).
    //! Salta al pasar un umbral y al volver a recibir una posicion nueva.
    void targetAgeStateChanged(qint64 id, libmapa::TargetAgeState state);
    void baseLayerChanged(const QString &id);
    //! Se puso, quito, mostro u oculto el overlay vectorial, o cambio uno de sus grupos.
    void vectorOverlayChanged();
    void featureAdded(qint64 id);
    void featureUpdated(qint64 id);
    void featureRemoved(qint64 id);
    void featureSelected(qint64 id);      //!< -1 al deseleccionar
    //! Clic sobre un objetivo movil sin herramienta activa (ya queda resaltado).
    void targetClicked(qint64 id, const QGeoCoordinate &position);
    //! Clic (sin herramienta) sobre un GRUPO de objetivos (\ref setTargetClustering):
    //! los ids que reune. Lo habitual es ampliar para separarlos.
    void targetClusterClicked(const QVector<qint64> &ids, const QGeoCoordinate &position);
    //! Un objetivo movil ha entrado en una zona vigilada (ver \ref watchZone).
    void targetEnteredZone(qint64 targetId, qint64 zoneFeatureId);
    //! Un objetivo movil ha salido de una zona vigilada (ver \ref watchZone).
    void targetLeftZone(qint64 targetId, qint64 zoneFeatureId);
    //! Una entidad PUNTO ha entrado en una zona vigilada (al crearla, moverla,
    //! arrastrarla o deshacer).
    void featureEnteredZone(qint64 featureId, qint64 zoneFeatureId);
    //! Una entidad PUNTO ha salido de una zona vigilada.
    void featureLeftZone(qint64 featureId, qint64 zoneFeatureId);
    //! Dos objetivos van a pasar (o ya estan) a menos de la distancia de alerta
    //! (\ref setProximityAlert). \a targetA < \a targetB. \a tcpaSeconds
    //! negativo: ya estan dentro y se alejan.
    void proximityAlertRaised(qint64 targetA, qint64 targetB, double cpaMeters,
                              double tcpaSeconds);
    //! El par deja de estar en alerta de proximidad.
    void proximityAlertCleared(qint64 targetA, qint64 targetB);
    void featureLayersChanged();
    //! Emitida al crear una entidad con el raton.
    void featureCreated(qint64 id);
    //! Arrastre (herramienta Navegar) de una entidad marcada \c draggable: al
    //! empezar, en cada movimiento (coordenada bajo el cursor) y al soltar. Para
    //! marcadores que el operador reposiciona (p. ej. los puntos A/B).
    void featureDragStarted(qint64 id);
    void featureDragMovedTo(qint64 id, const QGeoCoordinate &position);
    //! El operador soltó el rotulo de un objetivo tras arrastrarlo: \a offsetPx es
    //! su desplazamiento final (ya aplicado y marcado como propio). No se emite si
    //! se cancela soltando fuera del mapa ni si no llego a moverse.
    void targetLabelMoved(qint64 id, const QPointF &offsetPx);
    //! Cambio el objetivo resaltado: \a id, o -1 al deseleccionar. Se emite una
    //! vez por cambio, lo provoque la app (\ref setSelectedTarget,
    //! \ref clearSelectedTarget) o el usuario (clic, Esc, clic en vacio).
    void targetSelectionChanged(qint64 id);
    //! Cambio el formulario agarrado (\ref setTargetLabelSelected): \a id, o -1.
    void targetLabelSelectionChanged(qint64 id);
    //! Se pulso el FORMULARIO de un objetivo con el boton de arrastre: queda
    //! agarrado (solo el formulario; el icono no se resalta).
    void targetLabelClicked(qint64 id);
    void featureDragFinished(qint64 id);
    void drawingCancelled();
    void zoomChanged(int zoom);
    void centerChanged(const QGeoCoordinate &center);
    void mouseMoved(const QGeoCoordinate &position);
    //! Clic (pulsar y soltar SIN arrastrar) en un punto del mapa. Tras un arrastre
    //! del mapa no se emite.
    void clicked(const QGeoCoordinate &position, Qt::MouseButton button);
    /*!
     * \brief Clic derecho sobre el mapa (no mientras se dibuja, que lo cierra).
     *
     * \a hit dice que hay debajo (\ref hitTest) y \a globalPos es donde abrir
     * el menu (QMenu::exec). La libreria no muestra menu propio: la app pone
     * las acciones que tengan sentido para un objetivo, una entidad, etc.
     */
    void contextMenuRequested(const libmapa::MapHit &hit, const QPoint &globalPos);
    /*!
     * \brief Clic izquierdo SIN arrastrar sobre un objetivo, una entidad o una
     *        marca (anillos, marcacion) con la herramienta Navegar.
     *
     * Antes de emitirse el elemento ya esta seleccionado. La app suele mostrar
     * una tarjeta con sus datos y acciones rapidas (frente al menu completo del
     * clic derecho). \a hit dice que hay debajo y \a globalPos donde abrirla.
     * Pulsar y arrastrar mueve el mapa y no emite esto.
     */
    void elementClicked(const libmapa::MapHit &hit, const QPoint &globalPos);
    //! La captura de un punto (\ref MapTool::PickPoint) se cancelo con Esc o con el
    //! clic derecho; la herramienta ya ha vuelto a Navegar.
    void pickCancelled();
    //! Una accion del raton o del teclado se rechazo (capa bloqueada, vertices
    //! minimos...); \a reason lo explica para mostrarlo al usuario.
    void interactionBlocked(const QString &reason);
    void measurementFinished(const libmapa::Measurement &measurement);
    void areaSelected(const QGeoCoordinate &northWest,
                      const QGeoCoordinate &southEast);
    //! Poligono cerrado con la herramienta SelectPolygon.
    void polygonSelected(const QVector<QGeoCoordinate> &polygon);
    /*!
     * \brief Poligono cerrado con la herramienta MeasureArea, con su superficie
     *        y su perimetro.
     *
     * Mientras se marca, el mapa ya rotula la medida en vivo junto al cursor; al
     * cerrar, el contorno se queda con su medida en el centro hasta cambiar de
     * herramienta o \ref clearAreaSelection. Un clic mas empieza otra medida.
     */
    void areaMeasured(const libmapa::AreaMeasurement &measurement);
    void pointPicked(const QGeoCoordinate &position);
    void errorOccurred(const QString &message);

protected:
    void resizeEvent(QResizeEvent *event) override;   //!< Firma correcta (F-18)

private:
    class Impl;
    std::unique_ptr<Impl> d;
};

} // namespace libmapa

#endif // LIBMAPA_MAPWIDGET_H_
