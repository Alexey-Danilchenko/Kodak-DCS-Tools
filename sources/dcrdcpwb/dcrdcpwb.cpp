/*
    dcrdcpwb.cpp - Extracts DCR camera specific WB and prints out LR/ACR values
                   in temperature/tints for a given DCP profile.

    Copyright 2015 Alexey Danilchenko
    Written by Alexey Danilchenko

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 3, or (at your option)
    any later version with ADDITION (see below).

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, 51 Franklin Street - Fifth Floor, Boston,
    MA 02110-1301, USA.
*/
#include <iostream>
#include <cmath>
#include <cstring>
#include <cerrno>
#include <stdexcept>
#include <vector>
#include <set>

#include "dcp_profile.h"
#include <stdio.h>
#include <stdlib.h>

#include "dcs_common.h"
#include "dcs_file_io.h"

namespace
{
double number(const char *value)
{
    char *end = nullptr;
    errno = 0;
    const double result = std::strtod(value, &end);
    if (end == value || *end != '\0' || errno == ERANGE || !std::isfinite(result))
        throw std::runtime_error(std::string("Invalid numeric value: ") + value);
    return result;
}
} // namespace

dcp::Vector3 uniqueWhiteDaylight;
dcp::Vector3 uniqueWhiteTungsten;
dcp::Vector3 uniqueWhiteFluorescent;
dcp::Vector3 uniqueWhiteFlash;
dcp::Vector3 uniqueWhiteAuto;

bool tempToMult = false;
bool dcrFile = false;
bool multToTemp = false;

#define StandardWhiteDaylight 2100
#define StandardWhiteTungsten 2101
#define StandardWhiteFluorescent 2102
#define StandardWhiteFlash 2103

#define UniqueWhiteDaylight 2120
#define UniqueWhiteTungsten 2121
#define UniqueWhiteFluorescent 2122
#define UniqueWhiteFlash 2123
#define UniqueWhiteAuto 2125

#pragma pack(push)
#pragma pack(1)

#define TIFF_VERSION_CLASSIC 42

#define TIFF_BIGENDIAN 0x4d4d
#define TIFF_LITTLEENDIAN 0x4949

// All the structures for the types in binary files go in C style declaration
// to maintain struct packing and avoid C++ alignment/padding

extern "C"
{
    typedef struct
    {
        uint16 magic;     // magic number (defines byte order)
        uint16 version;   // TIFF version number
        uint32 dirOffset; // byte offset to first directory
    } TTiffHeader;

    typedef struct
    {
        uint16 tiffTag;    // 0
        uint16 dataType;   // 2
        uint32 dataCount;  // 4
        uint32 dataOffset; // 8
    } TTiffTagEntry;

    typedef enum
    {
        TIFF_NOTYPE = 0,     // placeholder
        TIFF_BYTE = 1,       // 8-bit unsigned integer
        TIFF_ASCII = 2,      // 8-bit bytes w/ last byte null
        TIFF_SHORT = 3,      // 16-bit unsigned integer
        TIFF_LONG = 4,       // 32-bit unsigned integer
        TIFF_RATIONAL = 5,   // 64-bit unsigned fraction
        TIFF_SBYTE = 6,      // 8-bit signed integer
        TIFF_UNDEFINED = 7,  // 8-bit untyped data
        TIFF_SSHORT = 8,     // 16-bit signed integer
        TIFF_SLONG = 9,      // 32-bit signed integer
        TIFF_SRATIONAL = 10, // 64-bit signed fraction
        TIFF_FLOAT = 11,     // 32-bit IEEE floating point
        TIFF_DOUBLE = 12,    // 64-bit IEEE floating point
        TIFF_IFD = 13        // %32-bit unsigned integer (offset)
    } ETiffDataType;

    // TIFF tag number to name map
    typedef struct
    {
        const char *tagName;
        uint32 tagNumber;
    } TTiffTagName;
}

#pragma pack(pop)

const byte tagTypeSize[] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8, 4};

uint32 FileSize(char *fileName)
{
    return dcsFileSize(fileName);
}

double getRational(uint32 n, uint32 d, bool isSigned)
{
    const uint32 numerator = fromBigEndian(n);
    const uint32 denominator = fromBigEndian(d);
    if (denominator == 0)
        throw std::runtime_error("DCR rational has a zero denominator");
    return isSigned ? double(static_cast<int32>(numerator)) / static_cast<int32>(denominator)
                    : double(numerator) / denominator;
}

void processWBTag(uint16 tiffTag, uint16 dataType, uint32 dataCount, byte *data)
{
    uint32 ptr32[6] = {};
    if (dataCount == 3 && (dataType == TIFF_RATIONAL || dataType == TIFF_SRATIONAL))
        std::memcpy(ptr32, data, sizeof(ptr32));

    dcp::Vector3 *wbVector = 0;
    if (tiffTag == UniqueWhiteDaylight)
        wbVector = &uniqueWhiteDaylight;
    else if (tiffTag == UniqueWhiteTungsten)
        wbVector = &uniqueWhiteTungsten;
    else if (tiffTag == UniqueWhiteFluorescent)
        wbVector = &uniqueWhiteFluorescent;
    else if (tiffTag == UniqueWhiteFlash)
        wbVector = &uniqueWhiteFlash;
    else if (tiffTag == UniqueWhiteAuto)
        wbVector = &uniqueWhiteAuto;
    else
        return;

    if (dataCount == 3 && (dataType == TIFF_RATIONAL || dataType == TIFF_SRATIONAL))
    {
        (*wbVector)[0] = getRational(ptr32[0], ptr32[1], dataType == TIFF_SRATIONAL);
        (*wbVector)[1] = getRational(ptr32[2], ptr32[3], dataType == TIFF_SRATIONAL);
        (*wbVector)[2] = getRational(ptr32[4], ptr32[5], dataType == TIFF_SRATIONAL);

        if (wbVector->MaxEntry() != 0)
            wbVector->Scale(1 / wbVector->MaxEntry());
    }
}

void processIfd(byte *buf, uint32 size, uint32 ifdOffset)
{
    byte *end = buf + size;
    std::set<uint32> visited;

    while (ifdOffset)
    {
        if (!visited.insert(ifdOffset).second || ifdOffset > size || size - ifdOffset < 2)
            throw std::runtime_error("Invalid DCR IFD offset");
        uint16 rawCount;
        std::memcpy(&rawCount, buf + ifdOffset, sizeof(rawCount));
        uint16 ifdCount = fromBigEndian16(rawCount);
        if (uint64(ifdCount) * sizeof(TTiffTagEntry) + 6 > size - ifdOffset)
            throw std::runtime_error("Truncated DCR IFD");
        TTiffTagEntry *tagData = (TTiffTagEntry *)(buf + ifdOffset + 2);

        while (ifdCount > 0)
        {
            uint16 tiffTag = fromBigEndian16(tagData->tiffTag);
            uint32 dataOffset = fromBigEndian(tagData->dataOffset);
            uint16 dataType = fromBigEndian16(tagData->dataType);
            uint32 dataCount = fromBigEndian(tagData->dataCount);
            if (dataType == 0 || dataType >= sizeof(tagTypeSize))
                throw std::runtime_error("Unsupported DCR TIFF field type");
            const uint64 dataSize = uint64(tagTypeSize[dataType]) * dataCount;
            if (dataSize <= 4)
                dataOffset = (byte *)(&(tagData->dataOffset)) - buf;
            if (dataOffset > size || dataSize > size - dataOffset)
                throw std::runtime_error("DCR tag data is outside the file");

            if (tiffTag == UniqueWhiteDaylight || tiffTag == UniqueWhiteTungsten || tiffTag == UniqueWhiteFluorescent ||
                tiffTag == UniqueWhiteFlash || tiffTag == UniqueWhiteAuto)
                processWBTag(tiffTag, dataType, dataCount, buf + dataOffset);

            // calculate offset for next tag
            ifdCount--;
            tagData++;
            if ((byte *)tagData > end)
                return;
        }
        uint32 rawNext;
        std::memcpy(&rawNext, tagData, sizeof(rawNext));
        ifdOffset = fromBigEndian(rawNext);
    }
}

bool processDcr(char *dcrFileName)
{
    FILE *file = 0;
    std::vector<byte> input;
    byte *inBuf = nullptr;
    {
        uint32 inSize = FileSize(dcrFileName);

        if (inSize >= 14)
        {
            if ((file = fopen(dcrFileName, "rb")) == NULL)
            {
                return false;
            }

            input.resize(inSize + 4);
            inBuf = input.data();
            uint32 len = (int)fread(inBuf, 1, inSize, file);
            fclose(file);

            if (inSize != len)
            {
                return false;
            }

            TTiffHeader *dcsHeader = (TTiffHeader *)inBuf;

            if (dcsHeader->magic != TIFF_BIGENDIAN || fromBigEndian16(dcsHeader->version) != TIFF_VERSION_CLASSIC)
            {
                printf("The %s is not a DCR file!\n", dcrFileName);
                return false;
            }

            // Kodak IFD in DCR starts at TTiffHeader end
            processIfd(inBuf, inSize, 0xC);

            return true;
        }
        else
        {
            printf("Cannot read %s file!\n", dcrFileName);
            return false;
        }
    }
    return true;
}

void printWBTemp(const char *name, dcp::ColorSpec &spec, const dcp::Vector3 &cameraNeutral)
{
    if (cameraNeutral[0] <= 0.0 || cameraNeutral[1] <= 0.0 || cameraNeutral[2] <= 0.0)
    {
        std::cout << name << "Unavailable" << std::endl;
        return;
    }
    dcp::Temperature temp(spec.NeutralToXY(cameraNeutral));
    std::cout << name << "Temperature = " << temp.TemperatureValue() << "K, Tint = " << temp.TintValue()
              << " for camera neutral (" << cameraNeutral[0] << "," << cameraNeutral[1] << "," << cameraNeutral[2]
              << ")" << std::endl;
}

bool parseCmdLine(int argc, char *argv[])
{
    if (argc == 3)
        dcrFile = true;
    else if (argc > 3 && argv[2][0] == '-')
    {
        if (std::strcmp(argv[2], "-m") == 0 && argc == 5)
            tempToMult = true;
        if (std::strcmp(argv[2], "-t") == 0 && (argc == 5 || argc == 6))
            multToTemp = true;
    }

    return dcrFile || tempToMult || multToTemp;
}

int main(int argc, char *argv[])
try
{
    if (!parseCmdLine(argc, argv))
    {
        fprintf(stderr, "DCR DCP white Balance utility\n");
        fprintf(stderr, "Usage: \n");
        fprintf(stderr,
                "       %s <dcp> <dcr file> - prints out white balances as Temperature/Tint\n"
                "                             for selected profile and DCR file\n\n",
                argv[0]);
        fprintf(stderr,
                "       %s <dcp> -m <temperature> <tint>\n"
                "                           - prints out white balance multipliers for given\n"
                "                             temperature and tint for selected profile\n\n",
                argv[0]);
        fprintf(stderr,
                "       %s <dcp> -t <R level> <G level> <B level>            or \n"
                "       %s <dcp> -t <R> <B> (exposure corrections like RPP)\n"
                "                           - prints out white balance teemperature and tint for given\n"
                "                             white balance specification for selected profile\n\n",
                argv[0], argv[0]);
        return 1;
    }

    const dcp::Profile profile = dcp::Profile::read(argv[1]);
    dcp::ColorSpec spec = profile.colorSpec();

    if (dcrFile)
    {
        // process DCR file
        char *dcr_name = argv[2];

        if (processDcr(dcr_name))
        {

            std::cout << "Profile name: " << profile.name << std::endl;
            std::cout << "Camera Model:" << profile.cameraModel << std::endl;
            std::cout << "WB presets:" << std::endl;
            printWBTemp("    Daylight:    ", spec, uniqueWhiteDaylight);
            printWBTemp("    Tungsten:    ", spec, uniqueWhiteTungsten);
            printWBTemp("    Fluorescent: ", spec, uniqueWhiteFluorescent);
            printWBTemp("    Flash:       ", spec, uniqueWhiteFlash);
            printWBTemp("    Auto:        ", spec, uniqueWhiteAuto);
        }
        else
            return 1;
    }
    else if (multToTemp)
    {
        dcp::Vector3 neutral;

        if (argc == 5)
        {
            // wb is specified RPP style R and B expocorrection in stops
            neutral[0] = 1 / pow(2, number(argv[3]));
            neutral[1] = 1;
            neutral[2] = 1 / pow(2, number(argv[4]));
        }
        else
        {
            neutral[0] = number(argv[3]);
            if (neutral[0])
                neutral[0] = 1 / neutral[0];
            neutral[1] = number(argv[4]);
            if (neutral[1])
                neutral[1] = 1 / neutral[1];
            neutral[2] = number(argv[5]);
            if (neutral[2])
                neutral[2] = 1 / neutral[2];
        }

        for (uint16 i = 0; i < 3; ++i)
            if (!std::isfinite(neutral[i]) || neutral[i] <= 0.0)
                throw std::runtime_error("White-balance multipliers must be finite and positive");
        neutral.Scale(1 / neutral.MaxEntry());

        std::cout << "Profile name: " << profile.name << std::endl;
        std::cout << "Camera Model:" << profile.cameraModel << std::endl;

        printWBTemp("    Specified Colour Temp: ", spec, neutral);
    }
    else if (tempToMult)
    {
        dcp::Temperature temp(number(argv[3]), number(argv[4]));

        std::cout << "Profile name: " << profile.name << std::endl;
        std::cout << "Camera Model:" << profile.cameraModel << std::endl;

        dcp::Vector3 neutral = spec.XYToNeutral(temp.xy());
        dcp::Vector3 mult = neutral;
        if (mult[0])
            mult[0] = 1 / mult[0];
        if (mult[1])
            mult[1] = 1 / mult[1];
        if (mult[2])
            mult[2] = 1 / mult[2];

        if (mult[1] != 0)
            mult.Scale(1 / mult[1]);
        if (neutral.MaxEntry() != 0)
            neutral.Scale(1 / neutral.MaxEntry());

        std::cout << "    WB levels (2048): Red = " << neutral[0] * 2048 << ", Green = " << neutral[1] * 2048
                  << ", Blue = " << neutral[2] * 2048 << std::endl;
        std::cout << "    WB multipliers: Red = " << mult[0] << ", Green = " << mult[1] << ", Blue = " << mult[2]
                  << std::endl;
        std::cout << "    RPP WB: Red = " << log((double)mult[0]) / log((double)2) << ", Green = 1.0"
                  << ", Blue = " << log((double)mult[2]) / log((double)2) << std::endl;
    }

    return 0;
}
catch (const std::exception &error)
{
    std::cerr << "Error: " << error.what() << std::endl;
    return 1;
}
