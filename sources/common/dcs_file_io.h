#ifndef DCS_FILE_IO_H
#define DCS_FILE_IO_H

#include <cstdint>
#include <fstream>
#include <limits>

// Existing Kodak parsers use 32-bit offsets and allocate four padding bytes.
// Reject files that cannot be represented instead of silently truncating sizes.
inline std::uint32_t dcsFileSize(const char *fileName)
{
    std::ifstream file(fileName, std::ios::binary | std::ios::ate);
    if (!file)
        return 0;
    const auto size = file.tellg();
    if (size <= 0 || size > std::streamoff(std::numeric_limits<std::uint32_t>::max() - 4))
        return 0;
    return static_cast<std::uint32_t>(size);
}

#endif
