#pragma once

namespace AtlasLayout {
struct Tile {
    int column;
    int rowFromTop;
    int stripWidth;
};

constexpr Tile GRASS_TOP  {8,  2, 1};
constexpr Tile GRASS_SIDE {3,  0, 1};
constexpr Tile DIRT       {2,  0, 1};
constexpr Tile STONE      {1,  0, 1};
constexpr Tile BEDROCK    {1,  1, 1};
constexpr Tile SNOW       {2,  4, 1};
constexpr Tile ICE        {3,  4, 1};
constexpr Tile WATER      {13, 12, 3};
constexpr Tile LAVA       {13, 14, 3};
constexpr Tile SAND             {2,  1, 1};
constexpr Tile SANDSTONE_TOP    {0, 11, 1};
constexpr Tile SANDSTONE_SIDE   {0, 12, 1};
constexpr Tile SANDSTONE_BOTTOM {0, 13, 1};
constexpr Tile CACTUS_TOP       {5,  4, 1};
constexpr Tile CACTUS_SIDE      {6,  4, 1};
constexpr Tile CACTUS_BOTTOM    {7,  4, 1};
}