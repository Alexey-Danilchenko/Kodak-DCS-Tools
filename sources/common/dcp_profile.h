// DCP file handling for the Kodak utilities. No Adobe SDK is required.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DCP_PROFILE_H
#define DCP_PROFILE_H

#include "dcp_color.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace dcp
{

// Standalone RGB DNG camera profile (TIFF extended profile, magic 0x4352).
// Matrices are row-major. Color matrices map XYZ to camera RGB; forward
// matrices map white-balanced camera RGB to D50 XYZ.
class Profile
{
  public:
    std::string name;
    std::string cameraModel;
    std::string copyright;
    std::uint32_t embedPolicy = 0;
    Matrix3 colorMatrix1;
    std::optional<Matrix3> colorMatrix2;
    std::optional<Matrix3> forwardMatrix1;
    std::optional<Matrix3> forwardMatrix2;
    std::uint16_t illuminant1 = 21;
    std::uint16_t illuminant2 = 0;
    // Empty omits ProfileToneCurve; {{0,0},{1,1}} requests a linear curve.
    std::vector<Point> toneCurve;

    // Both byte orders are accepted. Malformed profiles throw runtime_error.
    static Profile read(const std::string &path);
    // Writes little-endian DCP. Colour matrices are normalized to D50 and
    // rounded to four decimals, matching the former tools' SDK setters.
    void write(const std::string &path) const;
    ColorSpec colorSpec() const;

  private:
    struct Tag
    {
        std::uint16_t id;
        std::uint16_t type;
        std::uint32_t count;
        std::vector<std::uint8_t> data; // canonical little-endian TIFF data
    };
    // Keep non-matrix tags (including LUTs) when reading and re-saving.
    std::vector<Tag> extraTags_;
    void validate() const;
};

} // namespace dcp
#endif
