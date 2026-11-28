// Colour math used by the Kodak profile tools. No Adobe SDK is required.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DCP_COLOR_H
#define DCP_COLOR_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace dcp
{

class Matrix3;

class Vector3
{
  public:
    Vector3() = default;
    Vector3(double x, double y, double z) : values_{{x, y, z}}
    {
    }
    double &operator[](std::size_t i)
    {
        return values_[i];
    }
    double operator[](std::size_t i) const
    {
        return values_[i];
    }
    constexpr std::size_t Count() const
    {
        return 3;
    }
    double MaxEntry() const;
    void Scale(double factor);
    Matrix3 AsDiagonal() const;

  private:
    std::array<double, 3> values_{};
};

class Matrix3
{
  public:
    Matrix3() = default;
    Matrix3(double a, double b, double c, double d, double e, double f, double g, double h, double i)
        : values_{{{{a, b, c}}, {{d, e, f}}, {{g, h, i}}}}
    {
    }
    double *operator[](std::size_t row)
    {
        return values_[row].data();
    }
    const double *operator[](std::size_t row) const
    {
        return values_[row].data();
    }
    constexpr std::size_t Rows() const
    {
        return 3;
    }
    constexpr std::size_t Cols() const
    {
        return 3;
    }
    void Scale(double factor);

  private:
    std::array<std::array<double, 3>, 3> values_{};
};

Matrix3 operator*(const Matrix3 &left, const Matrix3 &right);
Vector3 operator*(const Matrix3 &matrix, const Vector3 &vector);
Matrix3 operator*(double factor, Matrix3 matrix);
Matrix3 operator+(Matrix3 left, const Matrix3 &right);
// Throws std::runtime_error for non-finite or singular matrices.
Matrix3 inverse(const Matrix3 &matrix);

struct Point
{
    double x;
    double y;
};
Vector3 xyToXYZ(Point point);
Point xyzToXY(const Vector3 &xyz);

// Robertson's CIE 1960 uv method. Tint is uv distance multiplied by -3000,
// matching the convention used by the original Kodak profile utilities.
class Temperature
{
  public:
    Temperature(double kelvin, double tint);
    explicit Temperature(Point point);
    double TemperatureValue() const
    {
        return kelvin_;
    }
    double TintValue() const
    {
        return tint_;
    }
    Point xy() const;

  private:
    double kelvin_;
    double tint_;
};

// EXIF LightSource / DNG CalibrationIlluminant code; unknown returns zero.
double illuminantTemperature(std::uint16_t illuminant);

// Only ColorMatrix tags participate in camera-neutral conversion. Forward
// matrices describe the subsequent rendering transform and are not used here.
class ColorSpec
{
  public:
    ColorSpec(const Matrix3 &matrix1, std::uint16_t illuminant1, const std::optional<Matrix3> &matrix2 = {},
              std::uint16_t illuminant2 = 0);
    Matrix3 ColorMatrix(Point white) const;
    Vector3 XYToNeutral(Point white) const;
    Point NeutralToXY(const Vector3 &neutral) const;

  private:
    Matrix3 first_;
    Matrix3 second_;
    double temperature1_;
    double temperature2_;
};

Matrix3 adaptationMatrix(const Vector3 &from, const Vector3 &to);

} // namespace dcp
#endif
