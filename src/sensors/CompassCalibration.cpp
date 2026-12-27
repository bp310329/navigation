#include "sensors/CompassCalibration.h"

#include <QSettings>
#include <QVariantList>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace {
constexpr double RadiansToDegrees = 180.0 / 3.14159265358979323846;

// Readings taken while the device was not being accelerated (|a| close to 1 g);
// only they show the direction of gravity
constexpr double QuietAccelerationTolerance = 0.06;
constexpr int MinimumSamples = 200;
// A good fit holds the angle between gravity and the field to a few degrees
constexpr double MaximumInclinationSpread = 10.0;

double dot(const Vector3 &a, const Vector3 &b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

double norm(const Vector3 &a) {
    return std::sqrt(dot(a, a));
}

// Solves A x = b for a small dense system (Gaussian elimination with partial pivoting)
template <int N>
std::optional<std::array<double, N>> solve(std::array<std::array<double, N>, N> a,
                                           std::array<double, N> b) {
    for (int col = 0; col < N; ++col) {
        int pivot = col;
        for (int row = col + 1; row < N; ++row) {
            if (std::abs(a[row][col]) > std::abs(a[pivot][col]))
                pivot = row;
        }
        if (std::abs(a[pivot][col]) < 1e-12)
            return std::nullopt;
        std::swap(a[col], a[pivot]);
        std::swap(b[col], b[pivot]);
        for (int row = col + 1; row < N; ++row) {
            const double factor = a[row][col] / a[col][col];
            for (int k = col; k < N; ++k)
                a[row][k] -= factor * a[col][k];
            b[row] -= factor * b[col];
        }
    }
    std::array<double, N> x {};
    for (int row = N - 1; row >= 0; --row) {
        double sum = b[row];
        for (int k = row + 1; k < N; ++k)
            sum -= a[row][k] * x[k];
        x[row] = sum / a[row][row];
    }
    return x;
}

using Matrix3 = std::array<std::array<double, 3>, 3>;

// Eigenvalues and eigenvectors (columns of `vectors`) of a symmetric 3x3 matrix (Jacobi)
void eigenSymmetric(Matrix3 a, Vector3 &values, Matrix3 &vectors) {
    vectors = { { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    for (int sweep = 0; sweep < 50; ++sweep) {
        const double off = a[0][1] * a[0][1] + a[0][2] * a[0][2] + a[1][2] * a[1][2];
        if (off < 1e-24)
            break;
        for (int p = 0; p < 2; ++p) {
            for (int q = p + 1; q < 3; ++q) {
                if (std::abs(a[p][q]) < 1e-30)
                    continue;
                const double theta = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
                const double t = (theta >= 0 ? 1.0 : -1.0)
                               / (std::abs(theta) + std::sqrt(theta * theta + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0);
                const double s = t * c;
                for (int k = 0; k < 3; ++k) {
                    const double akp = a[k][p];
                    const double akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for (int k = 0; k < 3; ++k) {
                    const double apk = a[p][k];
                    const double aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for (int k = 0; k < 3; ++k) {
                    const double vkp = vectors[k][p];
                    const double vkq = vectors[k][q];
                    vectors[k][p] = c * vkp - s * vkq;
                    vectors[k][q] = s * vkp + c * vkq;
                }
            }
        }
    }
    values = { a[0][0], a[1][1], a[2][2] };
}

std::optional<CompassCalibration> fail(QString *error, const QString &message) {
    if (error)
        *error = message;
    return std::nullopt;
}
}

Vector3 CompassCalibration::apply(const Vector3 &raw) const {
    const Vector3 centered { raw[0] - offset[0], raw[1] - offset[1], raw[2] - offset[2] };
    Vector3 corrected {};
    for (int row = 0; row < 3; ++row) {
        corrected[row] = softIron[row * 3] * centered[0] + softIron[row * 3 + 1] * centered[1]
                       + softIron[row * 3 + 2] * centered[2];
    }
    return { sign[0] * corrected[axis[0]], sign[1] * corrected[axis[1]],
             sign[2] * corrected[axis[2]] };
}

std::optional<CompassCalibration> CompassCalibration::fit(const QList<CompassSample> &samples,
                                                          QString *error) {
    if (samples.size() < MinimumSamples)
        return fail(error, QStringLiteral("not enough readings"));

    // Ellipsoid through the field readings:
    //   a x² + b y² + c z² + 2f yz + 2g xz + 2h xy + 2p x + 2q y + 2r z = 1
    std::array<std::array<double, 9>, 9> normal {};
    std::array<double, 9> rhs {};
    for (const CompassSample &sample : samples) {
        const double x = sample.field[0], y = sample.field[1], z = sample.field[2];
        const std::array<double, 9> row { x * x, y * y, z * z, 2 * y * z, 2 * x * z,
                                          2 * x * y, 2 * x, 2 * y, 2 * z };
        for (int i = 0; i < 9; ++i) {
            for (int j = 0; j < 9; ++j)
                normal[i][j] += row[i] * row[j];
            rhs[i] += row[i];
        }
    }
    const std::optional<std::array<double, 9>> v = solve<9>(normal, rhs);
    if (!v)
        return fail(error, QStringLiteral("turn the device in more directions"));

    const Matrix3 q { { { (*v)[0], (*v)[5], (*v)[4] },
                        { (*v)[5], (*v)[1], (*v)[3] },
                        { (*v)[4], (*v)[3], (*v)[2] } } };
    const std::array<std::array<double, 3>, 3> &qa = q;
    const std::optional<std::array<double, 3>> center =
        solve<3>(qa, { -(*v)[6], -(*v)[7], -(*v)[8] });
    if (!center)
        return fail(error, QStringLiteral("turn the device in more directions"));

    // Scale so the ellipsoid is (x-c)' (Q/T) (x-c) = 1, then W = sqrt(Q/T)
    // maps it onto the unit sphere
    double t = 1.0;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j)
            t += (*center)[i] * q[i][j] * (*center)[j];
    }
    Matrix3 scaled = q;
    for (auto &row : scaled) {
        for (double &value : row)
            value /= t;
    }
    Vector3 eigenvalues;
    Matrix3 eigenvectors;
    eigenSymmetric(scaled, eigenvalues, eigenvectors);
    if (*std::min_element(eigenvalues.begin(), eigenvalues.end()) <= 0.0)
        return fail(error, QStringLiteral("turn the device in more directions"));

    // Keep the field strength in gauss: scale the unit sphere to the mean radius
    const double radius = std::cbrt(1.0 / std::sqrt(eigenvalues[0] * eigenvalues[1] * eigenvalues[2]));
    CompassCalibration calibration;
    calibration.offset = *center;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            double value = 0.0;
            for (int k = 0; k < 3; ++k)
                value += eigenvectors[i][k] * std::sqrt(eigenvalues[k]) * eigenvectors[j][k];
            calibration.softIron[i * 3 + j] = value * radius;
        }
    }
    calibration.fieldStrength = radius;

    // Axis map: the angle between gravity and the field is the same in every
    // orientation only when both sensors are read in the same axes
    struct Quiet { Vector3 down; Vector3 field; };
    QList<Quiet> quiet;
    CompassCalibration identity = calibration;
    for (const CompassSample &sample : samples) {
        const double g = norm(sample.acceleration);
        if (std::abs(g - 1.0) > QuietAccelerationTolerance)
            continue;
        // The accelerometer measures the reaction to gravity, which points up
        quiet.append(Quiet { { -sample.acceleration[0] / g, -sample.acceleration[1] / g,
                         -sample.acceleration[2] / g },
                       identity.apply(sample.field) });
    }
    if (quiet.size() < MinimumSamples / 2)
        return fail(error, QStringLiteral("turn the device more slowly"));

    double bestSpread = std::numeric_limits<double>::max();
    std::array<int, 3> permutation { 0, 1, 2 };
    do {
        for (int signs = 0; signs < 8; ++signs) {
            const std::array<int, 3> sign { (signs & 1) ? -1 : 1, (signs & 2) ? -1 : 1,
                                            (signs & 4) ? -1 : 1 };
            double sum = 0.0, sumSquares = 0.0;
            for (const Quiet &q : quiet) {
                const Vector3 f { sign[0] * q.field[permutation[0]],
                                  sign[1] * q.field[permutation[1]],
                                  sign[2] * q.field[permutation[2]] };
                const double angle = std::asin(std::clamp(dot(f, q.down) / norm(f), -1.0, 1.0))
                                   * RadiansToDegrees;
                sum += angle;
                sumSquares += angle * angle;
            }
            const double mean = sum / quiet.size();
            const double spread = std::sqrt(std::max(0.0, sumSquares / quiet.size() - mean * mean));
            // In the northern hemisphere the field points down (positive inclination)
            if (mean > 0.0 && spread < bestSpread) {
                bestSpread = spread;
                calibration.axis = permutation;
                calibration.sign = sign;
                calibration.inclination = mean;
            }
        }
    } while (std::next_permutation(permutation.begin(), permutation.end()));

    calibration.inclinationSpread = bestSpread;
    if (bestSpread > MaximumInclinationSpread)
        return fail(error, QStringLiteral("the readings do not fit; keep away from metal and try again"));
    return calibration;
}

void CompassCalibration::save(QSettings &settings) const {
    settings.beginGroup(QStringLiteral("compass"));
    settings.setValue("offset", QVariantList { offset[0], offset[1], offset[2] });
    QVariantList matrix;
    for (double value : softIron)
        matrix.append(value);
    settings.setValue("softIron", matrix);
    settings.setValue("axis", QVariantList { axis[0], axis[1], axis[2] });
    settings.setValue("sign", QVariantList { sign[0], sign[1], sign[2] });
    settings.setValue("fieldStrength", fieldStrength);
    settings.setValue("inclination", inclination);
    settings.setValue("inclinationSpread", inclinationSpread);
    settings.endGroup();
}

std::optional<CompassCalibration> CompassCalibration::load(QSettings &settings) {
    settings.beginGroup(QStringLiteral("compass"));
    const QVariantList offset = settings.value("offset").toList();
    const QVariantList matrix = settings.value("softIron").toList();
    const QVariantList axis = settings.value("axis").toList();
    const QVariantList sign = settings.value("sign").toList();
    CompassCalibration calibration;
    calibration.fieldStrength = settings.value("fieldStrength").toDouble();
    calibration.inclination = settings.value("inclination").toDouble();
    calibration.inclinationSpread = settings.value("inclinationSpread").toDouble();
    settings.endGroup();

    if (offset.size() != 3 || matrix.size() != 9 || axis.size() != 3 || sign.size() != 3)
        return std::nullopt;
    for (int i = 0; i < 3; ++i) {
        calibration.offset[i] = offset[i].toDouble();
        calibration.axis[i] = std::clamp(axis[i].toInt(), 0, 2);
        calibration.sign[i] = sign[i].toInt() < 0 ? -1 : 1;
    }
    for (int i = 0; i < 9; ++i)
        calibration.softIron[i] = matrix[i].toDouble();
    return calibration;
}
