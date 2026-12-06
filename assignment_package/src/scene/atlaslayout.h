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

constexpr Tile REDSTONE_DUST     {4, 10, 1};
constexpr Tile REDSTONE_DUST_LINE{5, 10, 1};
constexpr Tile LEVER_BASE        {0,  1, 1};
constexpr Tile LEVER_HANDLE      {0,  6, 1};
constexpr Tile REDSTONE_TORCH_ON {3,  6, 1};
constexpr Tile REDSTONE_TORCH_OFF{3,  7, 1};
constexpr Tile REDSTONE_LAMP_OFF {3, 13, 1};
constexpr Tile REDSTONE_LAMP_ON  {4, 13, 1};
}