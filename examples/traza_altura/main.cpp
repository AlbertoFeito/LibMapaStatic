// traza_altura - la traza de un objetivo con COLOR POR ALTURA (MapTarget::trailAltitudeScale).
//
// Tres objetivos se mueven solos sobre el mapa:
//   - un AVION que da vueltas subiendo y bajando entre unos 100 y 8900 m;
//   - un DRON que hace circulos cortos entre 5 y 145 m;
//   - un BARCO sin altura (QGeoCoordinate sin altitud): con escala o sin ella, su traza es de un
//     solo color, porque un tramo sin altura cae al color unico del objetivo.
// Un panel a la derecha:
//   - ESCALA: ninguna (la traza de siempre), una de aviacion (5 bandas), una de dron (3 bandas,
//     0-150 m) o una que no cubre ninguna altura (todo cae al color unico). Bandas y colores son
//     DATO de este ejemplo: la libreria no trae ninguno, y van en METROS.
//   - LEYENDA de la escala elegida, con su color.
//   - TRAZA POR PUNTOS y MINUTOS, solo en el avion (MapTarget::trailStyle, trailMinuteMarks): un punto
//     por posicion y, sobre la traza, el minuto de cada instante («34», «35»... y «13:00» al cambiar
//     de hora). El reloj simulado corre deprisa (2 s por paso) para que pasen minutos.
//   - CAMBIO DE PANTALLA: hace la foto de targets() y targetHistory(), lo borra todo y lo vuelve a
//     cargar con setTargets(): la traza sale rehecha desde el historial y conserva sus colores
//     (el historial guarda la altura).
//   - La altura actual de cada uno.
//
//   traza_altura [paquete de datos]   (por defecto: <exe>/datos)
//   traza_altura <paquete> --comprobar
//        -> sin ventana: comprueba lo anterior mirando los pixeles de la imagen.
//   traza_altura <paquete> --captura=imagen.png
//        -> abre la ventana, guarda una imagen y sale. Con --puntos, el avion por puntos y con minutos.

#include <libmapa/MapTarget.h>
#include <libmapa/MapWidget.h>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <QtMath>

#include <cmath>
#include <cstring>
#include <limits>

using namespace libmapa;

namespace {

const QGeoCoordinate kCentro(23.05, -82.35);   // La Habana y alrededores
const qint64 kAvion = 1, kDron = 2, kBarco = 3;
const double kRadioAvion = 9000.0;             // m: vuelta del avion
const double kRadioDron = 1500.0;              // m: circulo del dron
const int kPasoMs = 200;                       // cada cuanto avanza la simulacion
const int kSegundosPorPaso = 2;                // lo que corre la hora simulada en cada paso
const int kTrazaPuntos = 600;                  // largo de la traza dibujada

// Escalas que ofrece el combo. Colores opacos y muy distintos entre si para que se vean bien
// (y para que --comprobar los encuentre en la imagen); el alfa lo decide la app.
AltitudeColorScale escalaAviacion()
{
    AltitudeColorScale e;
    e.bands = { { 0.0, 1000.0, QColor(0, 200, 0) },        // verde: bajo
                { 1000.0, 3000.0, QColor(255, 220, 0) },   // amarillo
                { 3000.0, 6000.0, QColor(255, 120, 0) },   // naranja
                { 6000.0, 9000.0, QColor(220, 0, 0) },     // rojo
                { 9000.0, std::numeric_limits<double>::infinity(), QColor(160, 0, 200) } };
    return e;
}

AltitudeColorScale escalaDron()
{
    AltitudeColorScale e;
    e.bands = { { 0.0, 50.0, QColor(0, 120, 255) },        // azul
                { 50.0, 100.0, QColor(0, 220, 220) },      // cian
                { 100.0, 150.0, QColor(255, 0, 255) } };   // magenta
    return e;
}

AltitudeColorScale escalaFuera()
{
    AltitudeColorScale e;
    e.bands = { { 20000.0, 30000.0, QColor(0, 0, 0) } };   // nadie vuela tan alto
    return e;
}

// Escala por su indice en el combo (0 = ninguna).
AltitudeColorScale escalaPorIndice(int i)
{
    switch (i) {
    case 1: return escalaAviacion();
    case 2: return escalaDron();
    case 3: return escalaFuera();
    default: return {};
    }
}

// Texto de una banda para la leyenda: "1000 - 3000 m" o "desde 9000 m".
QString textoBanda(const AltitudeColorBand &b)
{
    if (std::isinf(b.maxMeters))
        return QStringLiteral("desde %1 m").arg(b.minMeters);
    return QStringLiteral("%1 - %2 m").arg(b.minMeters).arg(b.maxMeters);
}

// Deja que el mapa repinte (la capa de objetivos agrupa repintados cada ~33 ms).
void esperaRepintado(MapWidget *mapa)
{
    QElapsedTimer reloj;
    reloj.start();
    while (reloj.elapsed() < 150)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    mapa->grab();
}

} // namespace

// Ventana con el mapa y el panel. Todo esta en el constructor y en unas pocas funciones
// pequenas para leerlo de arriba abajo.
class Ventana : public QMainWindow
{
public:
    // Monta el mapa, los tres objetivos, el panel y el reloj de la simulacion.
    explicit Ventana(const QString &datos)
    {
        MapConfig cfg;
        cfg.dataDir = datos;
        cfg.autosaveFeatures = false;   // este ejemplo no crea entidades ni toca la base del paquete
        m_mapa = new MapWidget(cfg, this);
        if (!m_mapa->isReady()) {
            QMessageBox::critical(this, tr("Mapa"), m_mapa->lastError());
            return;
        }
        resize(1200, 780);
        m_mapa->setCenter(kCentro);
        m_mapa->setZoom(11);
        m_mapa->setTargetTrailLength(kTrazaPuntos);
        m_hora = QDateTime::currentDateTimeUtc();
        creaObjetivos();

        auto *panel = new QWidget(this);
        auto *lp = new QVBoxLayout(panel);
        auto *gEscala = new QGroupBox(tr("Escala de la traza"), panel);
        auto *le = new QVBoxLayout(gEscala);
        m_combo = new QComboBox(gEscala);
        m_combo->addItems({ tr("Ninguna (color unico, como siempre)"), tr("Aviacion: 5 bandas"),
                            tr("Dron: 3 bandas (0-150 m)"), tr("Fuera de rango (todo al color unico)") });
        le->addWidget(m_combo);
        m_leyenda = new QLabel(gEscala);
        m_leyenda->setTextFormat(Qt::RichText);
        le->addWidget(m_leyenda);
        lp->addWidget(gEscala);

        auto *gTraza = new QGroupBox(tr("Traza del avion"), panel);
        auto *lt = new QVBoxLayout(gTraza);
        auto *puntos = new QCheckBox(tr("Por puntos (uno por posicion)"), gTraza);
        auto *minutos = new QCheckBox(tr("Escribir los minutos"), gTraza);
        lt->addWidget(puntos);
        lt->addWidget(minutos);
        lp->addWidget(gTraza);
        connect(puntos, &QCheckBox::toggled, this, [this](bool on) {
            m_mapa->setTargetTrailStyle(kAvion, on ? TargetTrailStyle::Points : TargetTrailStyle::Line);
        });
        connect(minutos, &QCheckBox::toggled, this,
                [this](bool on) { m_mapa->setTargetTrailMinuteMarks(kAvion, on); });
        m_puntos = puntos;
        m_minutos = minutos;

        auto *gEstado = new QGroupBox(tr("Altura actual"), panel);
        auto *lf = new QFormLayout(gEstado);
        m_altAvion = new QLabel(gEstado);
        m_altDron = new QLabel(gEstado);
        lf->addRow(tr("Avion:"), m_altAvion);
        lf->addRow(tr("Dron:"), m_altDron);
        lf->addRow(tr("Barco:"), new QLabel(tr("sin altura"), gEstado));
        lp->addWidget(gEstado);

        auto *cambio = new QPushButton(tr("Cambio de pantalla (ida y vuelta)"), panel);
        cambio->setToolTip(tr("Foto de targets() y targetHistory(), borrar y setTargets(): la "
                              "traza se rehace desde el historial y conserva los colores."));
        lp->addWidget(cambio);
        auto *pausa = new QPushButton(tr("Pausa"), panel);
        pausa->setCheckable(true);
        lp->addWidget(pausa);
        auto *nota = new QLabel(tr("Cada tramo toma el color de la banda de su altura MEDIA. "
                                   "Sin altura o fuera de banda, el color del objetivo."), panel);
        nota->setWordWrap(true);
        lp->addWidget(nota);
        lp->addStretch();
        panel->setFixedWidth(300);

        auto *central = new QWidget(this);
        auto *lh = new QHBoxLayout(central);
        lh->setContentsMargins(0, 0, 0, 0);
        lh->addWidget(m_mapa, 1);
        lh->addWidget(panel);
        setCentralWidget(central);
        setWindowTitle(tr("traza_altura - color de la traza por altura"));

        connect(m_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this](int i) { aplicaEscala(i); });
        connect(cambio, &QPushButton::clicked, this, [this] { cambioDePantalla(); });
        m_timer = new QTimer(this);
        m_timer->setInterval(kPasoMs);
        connect(m_timer, &QTimer::timeout, this, [this] { avanza(1); });
        connect(pausa, &QPushButton::toggled, this,
                [this](bool p) { p ? m_timer->stop() : m_timer->start(); });
        aplicaEscala(0);
        m_timer->start();
    }

    MapWidget *mapa() const { return m_mapa; }

    // Marca o desmarca las dos casillas de la traza del avion.
    void puntosYMinutos(bool on)
    {
        m_puntos->setChecked(on);
        m_minutos->setChecked(on);
    }

    // Avanza la simulacion \a pasos pasos: cada uno mueve los tres objetivos y anota su altura.
    void avanza(int pasos)
    {
        for (int k = 0; k < pasos; ++k) {
            ++m_paso;
            m_hora = m_hora.addSecs(kSegundosPorPaso);
            const double a = m_paso * 0.01;   // radianes de vuelta
            // Avion: una vuelta grande; sube y baja dos veces por vuelta.
            QGeoCoordinate pa = kCentro.atDistanceAndAzimuth(kRadioAvion, qRadiansToDegrees(a));
            pa.setAltitude(4500.0 + 4400.0 * std::sin(2.0 * a));
            m_mapa->updateTarget(kAvion, pa, qRadiansToDegrees(a) + 90.0, m_hora);
            // Dron: circulos cortos al suroeste; sube y baja tres veces por vuelta.
            const QGeoCoordinate centroDron = kCentro.atDistanceAndAzimuth(5000.0, 225.0);
            QGeoCoordinate pd = centroDron.atDistanceAndAzimuth(kRadioDron, qRadiansToDegrees(3.0 * a));
            pd.setAltitude(75.0 + 70.0 * std::sin(9.0 * a));
            m_mapa->updateTarget(kDron, pd, qRadiansToDegrees(3.0 * a) + 90.0, m_hora);
            // Barco: en linea recta hacia el este, sin altura.
            const QGeoCoordinate pb = kCentro.atDistanceAndAzimuth(4000.0, 160.0)
                                          .atDistanceAndAzimuth(m_paso * 4.0, 80.0);
            m_mapa->updateTarget(kBarco, pb, 80.0, m_hora);
        }
        m_altAvion->setText(QStringLiteral("%1 m").arg(m_mapa->target(kAvion)->position.altitude(), 0, 'f', 0));
        m_altDron->setText(QStringLiteral("%1 m").arg(m_mapa->target(kDron)->position.altitude(), 0, 'f', 0));
    }

    // Pone la escala del combo a los TRES objetivos (al barco tambien: sin altura no le cambia nada).
    void aplicaEscala(int indice)
    {
        if (m_combo->currentIndex() != indice)
            m_combo->setCurrentIndex(indice);
        const AltitudeColorScale e = escalaPorIndice(indice);
        for (qint64 id : { kAvion, kDron, kBarco }) {
            if (e.isEmpty())
                m_mapa->clearTargetTrailAltitudeScale(id);
            else
                m_mapa->setTargetTrailAltitudeScale(id, e);
        }
        QString html;
        for (const AltitudeColorBand &b : e.bands)
            html += QStringLiteral("<span style='background:%1'>&nbsp;&nbsp;&nbsp;&nbsp;</span> %2<br>")
                        .arg(b.color.name(), textoBanda(b));
        m_leyenda->setText(html.isEmpty() ? tr("(sin escala)") : html);
    }

    // Cambio de pantalla de ida y vuelta, como lo haria la app: foto de lo que hay, borrar y
    // volver a cargar todo de una vez con su historial. La traza sale del historial.
    void cambioDePantalla()
    {
        QVector<TargetWithHistory> foto;
        for (const MapTarget &t : m_mapa->targets())
            foto.append({ t, m_mapa->targetHistory(t.id) });
        m_mapa->clearTargets();
        m_mapa->setTargets(foto);
    }

private:
    // Los tres objetivos en su posicion inicial, sin rotulo de formulario largo.
    void creaObjetivos()
    {
        MapTarget avion;
        avion.id = kAvion;
        avion.label = QStringLiteral("AVION");
        avion.kind = QStringLiteral("aeronave");
        avion.color = QColor(40, 40, 40);
        avion.position = kCentro.atDistanceAndAzimuth(kRadioAvion, 0.0);
        avion.position.setAltitude(4500.0);
        m_mapa->addTarget(avion, m_hora);

        MapTarget dron;
        dron.id = kDron;
        dron.label = QStringLiteral("DRON");
        dron.kind = QStringLiteral("dron");
        dron.color = QColor(90, 90, 90);
        dron.position = kCentro.atDistanceAndAzimuth(5000.0, 225.0).atDistanceAndAzimuth(kRadioDron, 0.0);
        dron.position.setAltitude(75.0);
        m_mapa->addTarget(dron, m_hora);

        MapTarget barco;
        barco.id = kBarco;
        barco.label = QStringLiteral("BARCO");
        barco.kind = QStringLiteral("buque");
        barco.color = QColor(13, 71, 161);
        barco.position = kCentro.atDistanceAndAzimuth(4000.0, 160.0);
        m_mapa->addTarget(barco, m_hora);
    }

    MapWidget *m_mapa = nullptr;
    QComboBox *m_combo = nullptr;
    QCheckBox *m_puntos = nullptr;
    QCheckBox *m_minutos = nullptr;
    QLabel *m_leyenda = nullptr;
    QLabel *m_altAvion = nullptr;
    QLabel *m_altDron = nullptr;
    QTimer *m_timer = nullptr;
    QDateTime m_hora;
    int m_paso = 0;
};

namespace {

// Cuantos pixeles de la imagen tienen exactamente uno de estos colores (sin alfa).
int cuentaColores(const QImage &img, const QVector<QColor> &colores)
{
    QSet<QRgb> buscados;
    for (const QColor &c : colores)
        buscados.insert(c.rgb() & 0xffffff);
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            n += buscados.contains(img.pixel(x, y) & 0xffffff);
    return n;
}

// Colores de las bandas de una escala.
QVector<QColor> coloresDe(const AltitudeColorScale &e)
{
    QVector<QColor> v;
    for (const AltitudeColorBand &b : e.bands)
        v.append(b.color);
    return v;
}

// Anota un fallo y devuelve false; se usa para encadenar las comprobaciones.
bool exige(bool condicion, const char *mensaje, int *fallos)
{
    if (!condicion) {
        QTextStream(stderr) << "FALLO: " << mensaje << "\n";
        ++*fallos;
    }
    return condicion;
}

// Sin ventana: cada escala se ve (o no) donde debe, mirando los pixeles de la imagen del mapa.
int comprobar(Ventana &v)
{
    int fallos = 0;
    MapWidget *m = v.mapa();
    m->resize(900, 700);
    v.avanza(700);                       // mas de una vuelta del avion: todas las alturas
    esperaRepintado(m);
    const QVector<QColor> aviacion = coloresDe(escalaAviacion());

    // Lo que no depende del zoom: la escala llega al objetivo, el historial guarda la altura y
    // sobrevive al cambio de pantalla, y el barco no tiene altura.
    v.aplicaEscala(1);
    exige(m->target(kAvion)->trailAltitudeScale.has_value(), "el avion deberia tener escala", &fallos);
    v.cambioDePantalla();
    exige(m->targets().size() == 3, "el cambio de pantalla deberia devolver los tres objetivos", &fallos);
    exige(m->target(kAvion)->trailAltitudeScale.has_value(),
          "la escala deberia sobrevivir al cambio de pantalla", &fallos);
    exige(std::isfinite(m->targetHistory(kAvion).last().position.altitude()),
          "el historial deberia guardar la altura", &fallos);
    exige(std::isnan(m->target(kBarco)->position.altitude()), "el barco no deberia tener altura", &fallos);
    v.aplicaEscala(0);
    exige(!m->target(kAvion)->trailAltitudeScale.has_value(), "sin escala no deberia quedar ninguna", &fallos);

    // Puntos y minutos: viajan en el MapTarget, asi que sobreviven al cambio de pantalla.
    v.puntosYMinutos(true);
    v.cambioDePantalla();
    exige(m->target(kAvion)->trailStyle == TargetTrailStyle::Points
              && m->target(kAvion)->trailMinuteMarks,
          "puntos y minutos deberian sobrevivir al cambio de pantalla", &fallos);
    v.puntosYMinutos(false);

    // Los pixeles, solo si el paquete deja acercarse lo bastante: con un paquete de pocos niveles
    // (el minimo de probar_instalacion llega a z2) la vuelta de 9 km es un punto y no hay traza que ver.
    int pixeles = -1, trasCambio = -1;
    if (m->zoom() >= 9) {
        esperaRepintado(m);
        const QImage sinEscala = m->grab().toImage();
        exige(cuentaColores(sinEscala, aviacion) < 20, "sin escala no deberia haber colores de banda", &fallos);

        v.aplicaEscala(1);
        esperaRepintado(m);
        const QImage conEscala = m->grab().toImage();
        pixeles = cuentaColores(conEscala, aviacion);
        exige(pixeles > 200, "con la escala de aviacion la traza deberia llevar sus colores", &fallos);
        // Cada banda que el avion recorre deberia aparecer (100-8900 m: las cuatro primeras).
        for (int b = 0; b < 4; ++b)
            exige(cuentaColores(conEscala, { aviacion.at(b) }) > 10,
                  "falta el color de una banda que el avion recorre", &fallos);

        // La traza rehecha desde el historial (cambio de pantalla) conserva sus colores.
        v.cambioDePantalla();
        esperaRepintado(m);
        trasCambio = cuentaColores(m->grab().toImage(), aviacion);
        exige(trasCambio > pixeles / 2, "tras el cambio de pantalla la traza perdio sus colores", &fallos);

        // Fuera de rango: todo cae al color unico.
        v.aplicaEscala(3);
        esperaRepintado(m);
        exige(cuentaColores(m->grab().toImage(), aviacion) < 20,
              "con una escala fuera de rango no deberia haber colores de banda", &fallos);
    } else {
        QTextStream(stdout) << "traza_altura --comprobar: el paquete solo llega a z" << m->zoom()
                            << "; sin comprobacion de pixeles\n";
    }

    QTextStream(stdout) << "traza_altura --comprobar: " << pixeles << " pixeles de banda, "
                        << trasCambio << " tras el cambio de pantalla; "
                        << (fallos == 0 ? "todo bien" : "con fallos") << "\n";
    return fallos == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("traza_altura"));

    QStringList posicionales;
    for (const QString &a : app.arguments().mid(1))
        if (!a.startsWith(QLatin1String("--")))
            posicionales << a;
    const QString datos = posicionales.isEmpty()
        ? QCoreApplication::applicationDirPath() + QStringLiteral("/datos")
        : posicionales.first();

    Ventana ventana(datos);
    if (!ventana.mapa()->isReady())
        return 1;
    if (app.arguments().contains(QStringLiteral("--comprobar")))
        return comprobar(ventana);
    ventana.show();

    // --captura=imagen.png: una vuelta de simulacion con la escala de aviacion, guarda y sale.
    for (const QString &a : app.arguments()) {
        if (a.startsWith(QLatin1String("--captura="))) {
            const QString destino = a.mid(int(strlen("--captura=")));
            ventana.avanza(700);
            ventana.aplicaEscala(1);
            ventana.puntosYMinutos(app.arguments().contains(QStringLiteral("--puntos")));
            QTimer::singleShot(2500, &app, [&ventana, &app, destino] {
                esperaRepintado(ventana.mapa());
                ventana.grab().save(destino);
                app.quit();
            });
            return app.exec();
        }
    }
    return app.exec();
}
