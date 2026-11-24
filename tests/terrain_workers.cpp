#include "scene/terrain.h"
#include "scene/terrainworkers.h"
#include <QCoreApplication>
#include <QThreadPool>
#include <iostream>
#include <stdexcept>

static void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        require(toCoords(toKey(-64, -128)) == glm::ivec2(-64, -128), "negative coordinate key failed");
        require(toCoords(toKey(64, -128)) == glm::ivec2(64, -128), "mixed coordinate key failed");
        const glm::mat4 view = glm::ortho(-20.f, 20.f, 0.f, 256.f, -20.f, 20.f);
        Chunk inside(nullptr, 0, 0), crossing(nullptr, 16, 0), outside(nullptr, 64, 0);
        require(inside.intersectsFrustum(view), "visible chunk was culled");
        require(crossing.intersectsFrustum(view), "partially visible chunk was culled");
        require(!outside.intersectsFrustum(view), "offscreen chunk was not culled");
        Chunk negative(nullptr, -16, -16);
        require(negative.intersectsFrustum(view), "negative-coordinate chunk was culled");
        {
            Terrain floor(nullptr);
            floor.instantiateChunkAt(0, 0);
            floor.setGlobalBlockAt(1, 0, 1, BEDROCK);
            floor.setGlobalBlockAt(1, 1, 1, STONE);
            RayHit hit;
            require(floor.gridMarch(glm::vec3(1.5f, 3.5f, 1.5f), glm::vec3(0, -3, 0), hit), "stone above bedrock was not targeted");
            require(hit.block.y == 1 && floor.getGlobalBlockAt(hit.block.x, hit.block.y, hit.block.z) == STONE,
                    "targeting skipped stone and selected bedrock");
            floor.setGlobalBlockAt(hit.block.x, hit.block.y, hit.block.z, EMPTY);
            require(floor.gridMarch(glm::vec3(1.5f, 3.5f, 1.5f), glm::vec3(0, -3, 0), hit) && hit.block.y == 0,
                    "removing stone did not expose bedrock");
            const auto bedrockMesh = floor.getChunkAt(0, 0)->buildMeshData();
            require(int(bedrockMesh.opaqueVertices[3].y * 16.f) == 14, "bedrock still uses the stone texture row");
        }
        FilledChunkCollection blocks;
        QThreadPool pool;
        pool.setMaxThreadCount(2);
        pool.start(new BlockTypeWorker(glm::ivec2(-64, -64), nullptr, blocks));
        pool.start(new BlockTypeWorker(glm::ivec2(0, 0), nullptr, blocks));
        pool.waitForDone();
        int zones = 0;
        int chunks = 0;
        std::unordered_map<int64_t, int> zoneCounts;
        bool sawCave = false, sawLava = false, sawStone = false;
        BlockTypeResult zone;
        std::vector<Chunk*> filledChunks;
        while (blocks.tryPop(zone, filledChunks)) {
            require(filledChunks.size() == 1, "finished chunks were not published individually");
            for (size_t i = 0; i < filledChunks.size(); ++i) {
                require(filledChunks[i] == zone.chunks[i].get(), "published pointer does not match its owner");
            }
            require(zone.error.empty(), "block worker failed");
            require(zone.chunks.size() == 1, "worker waited for a complete zone before publishing");
            const int count = ++zoneCounts[toKey(zone.zone.x, zone.zone.y)];
            if (count == 1) {
                const glm::ivec2 expected = zone.zone.x < 0 ? glm::ivec2(-16, -16) : glm::ivec2(0, 0);
                require(zone.chunks.front()->origin() == expected, "worker did not publish the nearest chunk first");
            }
            if (zone.zoneComplete) require(count == 16, "zone was completed before all chunks were published");
            ++chunks;
            for (const auto &chunk : zone.chunks) {
                const glm::ivec2 origin = chunk->origin();
                require(origin.x >= zone.zone.x && origin.x < zone.zone.x + 64 &&
                        origin.y >= zone.zone.y && origin.y < zone.zone.y + 64,
                        "chunk was generated in the wrong zone");
                require(chunk->elemCount(INDEX) == -1, "block worker uploaded gpu data");
                for (int x = 0; x < 16; ++x) {
                    for (int z = 0; z < 16; ++z) {
                        require(chunk->getLocalBlockAt(x, 0, z) == BEDROCK, "missing bedrock foundation");
                        const int wx = origin.x + x, wz = origin.y + z;
                        for (int y : {1, 24, 25, 64, 128}) {
                            const BlockType expected = caveNoise(wx, y, wz) < 0.f
                                ? (y < Terrain::LAVA_LEVEL ? LAVA : EMPTY) : STONE;
                            require(chunk->getLocalBlockAt(x, y, z) == expected, "worker cave data differs from generation rules");
                            sawCave |= expected == EMPTY;
                            sawLava |= expected == LAVA;
                            sawStone |= expected == STONE;
                        }
                        const float blend = biomeBlend(wx, wz);
                        const int h = glm::clamp(
                            int(glm::mix(float(grasslandHeight(wx, wz)), float(mountainHeight(wx, wz)), blend)),
                            129, 255);
                        const bool carvedSurface = h > Terrain::WATER_LEVEL && h <= Terrain::CAVE_MAX_Y &&
                                                   caveNoise(wx, h, wz) < caveThreshold(h);
                        const BlockType top = carvedSurface ? EMPTY : (blend < .5f ? GRASS : (h > 200 ? SNOW : STONE));
                        require(chunk->getLocalBlockAt(x, h, z) == top, "incorrect surface material");
                    }
                }
            }
            if (zone.zoneComplete) ++zones;
        }
        require(zones == 2 && chunks == 32, "completion queue lost or duplicated chunks or zones");
        require(sawCave && sawLava && sawStone, "worker zones did not contain caves, lava, and stone");

        Chunk center(nullptr, 0, 0), neighbor(nullptr, 16, 0);
        center.setLocalBlockAt(15, 10, 0, STONE);
        neighbor.setLocalBlockAt(0, 10, 0, STONE);
        std::vector<ChunkSnapshot> snapshots{{{0, 0}, center.blockData()}, {{16, 0}, neighbor.blockData()}};
        std::vector<ChunkVersion> versions{{{0, 0}, true, center.revision()}, {{16, 0}, true, neighbor.revision()}};
        VBOResultCollection meshes;
        auto worker = new VBOWorker(glm::ivec2(0, 0), std::move(snapshots), versions, meshes);
        neighbor.setLocalBlockAt(0, 10, 0, EMPTY);
        pool.start(worker);
        pool.waitForDone();
        VBOResult mesh;
        require(meshes.tryPop(mesh), "missing mesh result");
        require(mesh.error.empty(), "mesh worker failed");
        require(mesh.mesh.opaqueIndices.size() == 30, "shared boundary face was not removed");
        require(mesh.mesh.opaqueVertices.size() == 80, "incorrect interleaved vertex layout");
        require(mesh.versions[1].revision != neighbor.revision(), "snapshot revision did not detect the edit");
        require(center.elemCount(INDEX) == -1, "mesh worker uploaded gpu data");
        require(!meshes.tryPop(mesh), "completion queue duplicated a mesh");

        Chunk mixed(nullptr, 0, 0);
        mixed.setLocalBlockAt(1, 10, 1, STONE);
        mixed.setLocalBlockAt(2, 10, 1, WATER);
        auto split = mixed.buildMeshData();
        require(split.opaqueIndices.size() == 36, "opaque face beneath water was removed");
        require(split.transparentIndices.size() == 30, "incorrect transparent face count");
        require(split.opaqueVertices.size() == 96 && split.transparentVertices.size() == 80,
                "opaque and transparent vertex data were not separated");
        for (size_t i = 3; i < split.transparentVertices.size(); i += 4) {
            require(split.transparentVertices[i].z > 0.5f, "water vertex missing animation flag");
        }
        mixed.setLocalBlockAt(1, 10, 1, WATER);
        split = mixed.buildMeshData();
        require(split.opaqueIndices.empty() && split.opaqueVertices.empty(), "water entered the opaque buffer");
        require(split.transparentIndices.size() == 60, "internal water faces were not removed");

        Chunk lavaPool(nullptr, 0, 0);
        lavaPool.setLocalBlockAt(1, 10, 1, STONE);
        lavaPool.setLocalBlockAt(2, 10, 1, LAVA);
        lavaPool.setLocalBlockAt(3, 10, 1, LAVA);
        auto lavaMesh = lavaPool.buildMeshData();
        // Stone emits all 6 faces (36 indices, including the face touching lava);
        // lava at (2,10,1) emits 4 faces (24 indices) and lava at (3,10,1) emits 5 faces (30 indices).
        require(lavaMesh.transparentIndices.empty(), "lava entered the transparent buffer");
        require(lavaMesh.opaqueIndices.size() == 90, "stone wall next to lava was culled or lava faces were wrong");

        VBOResultCollection errors;
        pool.start(new VBOWorker(glm::ivec2(0, 0), {}, {}, errors));
        pool.waitForDone();
        require(errors.tryPop(mesh) && !mesh.error.empty(), "worker failure did not reach the main thread");
        for (int i = 0; i < 3; ++i) {
            Terrain terrain(nullptr);
            terrain.expandTerrain(glm::vec3(0, 150, 0));
        }
        std::cout << "passed: cave/lava/bedrock workers, shared chunk pointers, four mesh vectors, boundary faces, snapshot isolation, errors, and shutdown\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
