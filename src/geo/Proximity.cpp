#include "libmapa/Proximity.h"

#include <QtMath>

#include <cmath>
#include <limits>

namespace libmapa {

namespace {

// Radio medio terrestre (el de QGeoCoordinate::distanceTo), para que la
// distancia actual que da el CPA cuadre con la del resto de la libreria.
constexpr double kRadioTierra = 6371007.2;

// Componentes este/norte (m/s) de una velocidad con rumbo en grados.
void componentes(double velocidad, double rumbo, double &este, double &norte)
{
    este = velocidad * std::sin(qDegreesToRadians(rumbo));
    norte = velocidad * std::cos(qDegreesToRadians(rumbo));
}

} // namespace

// Plano tangente en la latitud media: B relativo a A en metros (este, norte) y
// velocidad relativa. El tiempo del CPA minimiza |r + v t|: t = -(r.v)/|v|^2.
// Las posiciones en el CPA se calculan sobre la esfera con el rumbo de cada uno.
// La version con velocidad vertical (de la que esta es el caso 2D) suma la altura como
// tercera coordenada cuando los dos la tienen.
CpaResult computeCpa(const QGeoCoordinate &a, double speedA, double courseA,
                     const QGeoCoordinate &b, double speedB, double courseB)
{
    return computeCpa(a, speedA, courseA, std::numeric_limits<double>::quiet_NaN(), b, speedB,
                      courseB, std::numeric_limits<double>::quiet_NaN());
}

// CPA en 2D o en 3D segun haya altura y velocidad vertical de los dos (ver Proximity.h).
CpaResult computeCpa(const QGeoCoordinate &a, double speedA, double courseA, double verticalSpeedA,
                     const QGeoCoordinate &b, double speedB, double courseB, double verticalSpeedB)
{
    CpaResult r;
    if (!a.isValid() || !b.isValid() || !std::isfinite(speedA) || !std::isfinite(speedB)
        || !std::isfinite(courseA) || !std::isfinite(courseB))
        return r;

    // Tres dimensiones solo si los dos traen altura y velocidad vertical.
    const bool tresD = std::isfinite(a.altitude()) && std::isfinite(b.altitude())
                       && std::isfinite(verticalSpeedA) && std::isfinite(verticalSpeedB);

    double dLon = b.longitude() - a.longitude();
    if (dLon > 180.0)
        dLon -= 360.0;
    else if (dLon < -180.0)
        dLon += 360.0;
    const double latMedia = qDegreesToRadians((a.latitude() + b.latitude()) / 2.0);
    const double rx = kRadioTierra * std::cos(latMedia) * qDegreesToRadians(dLon);
    const double ry = kRadioTierra * qDegreesToRadians(b.latitude() - a.latitude());
    const double rz = tresD ? b.altitude() - a.altitude() : 0.0;

    double vax, vay, vbx, vby;
    componentes(speedA, courseA, vax, vay);
    componentes(speedB, courseB, vbx, vby);
    const double vx = vbx - vax, vy = vby - vay;
    const double vz = tresD ? verticalSpeedB - verticalSpeedA : 0.0;
    const double v2 = vx * vx + vy * vy + vz * vz;

    // Con velocidad relativa practicamente nula (< 1 mm/s) la distancia no
    // cambia: el CPA es "ahora".
    const double t = v2 < 1e-6 ? 0.0 : -(rx * vx + ry * vy + rz * vz) / v2;
    const double cx = rx + vx * t, cy = ry + vy * t, cz = rz + vz * t;

    r.valid = true;
    r.threeD = tresD;
    r.timeSeconds = t;
    r.horizontalMeters = std::hypot(cx, cy);
    r.verticalMeters = tresD ? std::abs(cz) : std::numeric_limits<double>::quiet_NaN();
    r.distanceMeters = tresD ? std::sqrt(cx * cx + cy * cy + cz * cz) : r.horizontalMeters;
    const double ahoraHorizontal = a.distanceTo(b);
    r.currentDistanceMeters = tresD ? std::hypot(ahoraHorizontal, rz) : ahoraHorizontal;
    // Rumbo y distancia recorrida hasta el CPA (hacia atras si ya paso); con altura, tambien
    // la que habra ganado o perdido cada uno en ese tiempo.
    const auto avanzar = [t, tresD](const QGeoCoordinate &p, double v, double rumbo, double vz) {
        const double d = v * t;
        const double arriba = tresD ? vz * t : 0.0;
        return d >= 0.0 ? p.atDistanceAndAzimuth(d, rumbo, arriba)
                        : p.atDistanceAndAzimuth(-d, rumbo + 180.0, arriba);
    };
    r.positionA = avanzar(a, speedA, courseA, verticalSpeedA);
    r.positionB = avanzar(b, speedB, courseB, verticalSpeedB);
    return r;
}

} // namespace libmapa
