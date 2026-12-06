#pragma once
#include "chunk.h"
#include "glm_includes.h"
#include "shaderprogram.h"
#include "smartpointerhelp.h"
#include <array>
#include <unordered_map>
#include "terrainworkers.h"
#include <QThreadPool>
#include <unordered_set>
#include <vector>
#include "redstone.h"

// using namespace std;

// Helper functions to convert (x, z) to and from hash map key
int64_t toKey(int x, int z);
glm::ivec2 toCoords(int64_t k);

int mountainHeight(int x, int z);
int grasslandHeight(int x, int z);
float biomeBlend(int x, int z);
int desertHeight(int x, int z);
int frozenPeaksHeight(int x, int z);
// Temperature map in [0, 1] (0 is cold, 1 is hot)
float biomeTemperature(int x, int z);
// How much a column belongs to the desert / frozen biomes, from its temperature
float desertWeight(float temperature);
float frozenWeight(float temperature);
// 3D Perlin noise sampled at a world-space block
float caveNoise(int x, int y, int z);
// Carve threshold at height y (0 underground, tapering stricter above y = 128)
float caveThreshold(int y);

// The container class for all of the Chunks in the game.
// Ultimately, while Terrain will always store all Chunks,
// not all Chunks will be drawn at any given time as the world
// expands.

// contains info about how far a ray travelled,
// the coordinates of the block hit by the ray
// and the surface normal of the surface that is hit
struct RayHit {
    float distance = 0.f;
    glm::ivec3 block = glm::ivec3(0);
    glm::ivec3 normal = glm::ivec3(0);
};

class Terrain {
private:
    // Stores every Chunk according to the location of its lower-left corner
    // in world space.
    // We combine the X and Z coordinates of the Chunk's corner into one 64-bit int
    // so that we can use them as a key for the map, as objects like std::pairs or
    // glm::ivec2s are not hashable by default, so they cannot be used as keys.
    std::unordered_map<int64_t, uPtr<Chunk>> m_chunks;

    std::unordered_set<int64_t> m_generatedTerrain;
    std::unordered_set<int64_t> m_generatingZones;
    std::unordered_set<int64_t> m_meshingChunks;
    std::unordered_set<int64_t> m_dirtyChunks;

    // Main-thread-only index: solve placed components, not every terrain block.
    Redstone::Circuit m_redstone;
    Redstone::Circuit m_pendingTorches;
    bool m_redstoneDirty = false;
    float m_redstoneClock = 0.f;

    // workers only share these mutex-protected queues with the main thread
    FilledChunkCollection m_completedBlocks;
    VBOResultCollection m_completedMeshes;
    QThreadPool m_blockPool;
    QThreadPool m_meshPool;

    void linkChunkNeighbors(Chunk &chunk, int x, int z);
    void markChunkAndNeighborsDirty(int x, int z);
    void publishGeneratedZone();
    void uploadCompletedMeshes();
    void queueVBOWorker(glm::ivec2 origin);

    OpenGLContext *mp_context;

    //
    bool isSolidAt(const glm::ivec3 &cell) const;

public:
    static constexpr int CHUNK_SIZE = 16;
    static constexpr int ZONE_SIZE = 64;
    static constexpr int RENDER_ZONE_RADIUS = 1;
    static constexpr int GENERATION_ZONE_RADIUS = 2;
    // carve caves underground and allow occasional entrances up into hills/mountains
    static constexpr int CAVE_MIN_Y = 1;
    static constexpr int UNDERGROUND_CAVE_MAX_Y = 128;
    static constexpr int CAVE_MAX_Y = 180;
    static constexpr int WATER_LEVEL = 138;
    static constexpr int LAVA_LEVEL = 25;
    static constexpr float SURFACE_CAVE_THRESHOLD = -0.30f;

    Terrain(OpenGLContext *context);
    ~Terrain();

    // Instantiates a new Chunk and stores it in
    // our chunk map at the given coordinates.
    // Returns a pointer to the created Chunk.
    Chunk *instantiateChunkAt(int x, int z);
    // scan nearby zones and advance block generation, meshing, and uploads
    void expandTerrain(const glm::vec3 &playerPosition);
    // Do these world-space coordinates lie within
    // a Chunk that exists?
    bool hasChunkAt(int x, int z) const;
    // Assuming a Chunk exists at these coords,
    // return a mutable reference to it
    uPtr<Chunk> &getChunkAt(int x, int z);
    // Assuming a Chunk exists at these coords,
    // return a const reference to it
    const uPtr<Chunk> &getChunkAt(int x, int z) const;
    // Given a world-space coordinate (which may have negative
    // values) return the block stored at that point in space.
    BlockType getGlobalBlockAt(int x, int y, int z) const;
    BlockType getGlobalBlockAt(glm::vec3 p) const;
    // Like getGlobalBlockAt, but returns EMPTY instead of throwing when the
    // point is out of the world's height range or its Chunk isn't loaded
    BlockType getBlockOrEmpty(glm::vec3 p) const;
    // Given a world-space coordinate (which may have negative
    // values) set the block at that point in space to the
    // given type.
    void setGlobalBlockAt(int x, int y, int z, BlockType t);
    bool canPlaceBlockAt(const glm::ivec3 &position, BlockType type) const;
    bool toggleRedstoneLever(const glm::ivec3 &position);
    std::vector<glm::ivec3> attachedComponents(const glm::ivec3 &support) const;
    void updateRedstone(float elapsedSeconds = 0.f);

    // Draws every Chunk that falls within the bounding box
    // described by the min and max coords, using the provided
    // ShaderProgram
    void draw(int minX, int maxX, int minZ, int maxZ, ShaderProgram *shaderProgram);

    // populate the spawn zone before physics starts and stream other chunks
    void CreateTestScene(const glm::vec3 &playerPosition);

    // grid march helper
    // Physics ignores dust, levers and torches. Selection uses their small bounds.
    bool gridMarch(glm::vec3 origin, glm::vec3 ray, RayHit &hit,
                   bool targetComponents = false) const;
    // Fills column at world (x, z) with procedurally generated
    // blocks.
    void generateColumn(int x, int z);

    // Fills every column of the Chunk whose corner is at (chunkX, chunkZ).
    void generateChunk(int chunkX, int chunkZ);
    static void fillChunkBlocks(Chunk &chunk, int chunkX, int chunkZ);
};