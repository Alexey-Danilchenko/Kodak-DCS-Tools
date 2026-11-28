// SPDX-License-Identifier: GPL-3.0-or-later
#include "dcp_profile.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>

namespace dcp
{
namespace
{
using Bytes = std::vector<std::uint8_t>;
constexpr std::uint16_t cameraModelTag = 50708, color1Tag = 50721, color2Tag = 50722, light1Tag = 50778,
                        light2Tag = 50779, nameTag = 50936, curveTag = 50940, policyTag = 50941, copyrightTag = 50942,
                        forward1Tag = 50964, forward2Tag = 50965;
// Standalone camera profiles are small. Bound allocations even for corrupt files.
constexpr std::size_t maxProfileSize = 256 * 1024 * 1024;
constexpr unsigned typeSizes[] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8, 4};

[[noreturn]] void bad(const std::string &message)
{
    throw std::runtime_error("DCP: " + message);
}
void range(const Bytes &bytes, std::size_t offset, std::size_t size)
{
    if (offset > bytes.size() || size > bytes.size() - offset)
        bad("truncated data or out-of-range offset");
}
std::uint32_t number(const Bytes &bytes, std::size_t offset, unsigned width, bool little = true)
{
    range(bytes, offset, width);
    std::uint32_t value = 0;
    for (unsigned i = 0; i < width; ++i)
        value |= std::uint32_t(bytes[offset + i]) << (8 * (little ? i : width - 1 - i));
    return value;
}
void append(Bytes &bytes, std::uint32_t value, unsigned width)
{
    for (unsigned i = 0; i < width; ++i)
        bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}
std::int32_t signedNumber(const Bytes &bytes, std::size_t offset)
{
    const std::uint32_t bits = number(bytes, offset, 4);
    std::int32_t value;
    std::memcpy(&value, &bits, sizeof value);
    return value;
}
double floatNumber(const Bytes &bytes, std::size_t offset)
{
    const std::uint32_t bits = number(bytes, offset, 4);
    float value;
    std::memcpy(&value, &bits, sizeof value);
    if (!std::isfinite(value))
        bad("non-finite tone curve value");
    return value;
}
void appendFloat(Bytes &bytes, double value)
{
    const float f = static_cast<float>(value);
    std::uint32_t bits;
    std::memcpy(&bits, &f, sizeof bits);
    append(bytes, bits, 4);
}
Bytes stringData(const std::string &text)
{
    if (text.find('\0') != std::string::npos)
        bad("embedded null in string");
    Bytes data(text.begin(), text.end());
    data.push_back(0);
    return data;
}
std::string readString(const Bytes &data)
{
    if (data.empty() || data.back() != 0)
        bad("unterminated string");
    return std::string(data.begin(), std::find(data.begin(), data.end(), 0));
}
void validateMatrix(const Matrix3 &matrix, bool requireInverse = true)
{
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 3; ++c)
            if (!std::isfinite(matrix[r][c]))
                bad("non-finite matrix value");
    // White balance inverts ColorMatrix, never ForwardMatrix. A forward
    // transform may deliberately have reduced rank (for example a monochrome
    // rendering of an RGB camera) and must still be readable and writable.
    if (requireInverse)
        (void)inverse(matrix);
}
Matrix3 readMatrix(const Bytes &data)
{
    Matrix3 matrix;
    for (unsigned i = 0; i < 9; ++i)
    {
        const auto denominator = signedNumber(data, i * 8 + 4);
        if (denominator == 0)
            bad("zero matrix rational denominator");
        matrix[i / 3][i % 3] = double(signedNumber(data, i * 8)) / denominator;
    }
    return matrix;
}
Bytes matrixData(Matrix3 matrix, bool normalize)
{
    // Match the old SDK's ColorMatrix setter: normalize only appreciably
    // non-unit matrices, then quantize to signed rationals in steps of 1e-4.
    if (normalize)
    {
        const double scale = (matrix * xyToXYZ({0.3457, 0.3585})).MaxEntry();
        if (!(scale > 0) || !std::isfinite(scale))
            bad("invalid color matrix white");
        if (scale < 0.99 || scale > 1.01)
            matrix.Scale(1.0 / scale);
    }
    Bytes data;
    for (unsigned r = 0; r < 3; ++r)
    {
        for (unsigned c = 0; c < 3; ++c)
        {
            const double scaled = std::round(matrix[r][c] * 10000.0);
            if (!std::isfinite(scaled) || scaled < std::numeric_limits<std::int32_t>::min() ||
                scaled > std::numeric_limits<std::int32_t>::max())
                bad("matrix value exceeds SRATIONAL range");
            append(data, static_cast<std::uint32_t>(static_cast<std::int32_t>(scaled)), 4);
            append(data, 10000, 4);
        }
    }
    validateMatrix(readMatrix(data), normalize); // colour quantization must retain invertibility
    return data;
}
} // namespace

void Profile::validate() const
{
    validateMatrix(colorMatrix1);
    if (colorMatrix2)
        validateMatrix(*colorMatrix2);
    if (forwardMatrix1)
        validateMatrix(*forwardMatrix1, false);
    if (forwardMatrix2)
        validateMatrix(*forwardMatrix2, false);
    if (!colorMatrix2 && (illuminant2 || forwardMatrix2))
        bad("second illuminant requires ColorMatrix2");
    if (colorMatrix2 && (!illuminant1 || !illuminant2 || illuminant1 == illuminant2))
        bad("dual-illuminant profile needs two distinct calibration illuminants");
    if (embedPolicy > 3)
        bad("invalid embed policy");
    if (!toneCurve.empty())
    {
        if (toneCurve.size() < 2 || toneCurve.front().x != 0 || toneCurve.front().y != 0 || toneCurve.back().x != 1 ||
            toneCurve.back().y != 1)
            bad("tone curve must run from (0,0) to (1,1)");
        double lastX = -1, lastY = -1;
        for (const auto &point : toneCurve)
        {
            if (!std::isfinite(point.x) || !std::isfinite(point.y) || point.x <= lastX || point.y < lastY ||
                point.x > 1 || point.y > 1)
                bad("invalid tone curve point");
            lastX = point.x;
            lastY = point.y;
        }
    }
}

Profile Profile::read(const std::string &path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        bad("cannot open '" + path + "'");
    const auto size = file.tellg();
    if (size < 8 || size > static_cast<std::streamoff>(maxProfileSize))
        bad("invalid or oversized profile file");
    Bytes bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char *>(bytes.data()), bytes.size()))
        bad("cannot read '" + path + "'");
    const bool little = bytes[0] == 'I' && bytes[1] == 'I';
    if (!little && !(bytes[0] == 'M' && bytes[1] == 'M'))
        bad("invalid byte order mark");
    if (number(bytes, 2, 2, little) != 0x4352)
        bad("not a standalone DCP profile");
    const auto offset = number(bytes, 4, 4, little);
    if (offset < 8)
        bad("IFD overlaps profile header");
    const auto count = number(bytes, offset, 2, little);
    range(bytes, offset, 2 + std::size_t(count) * 12 + 4);
    if (number(bytes, offset + 2 + count * 12, 4, little))
        bad("multiple profile IFDs are unsupported");
    std::map<std::uint16_t, Tag> tags;
    for (unsigned i = 0; i < count; ++i)
    {
        const std::size_t entry = offset + 2 + i * 12;
        Tag tag{static_cast<std::uint16_t>(number(bytes, entry, 2, little)),
                static_cast<std::uint16_t>(number(bytes, entry + 2, 2, little)),
                number(bytes, entry + 4, 4, little),
                {}};
        if (tag.type == 0 || tag.type >= sizeof(typeSizes) / sizeof(typeSizes[0]))
            bad("unsupported TIFF field type");
        if (tag.type == 13)
            bad("IFD pointer fields cannot be relocated in a standalone profile");
        const std::uint64_t length = std::uint64_t(tag.count) * typeSizes[tag.type];
        if (length > maxProfileSize)
            bad("oversized TIFF field");
        const auto dataOffset = length <= 4 ? entry + 8 : number(bytes, entry + 8, 4, little);
        range(bytes, dataOffset, static_cast<std::size_t>(length));
        tag.data.assign(bytes.begin() + dataOffset, bytes.begin() + dataOffset + length);
        // Rational fields contain two independent 32-bit words, not one 64-bit number.
        unsigned wordSize = typeSizes[tag.type];
        if (tag.type == 5 || tag.type == 10)
            wordSize = 4;
        if (!little && wordSize > 1)
            for (std::size_t j = 0; j < tag.data.size(); j += wordSize)
                std::reverse(tag.data.begin() + j, tag.data.begin() + j + wordSize);
        if (!tags.emplace(tag.id, std::move(tag)).second)
            bad("duplicate TIFF tag");
    }
    auto get = [&](std::uint16_t id, std::uint16_t type, std::uint32_t count) -> const Tag *
    {
        const auto found = tags.find(id);
        if (found == tags.end())
            return nullptr;
        if (found->second.type != type || found->second.count != count)
            bad("wrong type or count for tag " + std::to_string(id));
        return &found->second;
    };
    Profile profile;
    auto text = [&](std::uint16_t id) -> std::string
    {
        const auto found = tags.find(id);
        if (found == tags.end())
            return {};
        if (found->second.type != 1 && found->second.type != 2)
            bad("wrong string tag type");
        return readString(found->second.data);
    };
    profile.name = text(nameTag);
    profile.cameraModel = text(cameraModelTag);
    profile.copyright = text(copyrightTag);
    const auto *first = get(color1Tag, 10, 9);
    if (!first)
        bad("missing RGB ColorMatrix1");
    // SDK parsing passed matrices through its setters. Match that canonical
    // scaling and precision here too: dual-illuminant interpolation must not
    // depend on arbitrary relative scales in a third-party profile's tags.
    auto parsedMatrix = [&](const Tag &tag, bool normalize)
    {
        return readMatrix(matrixData(readMatrix(tag.data), normalize));
    };
    profile.colorMatrix1 = parsedMatrix(*first, true);
    if (const auto *tag = get(color2Tag, 10, 9))
        profile.colorMatrix2 = parsedMatrix(*tag, true);
    if (const auto *tag = get(forward1Tag, 10, 9))
        profile.forwardMatrix1 = parsedMatrix(*tag, false);
    if (const auto *tag = get(forward2Tag, 10, 9))
        profile.forwardMatrix2 = parsedMatrix(*tag, false);
    const auto *light = get(light1Tag, 3, 1);
    profile.illuminant1 = light ? static_cast<std::uint16_t>(number(light->data, 0, 2)) : 0;
    if (const auto *tag = get(light2Tag, 3, 1))
        profile.illuminant2 = static_cast<std::uint16_t>(number(tag->data, 0, 2));
    if (const auto *tag = get(policyTag, 4, 1))
        profile.embedPolicy = number(tag->data, 0, 4);
    if (const auto found = tags.find(curveTag); found != tags.end())
    {
        const auto &tag = found->second;
        if (tag.type != 11 || tag.count < 4 || tag.count % 2)
            bad("invalid tone curve field");
        for (std::size_t i = 0; i < tag.count; i += 2)
            profile.toneCurve.push_back({floatNumber(tag.data, i * 4), floatNumber(tag.data, i * 4 + 4)});
    }
    // This implementation covers the RGB single/dual model used by these tools.
    // Refuse newer colour models instead of silently using only two matrices.
    if (tags.count(52529) || tags.count(52531))
        bad("triple-illuminant profiles are unsupported");
    for (auto &item : tags)
    {
        switch (item.first)
        {
        case cameraModelTag:
        case color1Tag:
        case color2Tag:
        case light1Tag:
        case light2Tag:
        case nameTag:
        case curveTag:
        case policyTag:
        case copyrightTag:
        case forward1Tag:
        case forward2Tag:
            break;
        default:
            profile.extraTags_.push_back(std::move(item.second));
        }
    }
    profile.validate();
    return profile;
}

void Profile::write(const std::string &path) const
{
    validate();
    std::map<std::uint16_t, Tag> tags;
    for (const auto &tag : extraTags_)
        tags.emplace(tag.id, tag);
    auto put = [&](std::uint16_t id, std::uint16_t type, std::uint32_t count, Bytes data)
    {
        tags.insert_or_assign(id, Tag{id, type, count, std::move(data)});
    };
    auto putString = [&](std::uint16_t id, const std::string &value)
    {
        if (value.size() >= maxProfileSize)
            bad("oversized profile string");
        put(id, 2, static_cast<std::uint32_t>(value.size() + 1), stringData(value));
    };
    auto putNumber = [&](std::uint16_t id, std::uint16_t type, std::uint32_t value)
    {
        Bytes data;
        append(data, value, typeSizes[type]);
        put(id, type, 1, std::move(data));
    };
    putString(nameTag, name);
    if (!cameraModel.empty())
        putString(cameraModelTag, cameraModel);
    if (!copyright.empty())
        putString(copyrightTag, copyright);
    putNumber(policyTag, 4, embedPolicy);
    putNumber(light1Tag, 3, illuminant1);
    put(color1Tag, 10, 9, matrixData(colorMatrix1, true));
    if (colorMatrix2)
    {
        putNumber(light2Tag, 3, illuminant2);
        put(color2Tag, 10, 9, matrixData(*colorMatrix2, true));
    }
    if (forwardMatrix1)
        put(forward1Tag, 10, 9, matrixData(*forwardMatrix1, false));
    if (forwardMatrix2)
        put(forward2Tag, 10, 9, matrixData(*forwardMatrix2, false));
    if (!toneCurve.empty())
    {
        if (toneCurve.size() > maxProfileSize / 8)
            bad("oversized tone curve");
        Bytes data;
        for (const auto &point : toneCurve)
        {
            appendFloat(data, point.x);
            appendFloat(data, point.y);
        }
        put(curveTag, 11, static_cast<std::uint32_t>(toneCurve.size() * 2), std::move(data));
    }
    if (tags.size() > 65535)
        bad("too many TIFF tags");
    Bytes bytes{'I', 'I', 0x52, 0x43, 8, 0, 0, 0};
    append(bytes, static_cast<std::uint32_t>(tags.size()), 2);
    const std::size_t dataStart = 8 + 2 + tags.size() * 12 + 4;
    Bytes payload;
    for (const auto &item : tags)
    {
        const auto &tag = item.second;
        append(bytes, tag.id, 2);
        append(bytes, tag.type, 2);
        append(bytes, tag.count, 4);
        if (tag.data.size() <= 4)
        {
            bytes.insert(bytes.end(), tag.data.begin(), tag.data.end());
            bytes.resize(bytes.size() + 4 - tag.data.size(), 0);
        }
        else
        {
            if (payload.size() % 2)
                payload.push_back(0);
            if (dataStart + payload.size() + tag.data.size() > maxProfileSize)
                bad("oversized output profile");
            append(bytes, static_cast<std::uint32_t>(dataStart + payload.size()), 4);
            payload.insert(payload.end(), tag.data.begin(), tag.data.end());
        }
    }
    append(bytes, 0, 4);
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file || !file.write(reinterpret_cast<const char *>(bytes.data()), bytes.size()))
        bad("cannot write '" + path + "'");
    file.close();
    if (!file)
        bad("cannot finish writing '" + path + "'");
}

ColorSpec Profile::colorSpec() const
{
    validate();
    // Public fields may have been assigned since parsing; use the same setter
    // conventions as read/write so WB is consistent before and after saving.
    std::optional<Matrix3> second;
    if (colorMatrix2)
        second = readMatrix(matrixData(*colorMatrix2, true));
    return ColorSpec(readMatrix(matrixData(colorMatrix1, true)), illuminant1, second, illuminant2);
}
} // namespace dcp
