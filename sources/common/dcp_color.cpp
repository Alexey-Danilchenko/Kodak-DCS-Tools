// SPDX-License-Identifier: GPL-3.0-or-later
#include "dcp_color.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace dcp
{
namespace
{

constexpr Point d50{0.3457, 0.3585};
constexpr double tintScale = -3000.0;

struct Isotherm
{
    double mired, u, v, slope;
};
// Robertson isotherm data: Wyszecki & Stiles, Color Science, 2nd ed., p.228.
// The 325-mired u value deliberately follows the historical 0.24702 table
// used by these tools so existing temperature/tint results stay compatible.
constexpr Isotherm isotherms[] = {
    {0, .18006, .26352, -.24341},   {10, .18066, .26589, -.25479},  {20, .18133, .26846, -.26876},
    {30, .18208, .27119, -.28539},  {40, .18293, .27407, -.30470},  {50, .18388, .27709, -.32675},
    {60, .18494, .28021, -.35156},  {70, .18611, .28342, -.37915},  {80, .18740, .28668, -.40955},
    {90, .18880, .28997, -.44278},  {100, .19032, .29326, -.47888}, {125, .19462, .30141, -.58204},
    {150, .19962, .30921, -.70471}, {175, .20525, .31647, -.84901}, {200, .21142, .32312, -1.0182},
    {225, .21807, .32909, -1.2168}, {250, .22511, .33439, -1.4512}, {275, .23247, .33904, -1.7298},
    {300, .24010, .34308, -2.0637}, {325, .24702, .34655, -2.4681}, {350, .25591, .34951, -2.9641},
    {375, .26400, .35200, -3.5814}, {400, .27218, .35407, -4.3633}, {425, .28039, .35577, -5.3762},
    {450, .28863, .35714, -6.7262}, {475, .29685, .35823, -8.5955}, {500, .30505, .35907, -11.324},
    {525, .31320, .35968, -15.628}, {550, .32129, .36011, -23.325}, {575, .32931, .36038, -40.770},
    {600, .33724, .36051, -116.45}};

Point direction(double slope)
{
    const double length = std::hypot(1.0, slope);
    return {1.0 / length, slope / length};
}

Point interpolateDirection(const Isotherm &a, const Isotherm &b, double weight)
{
    const Point da = direction(a.slope), db = direction(b.slope);
    const double x = weight * da.x + (1.0 - weight) * db.x;
    const double y = weight * da.y + (1.0 - weight) * db.y;
    const double length = std::hypot(x, y);
    return {x / length, y / length};
}

void checkPoint(Point point)
{
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || point.x <= 0.0 || point.y <= 0.0 ||
        point.x + point.y >= 1.0)
        throw std::runtime_error("Invalid white-point chromaticity");
}

} // namespace

double Vector3::MaxEntry() const
{
    return *std::max_element(values_.begin(), values_.end());
}

void Vector3::Scale(double factor)
{
    for (double &value : values_)
        value *= factor;
}

Matrix3 Vector3::AsDiagonal() const
{
    return Matrix3(values_[0], 0, 0, 0, values_[1], 0, 0, 0, values_[2]);
}

void Matrix3::Scale(double factor)
{
    for (auto &row : values_)
        for (double &value : row)
            value *= factor;
}

Matrix3 operator*(const Matrix3 &left, const Matrix3 &right)
{
    Matrix3 result;
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t col = 0; col < 3; ++col)
            for (std::size_t k = 0; k < 3; ++k)
                result[row][col] += left[row][k] * right[k][col];
    return result;
}

Vector3 operator*(const Matrix3 &matrix, const Vector3 &vector)
{
    Vector3 result;
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t col = 0; col < 3; ++col)
            result[row] += matrix[row][col] * vector[col];
    return result;
}

Matrix3 operator*(double factor, Matrix3 matrix)
{
    matrix.Scale(factor);
    return matrix;
}

Matrix3 operator+(Matrix3 left, const Matrix3 &right)
{
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t col = 0; col < 3; ++col)
            left[row][col] += right[row][col];
    return left;
}

Matrix3 inverse(const Matrix3 &matrix)
{
    double scale = 0.0;
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t col = 0; col < 3; ++col)
        {
            if (!std::isfinite(matrix[row][col]))
                throw std::runtime_error("Non-finite profile matrix");
            scale = std::max(scale, std::abs(matrix[row][col]));
        }
    if (scale == 0.0)
        throw std::runtime_error("Singular profile matrix");

    double augmented[3][6]{};
    for (std::size_t row = 0; row < 3; ++row)
    {
        for (std::size_t col = 0; col < 3; ++col)
            augmented[row][col] = matrix[row][col] / scale;
        augmented[row][row + 3] = 1.0;
    }
    for (std::size_t col = 0; col < 3; ++col)
    {
        std::size_t pivot = col;
        for (std::size_t row = col + 1; row < 3; ++row)
            if (std::abs(augmented[row][col]) > std::abs(augmented[pivot][col]))
                pivot = row;
        if (std::abs(augmented[pivot][col]) < 1e-12)
            throw std::runtime_error("Singular profile matrix");
        if (pivot != col)
            for (std::size_t k = 0; k < 6; ++k)
                std::swap(augmented[col][k], augmented[pivot][k]);
        const double divisor = augmented[col][col];
        for (double &value : augmented[col])
            value /= divisor;
        for (std::size_t row = 0; row < 3; ++row)
        {
            if (row == col)
                continue;
            const double factor = augmented[row][col];
            for (std::size_t k = 0; k < 6; ++k)
                augmented[row][k] -= factor * augmented[col][k];
        }
    }
    Matrix3 result;
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t col = 0; col < 3; ++col)
        {
            result[row][col] = augmented[row][col + 3] / scale;
            if (!std::isfinite(result[row][col]))
                throw std::runtime_error("Profile matrix inverse is out of range");
        }
    return result;
}

Vector3 xyToXYZ(Point point)
{
    checkPoint(point);
    return {point.x / point.y, 1.0, (1.0 - point.x - point.y) / point.y};
}

Point xyzToXY(const Vector3 &xyz)
{
    const double sum = xyz[0] + xyz[1] + xyz[2];
    if (!std::isfinite(sum) || sum <= 0.0)
        throw std::runtime_error("Invalid white-point XYZ values");
    const Point point{xyz[0] / sum, xyz[1] / sum};
    checkPoint(point);
    return point;
}

Temperature::Temperature(double kelvin, double tint) : kelvin_(kelvin), tint_(tint)
{
    if (!std::isfinite(kelvin) || kelvin <= 0.0 || !std::isfinite(tint))
        throw std::runtime_error("Temperature must be positive and temperature/tint must be finite");
}

Temperature::Temperature(Point point) : kelvin_(0.0), tint_(0.0)
{
    checkPoint(point);
    const double divisor = 1.5 - point.x + 6.0 * point.y;
    const Point uv{2.0 * point.x / divisor, 3.0 * point.y / divisor};
    double previousDistance = 0.0;
    for (std::size_t upper = 1; upper < std::size(isotherms); ++upper)
    {
        const Isotherm &b = isotherms[upper];
        const Point axis = direction(b.slope);
        const double distance = (uv.y - b.v) * axis.x - (uv.x - b.u) * axis.y;
        if (distance > 0.0 && upper + 1 < std::size(isotherms))
        {
            previousDistance = distance;
            continue;
        }
        const Isotherm &a = isotherms[upper - 1];
        const double below = std::max(-distance, 0.0);
        const double weight = upper == 1 ? 0.0 : below / (previousDistance + below);
        const double reciprocal = weight * a.mired + (1.0 - weight) * b.mired;
        kelvin_ = 1e6 / reciprocal;
        const Point tangent = interpolateDirection(a, b, weight);
        const Point origin{weight * a.u + (1.0 - weight) * b.u, weight * a.v + (1.0 - weight) * b.v};
        tint_ = tintScale * ((uv.x - origin.x) * tangent.x + (uv.y - origin.y) * tangent.y);
        return;
    }
}

Point Temperature::xy() const
{
    const double reciprocal = 1e6 / kelvin_;
    std::size_t upper = 1;
    while (upper + 1 < std::size(isotherms) && reciprocal >= isotherms[upper].mired)
        ++upper;
    const Isotherm &a = isotherms[upper - 1];
    const Isotherm &b = isotherms[upper];
    const double weight = (b.mired - reciprocal) / (b.mired - a.mired);
    const Point tangent = interpolateDirection(a, b, weight);
    const double offset = tint_ / tintScale;
    const double u = weight * a.u + (1.0 - weight) * b.u + offset * tangent.x;
    const double v = weight * a.v + (1.0 - weight) * b.v + offset * tangent.y;
    const double divisor = u - 4.0 * v + 2.0;
    const Point result{1.5 * u / divisor, v / divisor};
    checkPoint(result);
    return result;
}

double illuminantTemperature(std::uint16_t illuminant)
{
    switch (illuminant)
    {
    case 3:
    case 17:
        return 2850.0;
    case 24:
        return 3200.0;
    case 23:
        return 5000.0;
    case 1:
    case 4:
    case 9:
    case 18:
    case 20:
        return 5500.0;
    case 10:
    case 19:
    case 21:
        return 6500.0;
    case 11:
    case 22:
        return 7500.0;
    case 12:
        return 6400.0;
    case 13:
        return 5050.0;
    case 2:
    case 14:
        return 4150.0;
    case 15:
        return 3525.0;
    case 16:
        return 2925.0;
    default:
        return 0.0;
    }
}

ColorSpec::ColorSpec(const Matrix3 &matrix1, std::uint16_t illuminant1, const std::optional<Matrix3> &matrix2,
                     std::uint16_t illuminant2)
    : first_(matrix1), second_(matrix2.value_or(matrix1)), temperature1_(illuminantTemperature(illuminant1)),
      temperature2_(illuminantTemperature(illuminant2))
{
    inverse(first_);
    if (!matrix2 || temperature1_ == 0.0 || temperature2_ == 0.0 || temperature1_ == temperature2_)
    {
        second_ = first_;
        temperature1_ = temperature2_ = 5000.0;
    }
    else
    {
        inverse(second_);
        if (temperature1_ > temperature2_)
        {
            std::swap(temperature1_, temperature2_);
            std::swap(first_, second_);
        }
    }
}

Matrix3 ColorSpec::ColorMatrix(Point white) const
{
    const double temperature = Temperature(white).TemperatureValue();
    if (temperature <= temperature1_)
        return first_;
    if (temperature >= temperature2_)
        return second_;
    const double weight = (1.0 / temperature - 1.0 / temperature2_) / (1.0 / temperature1_ - 1.0 / temperature2_);
    return weight * first_ + (1.0 - weight) * second_;
}

Vector3 ColorSpec::XYToNeutral(Point white) const
{
    const Vector3 neutral = ColorMatrix(white) * xyToXYZ(white);
    for (std::size_t channel = 0; channel < 3; ++channel)
        if (!std::isfinite(neutral[channel]) || neutral[channel] <= 0.0)
            throw std::runtime_error("Profile produces non-positive camera white levels");
    return neutral;
}

Point ColorSpec::NeutralToXY(const Vector3 &neutral) const
{
    for (std::size_t channel = 0; channel < 3; ++channel)
        if (!std::isfinite(neutral[channel]) || neutral[channel] <= 0.0)
            throw std::runtime_error("Camera white levels must be finite and positive");
    Point estimate = d50;
    for (unsigned pass = 0; pass < 30; ++pass)
    {
        const Point next = xyzToXY(inverse(ColorMatrix(estimate)) * neutral);
        if (std::abs(next.x - estimate.x) + std::abs(next.y - estimate.y) < 1e-7)
            return next;
        if (pass == 29)
            return {(next.x + estimate.x) * 0.5, (next.y + estimate.y) * 0.5};
        estimate = next;
    }
    return estimate;
}

Matrix3 adaptationMatrix(const Vector3 &from, const Vector3 &to)
{
    const Matrix3 bradford(.8951, .2664, -.1614, -.7502, 1.7135, .0367, .0389, -.0685, 1.0296);
    const Vector3 source = bradford * from;
    const Vector3 target = bradford * to;
    Vector3 gains;
    for (std::size_t channel = 0; channel < 3; ++channel)
    {
        if (!std::isfinite(source[channel]) || !std::isfinite(target[channel]))
            throw std::runtime_error("Non-finite adaptation white point");
        gains[channel] =
            std::clamp(source[channel] > 0.0 ? std::max(target[channel], 0.0) / source[channel] : 10.0, 0.1, 10.0);
    }
    return inverse(bradford) * gains.AsDiagonal() * bradford;
}

} // namespace dcp
