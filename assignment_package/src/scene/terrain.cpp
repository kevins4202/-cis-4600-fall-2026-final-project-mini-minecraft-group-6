#include "terrain.h"
#include "noise.h"
#include "redstoneshape.h"
#include <array>
#include <algorithm>
#include <QThread>
#include <QDebug>
#include <chrono>
#include <utility>
#include <iostream>
#include <stdexcept>

#include <cmath>
#include <limits>

Terrain::Terrain(OpenGLContext *context) : m_chunks(), mp_context(context) {
    m_blockPool.setMaxThreadCount(2);
    m_meshPool.setMaxThreadCount(2);
}

Terrain::~Terrain() {
    // finish workers before destroying the completion queues they reference
    m_blockPool.clear();
    m_meshPool.clear();
    m_blockPool.waitForDone();
    m_meshPool.waitForDone();
}

int64_t toKey(int x, int z) {
    const uint64_t high = static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32;
    return static_cast<int64_t>(high | static_cast<uint32_t>(z));
}

glm::ivec2 toCoords(int64_t k) {
    const uint64_t bits = static_cast<uint64_t>(k);
    return glm::ivec2(static_cast<int32_t>(bits >> 32), static_cast<int32_t>(bits));
}

int mountainHeight(int x, int z) {
    glm::vec2 p = glm::vec2(x, z) / 128.f;
    float noise = fbmAbsPerlin(p);
    noise = glm::clamp(noise / 0.45f, 0.f, 1.f);
    float height = 150.f + noise * 105.f;
    return glm::clamp(static_cast<int>(height), 129, 255);
}

int grasslandHeight(int x, int z) {
    glm::vec2 p = glm::vec2(x, z) / 64.f;
    float noise = worleyNoise(p);
    noise = 1.f - noise;
    noise = glm::clamp(noise, 0.f, 1.f);
    float height = 115.f + noise * 40.f;
    return glm::clamp(static_cast<int>(height), 129, 255);
}

float biomeBlend(int x, int z) {
    glm::vec2 p = glm::vec2(x, z) / 500.f;
    float noise = perlinNoise2D(p);
    noise = glm::clamp((noise + 1.f) / 2.f, 0.f, 1.f);
    return glm::smoothstep(0.25f, 0.75f, noise);
}

int desertHeight(int x, int z) {
    glm::vec2 p = glm::vec2(x, z) / 48.f;
    float noise = perlinNoise2D(p);
    // Low amplitude so deserts stay mostly flat with gentle dunes
    float height = 141.f + noise * 8.f;
    return glm::clamp(static_cast<int>(height), 129, 255);
}

int frozenPeaksHeight(int x, int z) {
    glm::vec2 p = glm::vec2(x, z) / 128.f;
    float noise = fbmAbsPerlin(p);
    noise = glm::clamp(noise / 0.45f, 0.f, 1.f);
    // Raising the noise to a power makes the peaks sharper and the valleys flatter
    noise = glm::pow(noise, 1.5f);
    float height = 160.f + noise * 170.f;
    return glm::clamp(static_cast<int>(height), 129, 255);
}

float biomeTemperature(int x, int z) {
    // Offset so the temperature map doesn't line up with biomeBlend
    glm::vec2 p = glm::vec2(x, z) / 400.f + glm::vec2(173.1f, -91.7f);
    float noise = perlinNoise2D(p);
    return glm::clamp((noise + 1.f) / 2.f, 0.f, 1.f);
}

float desertWeight(float temperature) {
    return glm::smoothstep(0.54f, 0.62f, temperature);
}

float frozenWeight(float temperature) {
    return 1.f - glm::smoothstep(0.38f, 0.46f, temperature);
}

float caveNoise(int x, int y, int z) {
    glm::vec3 p = (glm::vec3(x, y, z) + glm::vec3(0.5f)) / glm::vec3(24.f, 16.f, 24.f);
    return perlinNoise3D(p);
}

float caveThreshold(int y) {
    if (y <= Terrain::UNDERGROUND_CAVE_MAX_Y) {
        return 0.f;
    }
    const float fade = glm::clamp(
        (y - static_cast<float>(Terrain::UNDERGROUND_CAVE_MAX_Y)) / 16.f, 0.f, 1.f);
    return glm::mix(0.f, Terrain::SURFACE_CAVE_THRESHOLD, fade);
}

// Surround calls to this with try-catch if you don't know whether
// the coordinates at x, y, z have a corresponding Chunk
BlockType Terrain::getGlobalBlockAt(int x, int y, int z) const {
    if (hasChunkAt(x, z)) {
        // Just disallow action below or above min/max height,
        // but don't crash the game over it.
        if (y < 0 || y >= 256) {
            return EMPTY;
        }
        const uPtr<Chunk> &c = getChunkAt(x, z);
        glm::vec2 chunkOrigin = glm::vec2(floor(x / 16.f) * 16, floor(z / 16.f) * 16);
        return c->getLocalBlockAt(static_cast<unsigned int>(x - chunkOrigin.x), static_cast<unsigned int>(y), static_cast<unsigned int>(z - chunkOrigin.y));
    } else {
        throw std::out_of_range("Coordinates " + std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z) + " have no Chunk!");
    }
}

BlockType Terrain::getGlobalBlockAt(glm::vec3 p) const { return getGlobalBlockAt(p.x, p.y, p.z); }

BlockType Terrain::getBlockOrEmpty(glm::vec3 p) const {
    const glm::ivec3 cell = glm::ivec3(glm::floor(p));
    if (cell.y < 0 || cell.y >= 256 || !hasChunkAt(cell.x, cell.z)) {
        return EMPTY;
    }
    return getGlobalBlockAt(cell.x, cell.y, cell.z);
}

bool Terrain::hasChunkAt(int x, int z) const {
    // Map x and z to their nearest Chunk corner
    // By flooring x and z, then multiplying by 16,
    // we clamp (x, z) to its nearest Chunk-space corner,
    // then scale back to a world-space location.
    // Note that floor() lets us handle negative numbers
    // correctly, as floor(-1 / 16.f) gives us -1, as
    // opposed to (int)(-1 / 16.f) giving us 0 (incorrect!).
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks.find(toKey(16 * xFloor, 16 * zFloor)) != m_chunks.end();
}

uPtr<Chunk> &Terrain::getChunkAt(int x, int z) {
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks[toKey(16 * xFloor, 16 * zFloor)];
}

const uPtr<Chunk> &Terrain::getChunkAt(int x, int z) const {
    int xFloor = static_cast<int>(glm::floor(x / 16.f));
    int zFloor = static_cast<int>(glm::floor(z / 16.f));
    return m_chunks.at(toKey(16 * xFloor, 16 * zFloor));
}

void Terrain::setGlobalBlockAt(int x, int y, int z, BlockType t) {
    if (hasChunkAt(x, z)) {
        uPtr<Chunk> &c = getChunkAt(x, z);
        glm::vec2 chunkOrigin = glm::vec2(floor(x / 16.f) * 16, floor(z / 16.f) * 16);
        if (y < 0 || y >= 256) return;
        const BlockType old = getGlobalBlockAt(x, y, z);
        if (old == t) return;
        c->setLocalBlockAt(static_cast<unsigned int>(x - chunkOrigin.x), static_cast<unsigned int>(y), static_cast<unsigned int>(z - chunkOrigin.y), t);
        if (isRedstone(old) || isRedstone(t)) {
            const Redstone::Position position{{x, y, z}};
            if (isRedstone(t)) m_redstone[position] = t;
            else m_redstone.erase(position);
        }
        m_redstoneDirty = m_redstoneDirty || !m_redstone.empty() || isRedstone(old);
        const int originX = static_cast<int>(chunkOrigin.x);
        const int originZ = static_cast<int>(chunkOrigin.y);
        m_dirtyChunks.insert(toKey(originX, originZ));
        if (x == originX && hasChunkAt(x - 1, z)) m_dirtyChunks.insert(toKey(originX - CHUNK_SIZE, originZ));
        if (x == originX + CHUNK_SIZE - 1 && hasChunkAt(x + 1, z)) m_dirtyChunks.insert(toKey(originX + CHUNK_SIZE, originZ));
        if (z == originZ && hasChunkAt(x, z - 1)) m_dirtyChunks.insert(toKey(originX, originZ - CHUNK_SIZE));
        if (z == originZ + CHUNK_SIZE - 1 && hasChunkAt(x, z + 1)) m_dirtyChunks.insert(toKey(originX, originZ + CHUNK_SIZE));
        if (isSolidBlock(old) && !isSolidBlock(t)) {
            // All mounted neighbors, including wall/ceiling attachments and dust.
            for (const glm::ivec3 &p : attachedComponents({x, y, z}))
                setGlobalBlockAt(p.x, p.y, p.z, EMPTY);
        }
    } else {
        throw std::out_of_range("Coordinates " + std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z) + " have no Chunk!");
    }
}

bool Terrain::canPlaceBlockAt(const glm::ivec3 &p, BlockType type) const {
    if (type == EMPTY || p.y < 0 || p.y >= 256 || !hasChunkAt(p.x, p.z)) return false;
    const BlockType existing = getGlobalBlockAt(p.x, p.y, p.z);
    if (existing != EMPTY && !isLiquid(existing)) return false;
    if (needsSupport(type)) {
        const auto offset = supportOffset(type);
        const glm::ivec3 support = p + glm::ivec3(offset[0], offset[1], offset[2]);
        return existing == EMPTY && isSolidBlock(getBlockOrEmpty(glm::vec3(support)));
    }
    return true;
}

std::vector<glm::ivec3> Terrain::attachedComponents(const glm::ivec3 &support) const {
    std::vector<glm::ivec3> result;
    for (const auto &direction : Redstone::ADJACENT) {
        const glm::ivec3 p = support + glm::ivec3(direction[0], direction[1], direction[2]);
        const BlockType type = getBlockOrEmpty(glm::vec3(p));
        if (!needsSupport(type)) continue;
        const auto offset = supportOffset(type);
        if (p + glm::ivec3(offset[0], offset[1], offset[2]) == support) result.push_back(p);
    }
    return result;
}

bool Terrain::toggleRedstoneLever(const glm::ivec3 &p) {
    if (p.y < 0 || p.y >= 256 || !hasChunkAt(p.x, p.z)) return false;
    const BlockType type = getGlobalBlockAt(p.x, p.y, p.z);
    if (!isRedstoneLever(type)) return false;
    setGlobalBlockAt(p.x, p.y, p.z, withComponentPower(type, !componentPowered(type)));
    return true;
}

void Terrain::updateRedstone(float elapsedSeconds) {
    const auto evaluate = [&]() {
        const Redstone::Evaluation solved = Redstone::solve(m_redstone, [&](const Redstone::Position &p) {
            return getBlockOrEmpty(glm::vec3(p[0], p[1], p[2]));
        });
        for (const auto &entry : solved.components) {
            if (m_redstone.at(entry.first) != entry.second) {
                const auto &p = entry.first;
                setGlobalBlockAt(p[0], p[1], p[2], entry.second);
            }
        }
        m_pendingTorches = solved.pendingTorches;
        m_redstoneDirty = false;
    };
    if (m_redstoneDirty) evaluate();
    // Bound catch-up after a pause/debugger stop. Each batch advances one gate
    // stage; feedback clocks keep ticking instead of hanging a fixed-point loop.
    m_redstoneClock += std::clamp(elapsedSeconds, 0.f, .25f);
    while (m_redstoneClock >= Redstone::TICK_SECONDS) {
        m_redstoneClock -= Redstone::TICK_SECONDS;
        if (m_pendingTorches.empty()) continue;
        const Redstone::Circuit pending = m_pendingTorches;
        for (const auto &entry : pending) {
            const auto &p = entry.first;
            setGlobalBlockAt(p[0], p[1], p[2], entry.second);
        }
        evaluate();
    }
}

Chunk *Terrain::instantiateChunkAt(int x, int z) {
    if (hasChunkAt(x, z)) {
        return getChunkAt(x, z).get();
    }

    uPtr<Chunk> chunk = mkU<Chunk>(mp_context, x, z);
    Chunk *cPtr = chunk.get();
    m_chunks[toKey(x, z)] = std::move(chunk);
    linkChunkNeighbors(*cPtr, x, z);
    return cPtr;
}

void Terrain::linkChunkNeighbors(Chunk &chunk, int x, int z) {
    if (hasChunkAt(x, z + CHUNK_SIZE)) chunk.linkNeighbor(getChunkAt(x, z + CHUNK_SIZE), ZPOS);
    if (hasChunkAt(x, z - CHUNK_SIZE)) chunk.linkNeighbor(getChunkAt(x, z - CHUNK_SIZE), ZNEG);
    if (hasChunkAt(x + CHUNK_SIZE, z)) chunk.linkNeighbor(getChunkAt(x + CHUNK_SIZE, z), XPOS);
    if (hasChunkAt(x - CHUNK_SIZE, z)) chunk.linkNeighbor(getChunkAt(x - CHUNK_SIZE, z), XNEG);
}

void Terrain::markChunkAndNeighborsDirty(int x, int z) {
    const std::array<glm::ivec2, 5> offsets{{{0, 0}, {-CHUNK_SIZE, 0}, {CHUNK_SIZE, 0},
                                             {0, -CHUNK_SIZE}, {0, CHUNK_SIZE}}};
    for (const glm::ivec2 &offset : offsets) {
        if (hasChunkAt(x + offset.x, z + offset.y)) {
            m_dirtyChunks.insert(toKey(x + offset.x, z + offset.y));
        }
    }
}

void Terrain::publishGeneratedZone() {
    BlockTypeResult result;
    std::vector<Chunk*> filledChunks;
    if (!m_completedBlocks.tryPop(result, filledChunks)) return;
    const int64_t zoneKey = toKey(result.zone.x, result.zone.y);
    if (result.zoneComplete) m_generatingZones.erase(zoneKey);
    if (!result.error.empty()) {
        qWarning("terrain block generation failed: %s", result.error.c_str());
        return;
    }
    // publish finished chunks without waiting for the rest of their zone
    for (auto &chunk : result.chunks) {
        const glm::ivec2 origin = chunk->origin();
        if (!hasChunkAt(origin.x, origin.y)) {
            m_chunks.emplace(toKey(origin.x, origin.y), std::move(chunk));
        }
    }
    for (Chunk *chunk : filledChunks) {
        const glm::ivec2 origin = chunk->origin();
        linkChunkNeighbors(*getChunkAt(origin.x, origin.y), origin.x, origin.y);
        markChunkAndNeighborsDirty(origin.x, origin.y);
    }
    if (result.zoneComplete) m_generatedTerrain.insert(zoneKey);
    for (Chunk *chunk : filledChunks) {
        if (m_meshingChunks.size() >= 8) break;
        const glm::ivec2 origin = chunk->origin();
        if (m_meshingChunks.count(toKey(origin.x, origin.y)) == 0) queueVBOWorker(origin);
    }
}

void Terrain::uploadCompletedMeshes() {
    const auto start = std::chrono::steady_clock::now();
    for (int count = 0; count < 2; ++count) {
        VBOResult result;
        if (!m_completedMeshes.tryPop(result)) break;
        const int64_t key = toKey(result.origin.x, result.origin.y);
        m_meshingChunks.erase(key);
        bool current = result.error.empty();
        for (const ChunkVersion &version : result.versions) {
            const bool present = hasChunkAt(version.origin.x, version.origin.y);
            if (present != version.present ||
                (present && getChunkAt(version.origin.x, version.origin.y)->revision() != version.revision)) {
                current = false;
                break;
            }
        }
        if (current) {
            getChunkAt(result.origin.x, result.origin.y)->bufferVBOdata(result.mesh);
            m_dirtyChunks.erase(key);
        } else {
            // retry meshes invalidated by edits or newly generated neighbors
            m_dirtyChunks.insert(key);
            if (!result.error.empty()) qWarning("terrain meshing failed: %s", result.error.c_str());
        }
        if (std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(3)) break;
    }
}

void Terrain::queueVBOWorker(glm::ivec2 origin) {
    std::vector<ChunkSnapshot> snapshots;
    std::vector<ChunkVersion> versions;
    snapshots.reserve(5);
    versions.reserve(5);
    const std::array<glm::ivec2, 5> offsets{{{0, 0}, {-CHUNK_SIZE, 0}, {CHUNK_SIZE, 0},
                                             {0, -CHUNK_SIZE}, {0, CHUNK_SIZE}}};
    for (const glm::ivec2 &offset : offsets) {
        const glm::ivec2 position = origin + offset;
        const bool present = hasChunkAt(position.x, position.y);
        const uint64_t revision = present ? getChunkAt(position.x, position.y)->revision() : 0;
        versions.push_back({position, present, revision});
        if (present) snapshots.push_back({position, getChunkAt(position.x, position.y)->blockData()});
    }
    const int64_t key = toKey(origin.x, origin.y);
    m_meshingChunks.insert(key);
    m_dirtyChunks.erase(key);
    m_meshPool.start(new VBOWorker(origin, std::move(snapshots), std::move(versions), m_completedMeshes), 1);
}

void Terrain::expandTerrain(const glm::vec3 &playerPosition) {
    updateRedstone();
    const int zoneX = static_cast<int>(glm::floor(playerPosition.x / ZONE_SIZE)) * ZONE_SIZE;
    const int zoneZ = static_cast<int>(glm::floor(playerPosition.z / ZONE_SIZE)) * ZONE_SIZE;
    const auto distance = [&playerPosition](glm::ivec2 origin, float size) {
        const glm::vec2 delta = glm::vec2(origin) + glm::vec2(size * 0.5f)
        - glm::vec2(playerPosition.x, playerPosition.z);
        return glm::dot(delta, delta);
    };
    std::vector<glm::ivec2> missingZones;
    std::vector<glm::ivec2> meshes;
    for (int dx = -GENERATION_ZONE_RADIUS; dx <= GENERATION_ZONE_RADIUS; ++dx) {
        for (int dz = -GENERATION_ZONE_RADIUS; dz <= GENERATION_ZONE_RADIUS; ++dz) {
            const glm::ivec2 zone(zoneX + dx * ZONE_SIZE, zoneZ + dz * ZONE_SIZE);
            const int64_t key = toKey(zone.x, zone.y);
            if (m_generatedTerrain.count(key) == 0) {
                if (m_generatingZones.count(key) == 0) missingZones.push_back(zone);
            }
            for (int x = zone.x; x < zone.x + ZONE_SIZE; x += CHUNK_SIZE) {
                for (int z = zone.y; z < zone.y + ZONE_SIZE; z += CHUNK_SIZE) {
                    if (!hasChunkAt(x, z)) continue;
                    const int64_t chunkKey = toKey(x, z);
                    if (m_meshingChunks.count(chunkKey) == 0 &&
                        (getChunkAt(x, z)->elemCount(INDEX) < 0 || m_dirtyChunks.count(chunkKey) != 0)) {
                        meshes.emplace_back(x, z);
                    }
                }
            }
        }
    }
    std::sort(missingZones.begin(), missingZones.end(), [&](glm::ivec2 a, glm::ivec2 b) {
        const auto edgeDistance = [&playerPosition](glm::ivec2 zone) {
            const glm::vec2 center = glm::vec2(zone) + glm::vec2(ZONE_SIZE * .5f);
            const glm::vec2 delta = glm::max(glm::abs(glm::vec2(playerPosition.x, playerPosition.z) - center)
                                                 - glm::vec2(ZONE_SIZE * .5f), glm::vec2(0.f));
            return glm::dot(delta, delta);
        };
        return edgeDistance(a) < edgeDistance(b);
    });
    std::sort(meshes.begin(), meshes.end(), [&](glm::ivec2 a, glm::ivec2 b) {
        return distance(a, CHUNK_SIZE) < distance(b, CHUNK_SIZE);
    });
    // queue missing zones while bounding snapshot-heavy mesh jobs
    constexpr size_t maxMeshJobs = 8;
    for (const glm::ivec2 &zone : missingZones) {
        // keep long generation jobs out of the queue so movement can change priorities
        if (m_generatingZones.size() >= 2) break;
        m_generatingZones.insert(toKey(zone.x, zone.y));
        m_blockPool.start(new BlockTypeWorker(zone, mp_context, m_completedBlocks,
                                              glm::vec2(playerPosition.x, playerPosition.z)));
    }
    for (const glm::ivec2 &origin : meshes) {
        if (m_meshingChunks.size() >= maxMeshJobs) break;
        queueVBOWorker(origin);
    }
    // consume shared completions after scheduling this tick's worker jobs
    for (int i = 0; i < 4; ++i) publishGeneratedZone();
    uploadCompletedMeshes();
}

void Terrain::draw(int minX, int maxX, int minZ, int maxZ, ShaderProgram *shaderProgram) {
    // draw every opaque mesh before any transparent mesh
    for (bool transparent : {false, true}) {
        mp_context->glDepthMask(transparent ? GL_FALSE : GL_TRUE);
        const BufferType indexBuffer = transparent ? TRANSPARENT_INDEX : INDEX;
        for (int x = minX; x < maxX; x += CHUNK_SIZE) {
            for (int z = minZ; z < maxZ; z += CHUNK_SIZE) {
                if (hasChunkAt(x, z) && getChunkAt(x, z)->elemCount(indexBuffer) > 0) {
                    shaderProgram->drawInterleaved(*getChunkAt(x, z), transparent);
                }
            }
        }
    }
    mp_context->glDepthMask(GL_TRUE);
}

void Terrain::CreateTestScene(const glm::vec3 &playerPosition) {
    const int zoneX = static_cast<int>(glm::floor(playerPosition.x / ZONE_SIZE)) * ZONE_SIZE;
    const int zoneZ = static_cast<int>(glm::floor(playerPosition.z / ZONE_SIZE)) * ZONE_SIZE;
    for (int x = zoneX; x < zoneX + ZONE_SIZE; x += CHUNK_SIZE) {
        for (int z = zoneZ; z < zoneZ + ZONE_SIZE; z += CHUNK_SIZE) {
            instantiateChunkAt(x, z);
            generateChunk(x, z);
        }
    }

    for (int x = zoneX; x < zoneX + ZONE_SIZE; x += CHUNK_SIZE) {
        for (int z = zoneZ; z < zoneZ + ZONE_SIZE; z += CHUNK_SIZE) {
            markChunkAndNeighborsDirty(x, z);
        }
    }

    m_generatedTerrain.insert(toKey(zoneX, zoneZ));
}

namespace {
void fillColumn(Chunk &chunk, int localX, int localZ, int x, int z) {
    const auto setBlock = [&chunk, localX, localZ](int y, BlockType type) {
        chunk.setLocalBlockAt(localX, y, localZ, type);
    };
    float t = biomeBlend(x, z);
    float temperature = biomeTemperature(x, z);
    float desertW = desertWeight(temperature);
    float frozenW = frozenWeight(temperature);
    // Blend lowland and highland heights by temperature, then blend those by elevation
    float lowHeight = float(grasslandHeight(x, z));
    if (desertW > 0.f) {
        lowHeight = glm::mix(lowHeight, float(desertHeight(x, z)), desertW);
    }
    float highHeight = float(mountainHeight(x, z));
    if (frozenW > 0.f) {
        highHeight = glm::mix(highHeight, float(frozenPeaksHeight(x, z)), frozenW);
    }
    int h = static_cast<int>(glm::mix(lowHeight, highHeight, t));
    h = glm::clamp(h, 129, 255);
    // Small per-column jitter so biome borders aren't perfectly smooth lines
    const float jitter = (random2(glm::vec2(x, z)).x - 0.5f) * 0.1f;
    const bool desert = t < 0.5f && desertW + jitter > 0.5f;
    const bool frozen = frozenW + jitter > 0.5f;
    setBlock(0, BEDROCK);
    for (int y = Terrain::CAVE_MIN_Y; y <= Terrain::UNDERGROUND_CAVE_MAX_Y; ++y) {
        if (caveNoise(x, y, z) < caveThreshold(y)) {
            setBlock(y, y < Terrain::LAVA_LEVEL ? LAVA : EMPTY);
        } else {
            setBlock(y, STONE);
        }
    }
    if (desert) {
        for (int y = 129; y < h; ++y) {
            setBlock(y, y >= h - 3 ? SAND : SANDSTONE);
        }
        setBlock(h, SAND);
    } else if (t < 0.5f) {
        for (int y = 129; y < h; ++y) {
            setBlock(y, DIRT);
        }
        setBlock(h, GRASS);
    } else {
        for (int y = 129; y < h; ++y) {
            setBlock(y, STONE);
        }
        setBlock(h, frozen || h > 200 ? SNOW : STONE);
    }
    // Carve occasional cave entrances through dry terrain above water level
    if (h > Terrain::WATER_LEVEL) {
        const int maxCarveY = std::min(h, Terrain::CAVE_MAX_Y);
        for (int y = Terrain::UNDERGROUND_CAVE_MAX_Y + 1; y <= maxCarveY; ++y) {
            if (caveNoise(x, y, z) < caveThreshold(y)) {
                setBlock(y, EMPTY);
            }
        }
    }
    for (int y = h + 1; y <= Terrain::WATER_LEVEL; ++y) {
        setBlock(y, WATER);
    }
    // Freeze the surface of water in cold areas
    if (frozen && h < Terrain::WATER_LEVEL) {
        setBlock(Terrain::WATER_LEVEL, ICE);
    }
    // Scatter cacti on dry desert sand
    if (desert && h > Terrain::WATER_LEVEL && h + 3 < 256
            && chunk.getLocalBlockAt(localX, h, localZ) == SAND) {
        const glm::vec2 r = random2(glm::vec2(x, z) + glm::vec2(31.7f, 57.3f));
        if (r.x < 0.004f) {
            const int cactusHeight = 1 + static_cast<int>(r.y * 3.f);
            for (int y = h + 1; y <= h + cactusHeight; ++y) {
                setBlock(y, CACTUS);
            }
        }
    }
}
}

void Terrain::fillChunkBlocks(Chunk &chunk, int chunkX, int chunkZ) {
    for (int x = 0; x < CHUNK_SIZE; ++x) {
        for (int z = 0; z < CHUNK_SIZE; ++z) {
            fillColumn(chunk, x, z, chunkX + x, chunkZ + z);
        }
    }
}

void Terrain::generateChunk(int chunkX, int chunkZ) {
    fillChunkBlocks(*getChunkAt(chunkX, chunkZ), chunkX, chunkZ);
}

void Terrain::generateColumn(int x, int z) {
    const int localX = x - static_cast<int>(glm::floor(x / 16.f)) * 16;
    const int localZ = z - static_cast<int>(glm::floor(z / 16.f)) * 16;
    fillColumn(*getChunkAt(x, z), localX, localZ, x, z);
}

// Raymarching Helpers / Code

bool Terrain::isSolidAt(const glm::ivec3 &cell) const {
    if (cell.y < 0 || cell.y >= 256) {
        return false;
    }

    // We don't want to walk into ungenerated chunks for now
    if (!hasChunkAt(cell.x, cell.z)) {
        return true;
    }

    const BlockType block = getGlobalBlockAt(cell.x, cell.y, cell.z);
    return isSolidBlock(block);
}

bool Terrain::gridMarch(glm::vec3 origin, glm::vec3 ray, RayHit &hit, bool targetComponents) const {
    const float maxDistance = glm::length(ray);

    hit = RayHit{};
    hit.distance = maxDistance;

    if (maxDistance == 0.f) {
        return false;
    }

    const glm::vec3 direction = ray / maxDistance;

    const auto hitCell = [&](const glm::ivec3 &candidate, float entry,
                             const glm::ivec3 &entryNormal) {
        if (targetComponents && candidate.y >= 0 && candidate.y < 256
            && hasChunkAt(candidate.x, candidate.z)
            && needsSupport(getGlobalBlockAt(candidate.x, candidate.y, candidate.z))) {
            // Slab intersection with the small component bounds, not its whole cell.
            float nearDistance = 0.f;
            float farDistance = maxDistance;
            glm::ivec3 normal(0);
            const auto bounds = RedstoneShape::bounds(getGlobalBlockAt(candidate.x, candidate.y, candidate.z));
            const glm::vec3 lo = glm::vec3(candidate) + glm::vec3(bounds.lo[0], bounds.lo[1], bounds.lo[2]);
            const glm::vec3 hi = glm::vec3(candidate) + glm::vec3(bounds.hi[0], bounds.hi[1], bounds.hi[2]);
            for (int axis = 0; axis < 3; ++axis) {
                if (direction[axis] == 0.f) {
                    if (origin[axis] < lo[axis] || origin[axis] > hi[axis]) return false;
                    continue;
                }
                float a = (lo[axis] - origin[axis]) / direction[axis];
                float b = (hi[axis] - origin[axis]) / direction[axis];
                const int sign = direction[axis] > 0.f ? -1 : 1;
                if (a > b) std::swap(a, b);
                if (a > nearDistance) {
                    nearDistance = a;
                    normal = glm::ivec3(0);
                    normal[axis] = sign;
                }
                farDistance = std::min(farDistance, b);
                if (nearDistance > farDistance) return false;
            }
            hit.distance = nearDistance;
            hit.block = candidate;
            hit.normal = normal;
            return true;
        }
        if (!isSolidAt(candidate)) return false;
        hit.distance = entry;
        hit.block = candidate;
        hit.normal = entryNormal;
        return true;
    };

    // flooring to find what block a position belongs to
    glm::ivec3 cell = glm::ivec3(glm::floor(origin));

    if (hitCell(cell, 0.f, glm::ivec3(0))) return true;

    const float infinity = std::numeric_limits<float>::infinity();

    glm::ivec3 step(0);
    glm::vec3 tMax(infinity);
    glm::vec3 tDelta(infinity);

    for (int axis = 0; axis < 3; ++axis) {
        if (direction[axis] == 0.f) {
            continue;
        }

        step[axis] = direction[axis] > 0.f ? 1 : -1;

        const float boundary = float(cell[axis] + (step[axis] > 0 ? 1 : 0));

        // distance from origin to the first boundary
        tMax[axis] = (boundary - origin[axis]) / direction[axis];

        // distance between subsequent boundaries on this axis
        tDelta[axis] = std::abs(1.f / direction[axis]);
    }

    while (true) {
        // find the nearest upcoming boundary
        int axis = 0;

        if (tMax.y < tMax[axis])
            axis = 1;
        if (tMax.z < tMax[axis])
            axis = 2;

        const float distance = tMax[axis];

        if (distance > maxDistance) {
            return false;
        }

        // enter the neighboring cell
        cell[axis] += step[axis];
        tMax[axis] += tDelta[axis];

        glm::ivec3 normal(0);
        normal[axis] = -step[axis];
        if (hitCell(cell, distance, normal)) return true;
    }
}