#include "chunk.h"
#include "atlaslayout.h"
#include <cassert>
#include <algorithm>
#include <array>
#include <vector>

namespace {
struct FaceData {
    glm::ivec3 neighborOffset;
    glm::vec4 normal;
    std::array<glm::vec4, 4> positions;
};

const std::array<FaceData, 6> FACE_DATA{{
    {glm::ivec3(1, 0, 0), glm::vec4(1, 0, 0, 0),
     {glm::vec4(1, 1, 0, 1), glm::vec4(1, 0, 0, 1),
      glm::vec4(1, 0, 1, 1), glm::vec4(1, 1, 1, 1)}},
    {glm::ivec3(-1, 0, 0), glm::vec4(-1, 0, 0, 0),
     {glm::vec4(0, 1, 1, 1), glm::vec4(0, 0, 1, 1),
      glm::vec4(0, 0, 0, 1), glm::vec4(0, 1, 0, 1)}},
    {glm::ivec3(0, 1, 0), glm::vec4(0, 1, 0, 0),
     {glm::vec4(1, 1, 0, 1), glm::vec4(1, 1, 1, 1),
      glm::vec4(0, 1, 1, 1), glm::vec4(0, 1, 0, 1)}},
    {glm::ivec3(0, -1, 0), glm::vec4(0, -1, 0, 0),
     {glm::vec4(1, 0, 1, 1), glm::vec4(1, 0, 0, 1),
      glm::vec4(0, 0, 0, 1), glm::vec4(0, 0, 1, 1)}},
    {glm::ivec3(0, 0, 1), glm::vec4(0, 0, 1, 0),
     {glm::vec4(1, 1, 1, 1), glm::vec4(1, 0, 1, 1),
      glm::vec4(0, 0, 1, 1), glm::vec4(0, 1, 1, 1)}},
    {glm::ivec3(0, 0, -1), glm::vec4(0, 0, -1, 0),
     {glm::vec4(0, 1, 0, 1), glm::vec4(0, 0, 0, 1),
      glm::vec4(1, 0, 0, 1), glm::vec4(1, 1, 0, 1)}}
}};

bool isTransparent(BlockType type) {
    return type == WATER || type == ICE;
}

bool shouldEmitFace(BlockType block, BlockType adjacent) {
    if (adjacent == EMPTY) return true;
    if (!isTransparent(adjacent) && adjacent != LAVA) return false;
    // Solid faces next to water/ice/lava are needed so they show through
    // transparent blocks or from inside liquids, while internal faces
    // between identical fluid/transparent blocks stay culled.
    return block != adjacent;
}

AtlasLayout::Tile tileForFace(BlockType block, const FaceData &face) {
    switch (block) {
    case GRASS:
        if (face.neighborOffset.y == 1) return AtlasLayout::GRASS_TOP;
        if (face.neighborOffset.y == -1) return AtlasLayout::DIRT;
        return AtlasLayout::GRASS_SIDE;
    case DIRT: return AtlasLayout::DIRT;
    case STONE: return AtlasLayout::STONE;
    case BEDROCK: return AtlasLayout::BEDROCK;
    case SNOW: return AtlasLayout::SNOW;
    case WATER: return AtlasLayout::WATER;
    case LAVA: return AtlasLayout::LAVA;
    case ICE: return AtlasLayout::ICE;
    case SAND: return AtlasLayout::SAND;
    case SANDSTONE:
        if (face.neighborOffset.y == 1) return AtlasLayout::SANDSTONE_TOP;
        if (face.neighborOffset.y == -1) return AtlasLayout::SANDSTONE_BOTTOM;
        return AtlasLayout::SANDSTONE_SIDE;
    case CACTUS:
        if (face.neighborOffset.y == 1) return AtlasLayout::CACTUS_TOP;
        if (face.neighborOffset.y == -1) return AtlasLayout::CACTUS_BOTTOM;
        return AtlasLayout::CACTUS_SIDE;
    default: return AtlasLayout::STONE;
    }
}

const std::array<glm::vec2, 4> FACE_UVS{{
    glm::vec2(0, 1), glm::vec2(0, 0),
    glm::vec2(1, 0), glm::vec2(1, 1)
}};
}

Chunk::Chunk(OpenGLContext *context, int x, int z)
    : Drawable(context), m_blocks(), minX(x), minZ(z),
    m_neighbors{{XPOS, nullptr}, {XNEG, nullptr},
                {ZPOS, nullptr}, {ZNEG, nullptr}} {
    std::fill_n(m_blocks.begin(), 65536, EMPTY);
}

BlockType Chunk::getAdjacentBlockAt(int x, int y, int z) const {
    if (y < 0 || y >= 256) {
        return EMPTY;
    }

    if (x < 0) {
        Chunk *neighbor = m_neighbors.at(XNEG);
        return neighbor == nullptr ? EMPTY : neighbor->getLocalBlockAt(15, y, z);
    }
    if (x >= 16) {
        Chunk *neighbor = m_neighbors.at(XPOS);
        return neighbor == nullptr ? EMPTY : neighbor->getLocalBlockAt(0, y, z);
    }
    if (z < 0) {
        Chunk *neighbor = m_neighbors.at(ZNEG);
        return neighbor == nullptr ? EMPTY : neighbor->getLocalBlockAt(x, y, 15);
    }
    if (z >= 16) {
        Chunk *neighbor = m_neighbors.at(ZPOS);
        return neighbor == nullptr ? EMPTY : neighbor->getLocalBlockAt(x, y, 0);
    }

    return getLocalBlockAt(x, y, z);
}

Chunk::~Chunk() {
    destroyTransparentVBOdata();
}

Chunk::MeshData Chunk::buildMeshData() const {
    MeshData mesh;

    for (int z = 0; z < 16; ++z) {
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 16; ++x) {
                BlockType block = getLocalBlockAt(x, y, z);
                if (block == EMPTY) continue;

                auto &vertices = isTransparent(block) ? mesh.transparentVertices : mesh.opaqueVertices;
                auto &indices = isTransparent(block) ? mesh.transparentIndices : mesh.opaqueIndices;
                const glm::vec4 blockOffset(minX + x, y, minZ + z, 0.f);
                const bool animated = block == WATER || block == LAVA;
                const bool waveSurface = block == WATER && getAdjacentBlockAt(x, y + 1, z) == EMPTY;

                for (const FaceData &face : FACE_DATA) {
                    const glm::ivec3 adjacent = glm::ivec3(x, y, z) + face.neighborOffset;
                    if (!shouldEmitFace(block, getAdjacentBlockAt(adjacent.x, adjacent.y, adjacent.z))) {
                        continue;
                    }

                    const AtlasLayout::Tile tile = tileForFace(block, face);
                    assert(tile.column >= 0 && tile.column < 16);
                    assert(tile.rowFromTop >= 0 && tile.rowFromTop < 16);
                    assert(tile.stripWidth >= 1 && tile.column + tile.stripWidth <= 16);
                    constexpr float tileSize = 1.f / 16.f;
                    // Keep edge UVs just inside their own tile with nearest filtering.
                    constexpr float inset = 0.00001f;
                    const float u0 = tile.column * tileSize;
                    const float v0 = (15 - tile.rowFromTop) * tileSize;
                    const GLuint first = static_cast<GLuint>(vertices.size() / 4);

                    for (size_t i = 0; i < 4; ++i) {
                        const float u = u0 + inset + FACE_UVS[i].x * (tileSize - 2.f * inset);
                        const float v = v0 + inset + FACE_UVS[i].y * (tileSize - 2.f * inset);
                        // One vertex = FOUR vec4s; do not use the old /3 count or stride.
                        vertices.push_back(face.positions[i] + blockOffset);
                        vertices.push_back(face.normal);
                        vertices.push_back(glm::vec4(1.f)); // White tint preserves texture RGB.
                        // 0 = static, 1 = animated texture, 2 = animated texture + wave vertex
                        float animatedFlag = animated ? 1.f : 0.f;
                        if (waveSurface && face.positions[i].y > 0.5f) {
                            animatedFlag = 2.f;
                        }
                        vertices.push_back(glm::vec4(u, v, animatedFlag,
                                                     animated ? float(tile.stripWidth) : 1.f));
                    }
                    indices.insert(indices.end(), {first, first + 1, first + 2,
                                                   first, first + 2, first + 3});
                }
            }
        }
    }

    return mesh;
}

bool Chunk::intersectsFrustum(const glm::mat4 &viewProjection) const {
    std::array<bool, 6> outside{{true, true, true, true, true, true}};
    for (int x : {minX, minX + 16}) {
        for (int y : {0, 256}) {
            for (int z : {minZ, minZ + 16}) {
                const glm::vec4 clip = viewProjection * glm::vec4(x, y, z, 1.f);
                outside[0] = outside[0] && clip.x < -clip.w;
                outside[1] = outside[1] && clip.x > clip.w;
                outside[2] = outside[2] && clip.y < -clip.w;
                outside[3] = outside[3] && clip.y > clip.w;
                outside[4] = outside[4] && clip.z < -clip.w;
                outside[5] = outside[5] && clip.z > clip.w;
            }
        }
    }
    // reject only when every corner lies outside the same clipping plane
    return std::none_of(outside.begin(), outside.end(), [](bool value) { return value; });
}

void Chunk::createVBOdata() {
    bufferVBOdata(buildMeshData());
}

void Chunk::bufferVBOdata(const MeshData &mesh) {
    bufferMeshPart(mesh.opaqueVertices, mesh.opaqueIndices, INTERLEAVED, INDEX);
    bufferTransparentVBOdata(mesh.transparentVertices, mesh.transparentIndices);
}

void Chunk::bufferMeshPart(
    const std::vector<glm::vec4> &vertices,
    const std::vector<GLuint> &indices,
    BufferType vertexBuffer,
    BufferType indexBuffer
    ) {
    indexCounts[indexBuffer] = static_cast<int>(indices.size());

    if (!bufGenerated[indexBuffer]) {
        generateBuffer(indexBuffer);
    }
    bindBuffer(indexBuffer);

    mp_context->glBufferData(
        GL_ELEMENT_ARRAY_BUFFER,
        indices.size() * sizeof(GLuint),
        indices.data(),
        GL_STATIC_DRAW
        );

    if (!bufGenerated[vertexBuffer]) {
        generateBuffer(vertexBuffer);
    }
    bindBuffer(vertexBuffer);

    mp_context->glBufferData(
        GL_ARRAY_BUFFER,
        vertices.size() * sizeof(glm::vec4),
        vertices.data(),
        GL_STATIC_DRAW
        );
}

void Chunk::bufferTransparentVBOdata(const std::vector<glm::vec4> &vertexData,
                                     const std::vector<GLuint> &indices) {
    m_transparentIndexCount = static_cast<int>(indices.size());
    if (m_transparentIBO == 0) mp_context->glGenBuffers(1, &m_transparentIBO);
    if (m_transparentVBO == 0) mp_context->glGenBuffers(1, &m_transparentVBO);
    bindTransparentBuffers();
    mp_context->glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                             indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);
    mp_context->glBufferData(GL_ARRAY_BUFFER,
                             vertexData.size() * sizeof(glm::vec4),
                             vertexData.data(), GL_STATIC_DRAW);
}

void Chunk::bindOpaqueBuffers() {
    bindBuffer(INDEX);
    bindBuffer(INTERLEAVED);
}

void Chunk::bindTransparentBuffers() {
    mp_context->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_transparentIBO);
    mp_context->glBindBuffer(GL_ARRAY_BUFFER, m_transparentVBO);
}

int Chunk::opaqueIndexCount() const { return indexCounts.at(INDEX); }
int Chunk::transparentIndexCount() const { return m_transparentIndexCount; }

void Chunk::destroyTransparentVBOdata() {
    if (m_transparentVBO != 0) mp_context->glDeleteBuffers(1, &m_transparentVBO);
    if (m_transparentIBO != 0) mp_context->glDeleteBuffers(1, &m_transparentIBO);
    m_transparentVBO = 0;
    m_transparentIBO = 0;
    m_transparentIndexCount = 0;
}

BlockType Chunk::getLocalBlockAt(unsigned int x, unsigned int y, unsigned int z) const {
    assert(x < 16 && y < 256 && z < 16);
    unsigned int idx = x + 16 * y + 16 * 256 * z;
    assert(idx < m_blocks.size());   // Optimized away when compiled in release mode
    return m_blocks[idx];
}

// Exists to get rid of compiler warnings about int -> unsigned int implicit conversion
BlockType Chunk::getLocalBlockAt(int x, int y, int z) const { return getLocalBlockAt(static_cast<unsigned int>(x), static_cast<unsigned int>(y), static_cast<unsigned int>(z)); }

void Chunk::setLocalBlockAt(unsigned int x, unsigned int y, unsigned int z, BlockType t) {
    assert(x < 16 && y < 256 && z < 16);
    unsigned int idx = x + 16 * y + 16 * 256 * z;
    assert(idx < m_blocks.size());   // Optimized away when compiled in release mode
    m_blocks[idx] = t;
    ++m_revision;
}

const static std::unordered_map<Direction, Direction, EnumHash> oppositeDirection{{XPOS, XNEG}, {XNEG, XPOS}, {YPOS, YNEG}, {YNEG, YPOS}, {ZPOS, ZNEG}, {ZNEG, ZPOS}};

void Chunk::linkNeighbor(uPtr<Chunk> &neighbor, Direction dir) {
    if (neighbor != nullptr) {
        this->m_neighbors[dir] = neighbor.get();
        neighbor->m_neighbors[oppositeDirection.at(dir)] = this;
    }
}