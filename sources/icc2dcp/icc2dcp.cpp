/*
    icc2dcp.cpp - Converts matrix .ICC to matrix .DCP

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
#include <string>

#include <lcms2.h>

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

typedef unsigned char byte;

dcp::Matrix3 matrix;
std::string cameraModel;
std::string copyright;
std::string description;

dcp::Vector3 cameraWhite;

dcp::Vector3 D50XYZ(cmsD50X, cmsD50Y, cmsD50Z);

dcp::Matrix3 getAdaptationMatrix(const dcp::Vector3 &whiteFrom, const dcp::Vector3 &whiteTo)
{
    return dcp::adaptationMatrix(whiteFrom, whiteTo);
}

bool processIcc(char *iccFileName)
{
    bool success = true;
    cmsHPROFILE hICC = cmsOpenProfileFromFile(iccFileName, "r");

    if (!hICC)
    {
        std::cerr << "Error reading \"" << iccFileName << "\" ICC profile!" << std::endl;
        return false;
    }

    if (!cmsIsMatrixShaper(hICC) || cmsGetDeviceClass(hICC) != cmsSigInputClass)
    {
        std::cerr << "The \"" << iccFileName << "\" is not a matrix shaper input profile!" << std::endl;
        success = false;
    }
    else
    {
        char buf[512] = {};

        cmsGetProfileInfoASCII(hICC, cmsInfoDescription, "en", "US", buf, 512);
        description = buf;
        buf[0] = '\0';
        cmsGetProfileInfoASCII(hICC, cmsInfoCopyright, "en", "US", buf, 512);
        copyright = buf;
        copyright += " Converted by icc2dcp (c) Alexey Danilchenko";

        // read matrix
        cmsCIEXYZ *xyz = 0;

        xyz = (cmsCIEXYZ *)cmsReadTag(hICC, cmsSigRedColorantTag);
        if (xyz)
        {
            matrix[0][0] = xyz->X;
            matrix[1][0] = xyz->Y;
            matrix[2][0] = xyz->Z;
        }
        else
        {
            std::cerr << "Error reading red colourant from matrix profile!" << std::endl;
            success = false;
        }
        xyz = (cmsCIEXYZ *)cmsReadTag(hICC, cmsSigGreenColorantTag);
        if (xyz)
        {
            matrix[0][1] = xyz->X;
            matrix[1][1] = xyz->Y;
            matrix[2][1] = xyz->Z;
        }
        else
        {
            std::cerr << "Error reading green colourant from matrix profile!" << std::endl;
            success = false;
        }
        xyz = (cmsCIEXYZ *)cmsReadTag(hICC, cmsSigBlueColorantTag);
        if (xyz)
        {
            matrix[0][2] = xyz->X;
            matrix[1][2] = xyz->Y;
            matrix[2][2] = xyz->Z;
        }
        else
        {
            std::cerr << "Error reading blue colourant from matrix profile!" << std::endl;
            success = false;
        }
    }

    // adapt matrix to D50 XYZ
    if (success)
    {
        // get max white XYZ (whitepoint)
        dcp::Vector3 maxRGB(1, 1, 1);
        dcp::Vector3 wp = matrix * maxRGB;

        // adaptation
        matrix = getAdaptationMatrix(wp, D50XYZ) * matrix;
    }

    cmsCloseProfile(hICC);

    return success;
}

void correctFileName(std::string &fileName)
{
    std::string::iterator iter = fileName.begin();
    while (iter != fileName.end())
    {
        if (*iter == ' ' || *iter == '\\' || *iter == '/')
            *iter = '_';
        ++iter;
    }
}

void createDCP(const char *profName, bool linearCurve = false)
{
    std::string name = cameraModel + ' ' + profName;
    if (linearCurve)
        name += " Linear";

    std::cout << "   Creating \"" << name << "\" DCP profile" << std::endl;

    dcp::Profile profile;
    profile.name = name;
    profile.colorMatrix1 = cameraWhite.AsDiagonal() * dcp::inverse(matrix);
    profile.forwardMatrix1 = matrix;
    profile.illuminant1 = 21; // D65
    profile.cameraModel = cameraModel;
    profile.copyright = copyright;
    profile.embedPolicy = 3; // No restrictions
    if (linearCurve)
        profile.toneCurve = {{0.0, 0.0}, {1.0, 1.0}};

    std::string fileName = name + ".DCP";
    correctFileName(fileName);
    profile.write(fileName);
}

int main(int argc, char *argv[])
try
{
    if (argc != 7)
    {
        fprintf(stderr, "Converts input (camera) shaper .ICC profile to .DCP profile for Adobe ACR/Lightroom\n");
        fprintf(stderr, "Usage: %s <in file> <DCP profile description> <R> <G> <B> <DCP Camera Model>\n", argv[0]);
        fprintf(stderr, "    <in file>          - input .ICC file - should be shaper profile\n");
        fprintf(stderr, "    <DCP description>  - output profile description (will be used to build filename)\n");
        fprintf(stderr, "    <R>,<G>,<B>        - red, green and blue levels of camera white\n");
        fprintf(stderr, "    <DCP Camera Model> - string describing DCP camera model. For Kodaks examples are:\n");
        fprintf(stderr, "                              Kodak ProBack645\n");
        fprintf(stderr, "                              Kodak DCS Pro SLR/n\n");
        fprintf(stderr, "                              Kodak DCS Pro SLR/c\n");
        return 1;
    }

    char *icc_name = argv[1];
    char *dcr_prof_decr = argv[2];

    cameraModel = argv[6];

    cameraWhite[0] = number(argv[3]);
    cameraWhite[1] = number(argv[4]);
    cameraWhite[2] = number(argv[5]);

    if (cameraWhite[0] <= 0 || cameraWhite[1] <= 0 || cameraWhite[2] <= 0)
    {
        std::cerr << "Invalid white level specified!" << std::endl;
        return 1;
    }

    if (!processIcc(icc_name))
        return 1;
    {
        // create single illuminant DCPs
        createDCP(dcr_prof_decr);

        // create linear curve profile
        createDCP(dcr_prof_decr, true);
    }

    return 0;
}
catch (const std::exception &error)
{
    std::cerr << "Error: " << error.what() << std::endl;
    return 1;
}
