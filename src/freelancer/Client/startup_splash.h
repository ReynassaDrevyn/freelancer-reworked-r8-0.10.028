#pragma once

#include <windows.h>

inline constexpr char kStartupSplashPath[] = "../DATA_EXTRA/UI/sirius-atlas.tga";
inline constexpr unsigned char kStartupSplashEdgeColor[] = {8, 11, 23, 255};

inline RECT StartupSplashRect(LONG width, LONG height)
{
    constexpr LONG imageWidth = 1920;
    constexpr LONG imageHeight = 1080;
    const bool widthLimited = width * imageHeight <= height * imageWidth;
    const LONG fitWidth = widthLimited ? width : height * imageWidth / imageHeight;
    const LONG fitHeight = widthLimited ? width * imageHeight / imageWidth : height;
    const LONG left = (width - fitWidth) / 2;
    const LONG bottom = (height - fitHeight) / 2;
    // BigImage's destination Y coordinates run from bottom to top.
    return {left, bottom + fitHeight, left + fitWidth, bottom};
}
