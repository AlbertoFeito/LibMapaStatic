#ifndef LIBMAPA_MAPTARGET_H_
#define LIBMAPA_MAPTARGET_H_

#include <QColor>
#include <QDateTime>
#include <QGeoCoordinate>
#include <QMetaType>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

#include <cmath>
#include <functional>
#include <limits>
#include <optional>

namespace libmapa {

/*!
 * \brief Un trozo de texto de una linea del formulario de un objetivo, con su color.
 *
 * Un \a color invalido se dibuja con el color por defecto del rotulo (negro).
 */
struct TargetLabelSegment
{
    QString text;
    QColor color;
};

//! Una linea del formulario: uno o varios segmentos seguidos (cada uno con su color).
struct TargetLabelLine
{
    QVector<TargetLabelSegment> segments;
};

/*!
 * \brief Donde se coloca la caja del rotulo de un objetivo respecto a su desplazamiento.
 *
 * \a Classic es la de siempre y el valor por defecto: la caja arranca a la derecha
 * del simbolo y el desplazamiento la mueve. \a Hanging cuelga la caja del punto
 * \a posicion + desplazamiento por la esquina MAS CERCANA al objetivo (la que
 * dice el azimut del desplazamiento): el rotulo queda entero del lado al que se
 * arrastro y la linea guia termina en esa esquina.
 */
enum class TargetLabelPlacement {
    Classic = 0,
    Hanging
};

/*!
 * \brief Aspecto comun de los rotulos de TODOS los objetivos (MapWidget::setTargetLabelFormat).
 *
 * Los valores por defecto reproducen el rotulo de siempre.
 */
struct TargetLabelFormat
{
    //! Como se coloca la caja respecto al desplazamiento.
    TargetLabelPlacement placement = TargetLabelPlacement::Classic;

    //! Fuente monoespaciada (las columnas quedan alineadas entre objetivos).
    bool monospace = false;

    //! Caracteres que se muestran como maximo por linea (el resto se corta);
    //! 0 = sin limite. Con un valor > 0 y fuente monoespaciada, el ancho de la
    //! caja es fijo: esa cantidad de columnas, haya el texto que haya.
    int maxChars = 0;

    //! Columnas reservadas para cada segmento de las lineas que tienen varios
    //! (p. ej. {8, 8}: dos segmentos de 8 caracteres). El texto de un segmento se
    //! corta a su ancho y el segmento siguiente empieza donde acaba la columna,
    //! aunque el primero este vacio. Vacio = cada segmento ocupa lo que mide.
    QVector<int> segmentChars;
};

/*!
 * \brief Una banda de altura con su color (ver \ref AltitudeColorScale).
 *
 * Cubre las alturas \a minMeters <= h < \a maxMeters, en METROS (la unidad de
 * \c QGeoCoordinate::altitude). Un extremo infinito deja la banda abierta por ese lado.
 */
struct AltitudeColorBand
{
    double minMeters = -std::numeric_limits<double>::infinity();
    double maxMeters = std::numeric_limits<double>::infinity();
    //! Color de la traza en esta banda, con su alfa (lo decide la app).
    QColor color;
};

/*!
 * \brief Escala de color por ALTURA para la traza de un objetivo (MapTarget::trailAltitudeScale).
 *
 * Es un DATO que pone la app: la libreria no trae bandas ni colores propios. Sirve para
 * cualquier objetivo con altura (aeronave, dron, globo...). Las bandas se prueban en orden y
 * gana la primera que contiene la altura; una altura que no cae en ninguna, o NaN (sin dato),
 * no tiene banda y su tramo se dibuja con el color unico del objetivo.
 */
struct AltitudeColorScale
{
    QVector<AltitudeColorBand> bands;

    //! Indice de la banda de una altura en metros; -1 si no cae en ninguna o es NaN.
    int bandFor(double altitudeMeters) const
    {
        if (std::isnan(altitudeMeters))
            return -1;
        for (int i = 0; i < bands.size(); ++i)
            if (altitudeMeters >= bands.at(i).minMeters && altitudeMeters < bands.at(i).maxMeters)
                return i;
        return -1;
    }

    //! Color de una altura en metros; invalido si no tiene banda.
    QColor colorFor(double altitudeMeters) const
    {
        const int b = bandFor(altitudeMeters);
        return b >= 0 ? bands.at(b).color : QColor();
    }

    bool isEmpty() const { return bands.isEmpty(); }
};

//! Como se dibuja la traza de un objetivo (\ref MapTarget::trailStyle).
enum class TargetTrailStyle {
    Line = 0,    //!< Linea solida (por defecto, como siempre).
    Points       //!< Un punto en cada posicion recibida, sin linea que los una.
};

/*!
 * \brief Estado de ANTIGUEDAD de un objetivo (la edad de su ultima posicion), segun el
 *        perfil de su tipo de medio (\ref TargetKindProfile).
 */
enum class TargetAgeState {
    Fresh = 0,   //!< Nuevo: la informacion es reciente.
    Old,         //!< Viejo: pasa del umbral \a staleAfterSeconds de su tipo.
    Lost         //!< Perdido: pasa del umbral \a lostAfterSeconds de su tipo.
};

/*!
 * \brief Lo que la APP decide de cada TIPO DE MEDIO (\ref MapTarget::kind): "buque", "aeronave"...
 *
 * La libreria pone el mecanismo y la app la politica: ninguna clase tiene valores por
 * defecto propios (un perfil sin definir equivale a este, con todo apagado), y la libreria no
 * conoce el significado de ninguna. Se fija con \ref MapWidget::setTargetKindProfile.
 */
struct TargetKindProfile
{
    /*!
     * \brief true = de este tipo es un MEDIO AEREO: el CPA usa la tercera coordenada (la altura).
     *
     * Con la altura (\c QGeoCoordinate::altitude, metros) y la velocidad vertical
     * (\ref MapWidget::setTargetVerticalSpeed, 0 si no se da: vuelo nivelado) de los dos objetivos
     * de un par, el CPA se calcula en tres dimensiones y la distancia de alerta es la del
     * espacio. Basta que UNO del par no lo use (un buque, un primario sin altura) o no tenga
     * altura valida (NaN) para que el par se mida en horizontal, como siempre: un 0 que no
     * es dato no debe falsear la distancia.
     */
    bool useAltitude = false;

    //! Segundos sin posicion nueva a partir de los cuales el objetivo es VIEJO. NaN = nunca.
    double staleAfterSeconds = std::numeric_limits<double>::quiet_NaN();

    //! Segundos sin posicion nueva a partir de los cuales el objetivo esta PERDIDO. NaN = nunca.
    double lostAfterSeconds = std::numeric_limits<double>::quiet_NaN();
};

/*!
 * \brief Un objetivo movil: posicion, rumbo y una etiqueta de texto.
 *
 * A diferencia de MapFeature (entidades estaticas que se editan a mano), un
 * MapTarget se actualiza en tiempo real desde una fuente externa. La libreria
 * lleva su traza (las ultimas posiciones) y lo dibuja en una capa propia, para
 * que actualizar cientos de objetivos no obligue a redibujar las zonas
 * estaticas.
 *
 * La identidad la pone la aplicacion: suele ser un identificador de pista, un
 * MMSI o similar. Si se deja en -1, MapWidget asigna uno.
 */
struct MapTarget
{
    qint64 id = -1;

    QGeoCoordinate position;
    double headingDeg = 0.0;   //!< 0 = norte, sentido horario. Orienta el simbolo.
    double speed = 0.0;        //!< Informativo; la libreria no lo interpreta.

    QString label;             //!< Texto que se dibuja junto al objetivo.

    //! Clase que la aplicacion asigna al objetivo ("buque", "aeronave", "uav"...).
    //! La libreria no la interpreta; sirve para que la app elija simbolo o filtre.
    QString kind;

    //! Datos libres del objetivo (p.ej. mmsi/imo para AIS, callsign/squawk para
    //! ADS-B, bateria/enlace para un UAV). La libreria los guarda y los devuelve
    //! tal cual, SIN interpretarlos: asi un mismo MapTarget vale para cualquier
    //! dominio sin que la libreria conozca su semantica.
    QVariantMap attributes;

    QColor color = QColor(0xff, 0x8f, 0x00);   //!< Simbolo (y traza, si no hay \a trailColor).
    /*!
     * \brief Color PROPIO de la traza y del recorrido de este objetivo.
     *
     * Sin fijar (por defecto), la traza usa \a color, como siempre. Fijado, el color del simbolo
     * y el de la traza son independientes. La escala por altura manda sobre los dos. Lo fija solo
     * \ref MapWidget::setTargetColor (para que cambiar el simbolo no cambie la traza) o la app
     * con \ref MapWidget::setTargetTrailColor.
     */
    std::optional<QColor> trailColor;
    bool labelVisible = true;
    bool trailVisible = true;

    /*!
     * \brief true = el rotulo de este objetivo se dibuja SIEMPRE (esta "fijado").
     *
     * Salta el declutter (una etiqueta por celda de ~40 px) y el presupuesto de rotulos
     * (\ref MapWidget::setTargetDetailBudget), como ya hacen el objetivo seleccionado y el formulario
     * agarrado; tambien el atenuado del filtro y el ocultar rotulos por tipo
     * (\ref MapWidget::setTargetLabelKindsHidden). NO manda sobre \a labelVisible = false ni sobre
     * \a visible = false. Por defecto false. Se cambia con \ref MapWidget::setTargetLabelPinned.
     */
    bool labelPinned = false;

    /*!
     * \brief false = el objetivo NO se ve ni se puede pinchar, pero sigue existiendo.
     *
     * Silencia visualmente un contacto sin perderlo (ocultar no es borrar): no se
     * dibuja (ni simbolo, ni traza, ni rotulo), no cuenta para la agrupacion, no sale en
     * \ref MapWidget::targetAt ni \ref MapWidget::hitTest, y lo que cuelga de el tampoco: sus
     * anillos y marcaciones, sus sectores y circulos con dueno (MapFeature::originTargetId, que
     * quedan SUSPENDIDOS: ni se ven, ni se pinchan, ni cuentan como zona, y reaparecen al
     * mostrarlo) y las lineas de alerta CPA de las que es extremo.
     * Sigue contando para las zonas vigiladas, las alertas de proximidad,
     * \ref MapWidget::targets, \ref MapWidget::targetHistory y la exportacion. Manda sobre
     * el filtro de objetivos y se SUMA a \ref MapWidget::setTargetsVisible (la capa entera).
     * Ocultar el objetivo resaltado le quita el resaltado. Se cambia con
     * \ref MapWidget::setTargetVisible; no se persiste. Como el resto del struct, un
     * \ref MapWidget::addTarget con un MapTarget nuevo lo repone al valor que traiga.
     */
    bool visible = true;

    /*!
     * \brief Longitud PROPIA de la traza dibujada de este objetivo.
     *
     * Sin fijar (por defecto), vale la global (\ref MapWidget::setTargetTrailLength).
     * Fijada: < 0 = toda, 0 = sin traza, N = las ultimas N posiciones; manda sobre la
     * global solo para MOSTRAR: el historial (\ref MapWidget::targetHistory) no cambia.
     * Al ampliarla se reconstruye desde el historial. Ver \ref MapWidget::setTargetTrailLengthFor.
     */
    std::optional<int> trailLength;

    /*!
     * \brief Escala de color por ALTURA de la traza de este objetivo.
     *
     * Sin fijar (por defecto), vale la global (\ref MapWidget::setDefaultTargetTrailAltitudeScale; al
     * principio, ninguna). VACIA = este objetivo va con un solo color (alfa 140) aunque haya
     * global. Fijada, cada tramo entre dos posiciones toma el color de la banda de su altura
     * MEDIA (\c QGeoCoordinate::altitude, metros), y los tramos seguidos de la misma banda salen en
     * una sola linea. Un tramo sin altura en alguno de sus extremos, o fuera de toda banda, cae al
     * color unico. Altura 0 es un valor medido (su banda es la que contenga el 0); NaN es "sin
     * dato" y no tiene banda. Ver \ref MapWidget::setTargetTrailAltitudeScale.
     */
    std::optional<AltitudeColorScale> trailAltitudeScale;

    /*!
     * \brief Traza en linea o por puntos (ver \ref MapWidget::setTargetTrailStyle).
     *
     * Un objetivo con \c Points o con \a trailMinuteMarks dibuja su traza aunque haya mas
     * objetivos a la vista que los del presupuesto (\ref MapWidget::setTargetDetailBudget): lo ha
     * marcado el operador.
     */
    TargetTrailStyle trailStyle = TargetTrailStyle::Line;

    //! true = la traza lleva escritos los minutos por los que paso el objetivo
    //! (ver \ref MapWidget::setTargetTrailMinuteMarks).
    bool trailMinuteMarks = false;

    /*!
     * \brief Color PROPIO del halo del rotulo (formulario) de este objetivo.
     *
     * Sin fijar (por defecto), el halo por defecto de los objetivos
     * (\ref MapWidget::setDefaultTargetLabelHaloColor; al principio, el blanco
     * semitransparente de siempre). Un color valido
     * lo sustituye; con alfa 0 no hay halo. Util cuando el color del texto es claro
     * (un objetivo blanco con halo blanco no se lee). El grosor (1 px) no cambia. Ver
     * \ref MapWidget::setTargetLabelHaloColor.
     */
    std::optional<QColor> labelHaloColor;

    //! Desplazamiento de la ETIQUETA respecto al objetivo, en PIXELES. Relativo
    //! al punto: al moverse el objetivo, la etiqueta lo sigue; arrastrar la
    //! etiqueta solo cambia esto. (0,0) = pegada al simbolo. Cuando no es nula
    //! se traza una LINEA GUIA del objetivo a la caja de texto.
    QPointF labelOffsetPx = QPointF(0.0, 0.0);

    //! true si el desplazamiento de ESTE objetivo es el suyo (lo fijo la app o el
    //! operador al arrastrarlo); false = vale el desplazamiento por defecto de
    //! MapWidget::setDefaultTargetLabelOffset. Por compatibilidad, un
    //! \a labelOffsetPx distinto de (0,0) cuenta como fijado aunque este a false.
    bool labelOffsetSet = false;

    //! Rotulo con colores por segmento. Vacio = se dibuja \a label (texto plano, de
    //! un solo color, una linea por '\n') como siempre. Si tiene lineas, manda
    //! sobre \a label; el alto del rotulo es el numero de lineas.
    QVector<TargetLabelLine> labelContent;

    bool isValid() const { return position.isValid(); }
};

/*!
 * \brief Un punto del historial de un objetivo: donde estaba y cuando.
 *
 * El primero del historial es el ORIGEN: donde se vio el objetivo por primera
 * vez en el sistema. La hora es la que dio la app al actualizar (p. ej. la del
 * mensaje AIS) o, si no dio ninguna, la del momento de la actualizacion (UTC).
 */
struct TargetTrackPoint
{
    QGeoCoordinate position;
    QDateTime time;

    bool isValid() const { return position.isValid(); }
};

/*!
 * \brief Un objetivo con su trayectoria ya recorrida, para la carga en lote
 *        (MapWidget::addTargets / MapWidget::setTargets).
 */
struct TargetWithHistory
{
    MapTarget target;
    //! Puntos con hora, en orden, del origen al mas reciente; vacio = sin historial propio.
    QVector<TargetTrackPoint> history;
};

/*!
 * \brief Que objetivos mostrar (MapWidget::setTargetFilter).
 *
 * Un objetivo PASA si cumple todos los criterios que se fijen (los que se
 * dejan sin poner no filtran). Los que no pasan se ocultan o, con \a dim, se
 * dibujan tenues. La libreria no interpreta el dominio: el \c kind y los
 * atributos los pone la app, y para lo que no cubren los criterios fijos esta
 * \a predicate.
 */
struct TargetFilter
{
    //! Clases admitidas (MapTarget::kind). Vacio = todas.
    QStringList kinds;
    //! Velocidad minima y maxima en m/s (NaN = sin limite). Es la que da la app
    //! con MapWidget::setTargetVelocity o, si no, la estimada por la traza.
    double minSpeed = std::numeric_limits<double>::quiet_NaN();
    double maxSpeed = std::numeric_limits<double>::quiet_NaN();
    //! Solo los que estan dentro de alguna zona vigilada (watchZone).
    bool onlyInWatchedZones = false;
    //! Criterio libre de la app (p. ej. sobre attributes). Vacio = no filtra.
    std::function<bool(const MapTarget &)> predicate;
    //! true: los que no pasan se ven tenues (sin rotulo ni traza); false: se
    //! ocultan y no se pueden pinchar.
    bool dim = false;

    //! ¿No filtra nada?
    bool isEmpty() const
    {
        return kinds.isEmpty() && std::isnan(minSpeed) && std::isnan(maxSpeed)
            && !onlyInWatchedZones && !predicate;
    }
};

/*!
 * \brief Agrupar objetivos cercanos en pantalla (MapWidget::setTargetClustering).
 *
 * Con miles de objetivos, al alejar el zoom los iconos se amontonan en una
 * mancha. Agrupados, cada monton se dibuja como un circulo con el NUMERO de
 * objetivos que reune. Se agrupa por celdas de \a cellPixels pixeles; una celda
 * con al menos \a minTargets forma grupo. El objetivo seleccionado y los
 * atenuados por el filtro no se agrupan nunca.
 */
struct TargetClustering
{
    bool enabled = false;
    int cellPixels = 64;            //!< Tamaño de la celda (16..512 px).
    int minTargets = 3;             //!< Minimo por grupo (2 o mas).
    //! Solo se agrupa hasta este zoom (incluido); por encima, todos sueltos.
    //! -1 = a cualquier zoom.
    int maxZoom = -1;
    QColor color = QColor(0x15, 0x65, 0xc0);
};

} // namespace libmapa

Q_DECLARE_METATYPE(libmapa::MapTarget)
Q_DECLARE_METATYPE(libmapa::TargetAgeState)
Q_DECLARE_METATYPE(libmapa::TargetKindProfile)

#endif // LIBMAPA_MAPTARGET_H_
