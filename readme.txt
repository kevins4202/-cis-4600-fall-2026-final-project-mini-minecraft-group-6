Belle Hsieh - Procedural Terrain

I implemented Perlin, FBM, and Worley noise following the lecture slides/recording using fbm(abs(Perlin)) for the jagged mountain biome and 1 - Worley for the rolling grassland hills. The two heights are blended with a LERP whose t value comes from large-grid Perlin noise passed through smoothstep(0.25, 0.75) (this is so most areas are fully one biome before transitioning). Each column is then filled with stone, dirt/grass, or stone/snow with water between y = 129 and 138. The hardest part for me was choosing noise values that made the terrain look natural. Each noise function outputs a different range so I had to measure and normalize each one before mapping it to block heights. Tuning the grid sizes took some trial and error so the terrain looked neither like static nor completely flat.

Kevin Song - Efficient Terrain Rendering and Chunking

I made Chunk inherit from Drawable so Terrain can render each chunk with one indexed draw call. I checked each filled block's six neighbors and generated only faces next to EMPTY blocks. Neighbor pointers let me check across chunk boundaries, removing hidden faces between chunks as well. I used a shared table of face corners and normals to keep face generation consistent across all six directions.

I stored each vertex's position, normal, and color consecutively in one interleaved VBO, with indices in a separate buffer. ShaderProgram::drawInterleaved reads these attributes using glVertexAttribPointer with the appropriate stride and offsets. I separated buildMeshData from bufferVBOdata, which accepts vertex and index vectors, so a background thread can generate blocks and meshes while the main thread handles input, physics, rendering, and OpenGL uploads.

For expansion, MyGL::tick calls Terrain::expandTerrain each frame. I use the player's XZ position to identify the surrounding nine zones, check hasChunkAt for missing chunks, and prioritize the smallest squared distance between a chunk's center and the player. This loads terrain ahead of the player while preserving existing chunks. My main challenges were lag when loading a bunch of new chunks, which pushed me towards the background thread solution, and keeping shared faces correct so that hidden faces don't render. I moved generation and meshing off the main thread, rebuild neighboring meshes when adding chunks, and reject background results if block revisions changed during loading so player edits are preserved.

Lucas Qu - Controllable Player Class with Simple Physics

For tick calls, I store a time delta and use this to update velocity and position independent of frames. I reset acceleration before processing inputs, apply exponential velocity damping, then integrate acceleration into velocity and velocity into displacement. For nonflight movement, I zero the Y components of the forward and right vectors and normalize them before calculating acceleration. I apply gravity separately and set upward velocity when jumping from a grounded state. For collision detection, I march rays through successive voxel boundaries and store the first intersection’s distance, block coordinates, and face normal in a struct called RayHit. I resolve X, Y, and Z movement separately by casting from points on the player’s collision volume and choosing the shortest permitted displacement. A collision clears that axis’s velocity, and a downward collision sets the "grounded" flag. Block interaction uses the same ray marcher with a three-unit ray from the camera, and placement adds the hit normal to the block coordinates and checks occupancy and overlap with the player’s bounding box. Mouse deltas are scaled into global-up yaw and local-right pitch, with pitch clamped and deltas cleared after processing.

For macOS specifically, I recenter with CGWarpMouseCursorPosition() while keeping cursor movement associated with mouse movement. This is because on some versions of Qt, the QCursor::setPos() method seems to not work as intended. I use this to keep the mouse from drifting off the screen while focused on the tab.

Milestone 2 - Multithreaded Terrain Loading (Kevin Song)

I check the 5 x 5 terrain generation zones around the player each tick, tracking pending and completed zones separately to avoid duplicate work. I use QRunnable jobs on separate QThreadPools for block generation and meshing. BlockTypeWorkers fill each zone's sixteen chunks and publish each finished chunk immediately, with nearby chunks generated first. VBOWorkers then build meshes from snapshots of those chunks and their neighbors.

Filled Chunk pointers and completed mesh results go into separate shared collections, each protected by its own mutex. Each mesh result contains four vectors: opaque vertices, opaque indices, transparent vertices, and transparent indices. After scheduling workers, the main thread receives completed chunks, connects their neighbors, schedules meshing, and uploads finished buffers using its OpenGL context. Opaque meshes are drawn before transparent meshes.

My main challenges were loading pauses and meshes becoming outdated during background work. I limited concurrent workers and uploads per frame to keep gameplay responsive. Revision checks reject meshes made stale by edits, and neighboring meshes are rebuilt when new chunks arrive to remove hidden faces. I also cached repeated noise calculations and skipped drawing chunks outside the camera's view.

Belle Hsieh - Caves and Swimming

I implemented 3D Perlin noise in noise.cpp following the lecture slides. A random3 hash maps each point to a pseudo-random gradient which I remapped to [-1, 1]. For any point, perlinNoise3D sums eight surflets with one per corner of its cell. Each is the dot product of that corner's gradient with the vector from the corner to the point and scaled by the quintic falloff along each axis. In generateColumn, I made it so that Y = 0 becomes bedrock and every block from Y = 1 to 128 samples the noise at its center. Wherever the noise is negative, the block is carved out as empty or lava below Y = 25 and everything else stays stone. I also added a check in the mouse handler so left-clicking bedrock does nothing.

For the player physics, Terrain::isSolidAt now treats water and lava as non-solid so they no longer block movement or the block-picking rays. Blocks can also be placed into liquids. Each physics step checks the blocks at the player's feet and mid-body. If either is a liquid, the movement is scaled to 2/3 speed and holding Space sets a constant upward swim velocity as outlined in the spec.

To make the tints, I used the FrameBuffer provided. The scene is rendered into its texture first and then drawn to a screen quad by a post-process shader. MyGL checks which block the camera's eye is in each frame and passes it to the shader which tints the view blue in water and red in lava with a slight animated wobble.

The hardest part for me was tuning the noise scale so caves formed connected tunnels instead of scattered pockets. Getting the framebuffer to work on macOS was also a bit of a challenge. I had to rebind QOpenGLWidget's own framebuffer instead of 0 and size the depth buffer for Retina displays.

Lucas Qu - Texturing and Texture Animation

I adapted the texture-loading code from Homework 5 to load the texture atlas using QImage, convert it to RGBA, flip it vertically, and upload it to the GPU. I bound the texture to a texture unit and connected it to a sampler2D in the Lambert fragment shader. I created a lookup table for the atlas’s 16 x 16 grid and assigned UV coordinates based on each block’s type and face direction, so grass uses different textures for its top, sides, and bottom.

I extended the interleaved vertex data with UV coordinates, an animation flag, and the width of the animation strip, then updated ShaderProgram to read these attributes with the correct stride and offsets. I passed elapsed time to the fragment shader and used it to continuously scroll water and lava UVs across their repeated texture strips. The offsets wrap within those strips, while other block textures remain stationary. Texture colors are shaded using Lambert lighting, with the texture’s alpha preserved. For transparency, I enabled alpha blending and integrated the texture data with the separate opaque and transparent meshes, drawing opaque blocks before water and ice. I also updated face generation so opaque surfaces next to transparent blocks remain visible through them, while internal faces between adjacent water blocks are omitted.

My main challenges were keeping the vertex layout consistent between the CPU and shaders, handling the atlas’s flipped Y coordinates, and making transparency work without hiding the terrain beneath water.

Milestone 3

Assignment rubric
https://www.cis.upenn.edu/~cis4600/26fa/hw/hwMM03/mini_minecraft_03.html

Kevin Song - Inventory and onscreen GUI (main)
             Day and night cycle (extra credit)

The target block outline is part of the block interaction work.

I store the inventory in Inventory::m_slots, a std::array<Stack, 36>.
Each Stack contains a BlockType and an integer count. Indices 0 through 8
form the hotbar and indices 9 through 35 form the three storage rows.
m_selectedSlot stores the active hotbar index. Number keys call
Inventory::selectSlot, and MyGL::wheelEvent accumulates wheel deltas in
m_hotbarWheelDelta. Every 120 angle units moves the selection one slot through
Inventory::cycleSlots, which wraps modulo nine. Pressing I toggles the
storage panel and releases or recaptures the cursor.

InventoryWidget draws the hotbar and storage as a QWidget over the game.
slotRect provides the same rectangles for QPainter and mouse hit detection.
I crop top and side tiles from the 16-by-16 atlas with QImage::copy and store
them in two std::array<QPixmap, Inventory::TYPES.size()> members. To draw
a block icon, QTransform::quadToQuad maps each square tile onto a face of the
cube and QPainter::drawPixmap draws the transformed tile. Darker side faces
give the icon depth, and nearest-neighbor scaling keeps the texels sharp.
InventoryWidget::mousePressEvent stores the first clicked stack index in
m_moveSource and passes it and the destination to Inventory::moveStack.
Matching stacks transfer up to the 64-block limit, leaving any remainder
in the source. Other moves use std::swap on the two Stack records.

MyGL::mousePressEvent uses Player::getTargetBlock to find the targeted cell.
A left click reads the block and its attached redstone components before
Terrain::setGlobalBlockAt writes EMPTY and removes the attachments.
Inventory::collect maps powered and mounted components to base item types
with inventoryBlockType, then looks for a matching stack under 64 or the
first empty slot. The block is removed even when all slots are occupied,
and any overflow is discarded. For placement, the candidate cell is
RayHit::block + RayHit::normal. orientedRedstone uses the face normal to
choose a mount. Terrain::canPlaceBlockAt validates the destination and
support, and Player::overlapsBlock keeps solid blocks out of the player
volume. I call Inventory::consumeSelected after writing the block to terrain.
It resets the Stack when the count reaches zero. Terrain marks the edited
chunk and any affected neighbors for remeshing.

The target outline uses the same three-block ray. Terrain::gridMarch traverses
cells from the camera along the view direction and returns a RayHit with the
block coordinates, face normal, and hit distance. BlockOutline::createVBOdata
defines eight corner positions and eight dark colors in separate
std::array<glm::vec4, 8> arrays, plus 24 indices in a std::array<GLuint, 24>.
Drawable generates and binds the buffers, and glBufferData uploads positions
and colors to GL_ARRAY_BUFFER and the edge pairs to GL_ELEMENT_ARRAY_BUFFER
with GL_STATIC_DRAW. For each target, I build u_Model from the block position
and the selection bounds returned by RedstoneShape::bounds. ShaderProgram::draw
sets four-float position and color attributes with glVertexAttribPointer and
draws the 12 edges with glDrawElements(GL_LINES, 24, GL_UNSIGNED_INT, 0).
The local corners extend from -0.002 to 1.002 to keep the lines off the block
faces. I leave depth testing enabled so terrain hides occluded edges and call
glDepthMask(GL_FALSE) during the draw to preserve the scene depth buffer.

MyGL::tick calls m_dayClock.restart() and passes the elapsed seconds to
DayNightCycle::advance. DayNightCycle stores a double phase in [0, 1) for the
600-second cycle and a bool for pause state. N calls nextPhase to step between
sunrise, noon, sunset, and midnight. P calls togglePaused. DayNightCycle::state
converts phase to an angle and uses sine and cosine to build a normalized sun
direction. It smoothsteps between neighboring entries in a std::array<Key, 9>
and mixes their horizon and zenith RGB values. Each Key stores the phase and
the two glm::vec3 colors. The first and last keys share a palette so the
transition back to sunrise is continuous.

MyGL::paintGL gets one DayNightState per frame. renderSky sets the sun
direction, palette, and daylight and twilight weights on m_progSky. The
terrain program receives the same sun direction along with its direct and
ambient RGB values through ShaderProgram::setUnifVec3, which calls
glUniform3fv. In lambert.frag.glsl, the diffuse weight is the dot product of
the normalized surface normal and sun direction clamped at zero. I multiply
the direct-light RGB by that weight, add ambient RGB, and multiply the
resulting light by the sampled texture RGB. The sun's elevation controls
the strength and warmth of the direct term, and blue ambient light remains
after sunset. The horizon palette also supplies the terrain fog color.

The sky pass draws m_screenQuad as two indexed triangles. The vertex shader
turns the clip-space XY of the quad into UV coordinates. In sky.frag.glsl,
I transform vec4(2 * UV - 1, 1, 1) with u_InvViewProj, divide XYZ by W,
subtract u_Eye, and normalize to get a world-space view ray. The ray's Y
component controls the horizon-to-zenith gradient. I use the ray's dot
product with the sun direction and angular thresholds to draw the sun disk.
A separate glow uses the same dot product. Near sunrise and sunset, the
orange band is strongest near the horizon and toward the sun's horizontal
direction. The moon disk uses the negative sun direction.

The offscreen scene framebuffer holds a color texture at GL_COLOR_ATTACHMENT0
and a depth renderbuffer at GL_DEPTH_ATTACHMENT. I draw the sky first with
glDisable(GL_DEPTH_TEST) and glDepthMask(GL_FALSE), then restore both states
for opaque terrain. The transparent terrain pass and the outline draw against
that depth buffer with depth writes disabled. After drawing the scene,
MyGL binds QOpenGLWidget::defaultFramebufferObject() with glBindFramebuffer.
The post-process shader samples the scene color texture on texture unit 0
and draws the quad again, applying the water or lava effect to the sky
and terrain together.

Lucas Qu - Redstone circuits with a basic lamp circuit and levers (main)
           Distance fog, post-process camera overlay in liquids, and sound
           with wind and footsteps (extra credit)

I implemented redstone wire, levers, torches, and lamps using the existing texture atlas. Levers toggle between powered and unpowered states, while torches invert the signal applied to the block they are attached to. This allows circuits to represent logic gates such as NOT, OR, NOR, and AND. Wire carries a signal strength from 0 to 15, decreasing by one for each connection. It connects across chunk boundaries and up or down one-block steps when there is enough clearance.

I use a multi-source breadth-first traversal to propagate power from active components, keeping the strongest signal that reaches each wire. I distinguish between strong and weak block power so a powered support can disable an attached torch without feeding power back into its own input wire. Torch changes are applied together on 0.1-second circuit ticks. Handling feedback was particularly important because repeatedly updating torches until the circuit stopped changing could hang the game when the circuit forms a clock.

For rendering, I added small lever and torch models with mounting orientations, a lever handle that changes position when toggled, and different appearances for powered and unpowered components. Wire geometry follows its connections, including vertical segments on steps. I encoded power and orientation in the block types so the existing mesh snapshots include the complete component state.

I also added the components to the inventory and updated placement, targeting, and breaking. Components use smaller selection bounds and do not block player movement. Removing a supporting block collects its attached components as well. I tested signal decay, disconnected circuits, mounting states, feedback clocks, and basic logic-gate truth tables with standalone tests.

Distance Fog, Post-process Camera Overlay, and Sound

I implemented distance fog by passing linear camera depth from the vertex shader to the terrain fragment shader. I use smoothstep to blend the shaded terrain color into the fog color, starting at 32 blocks and reaching full strength at 96 blocks. The fog color follows the existing day/night cycle’s horizon color so distant terrain blends with the sky throughout the day. I preserve texture alpha so transparent blocks still render correctly.

For the camera overlay, I extended the existing framebuffer post-process pass. I combine four octaves of smooth value noise and animate the sampling coordinates over time to distort the rendered scene. Water uses gentler distortion, blue-green coloration, and slight offsets between color channels to suggest refraction. Lava uses slower, stronger distortion with orange-red coloration and animated brightness. The effect depends on the block containing the camera, so standing in shallow water does not activate the underwater overlay until the camera is submerged.

I added a SoundManager using QSoundEffect with bundled WAV files for footsteps, wind, water, and lava. Footsteps alternate between two variants and use different sounds for soft surfaces and stone-like blocks. Their timing depends on the horizontal distance the player actually moves after collision handling. Nearby water and lava sounds fade with distance, while wind plays in exposed locations. I scan nearby blocks four times per second and smoothly interpolate volume between updates. Pressing M toggles sound, and opening the inventory or switching windows suspends playback.

The main implementation issues were preventing distortion from stretching the screen edges and keeping footsteps synchronized with movement. I fade distortion near the borders and clamp texture coordinates to valid texel centers. For footsteps, I check grounded, flight, and liquid states so jumping, swimming, flying, or pushing against a wall does not trigger walking sounds.

Belle Hsieh - Grassland, desert, mountain, and frozen peak biomes (main)
              Water movement with waves (extra credit)
              Caves and swimming (earlier milestones)

I added a desert biome and a frozen peaks biome. To decide where they go, I added a second large-grid Perlin noise map for temperature and offset it so it doesn't line up with the existing biome map. Hot areas blend toward desert and cold areas blend toward frozen peaks using smoothstep. The grassland and desert heights are blended by temperature, the mountain and frozen peak heights are blended by temperature, and then those two are blended by the original biome value. This way all four biomes transition smoothly into each other.

The desert uses low-amplitude Perlin noise so it stays mostly flat with small dunes. Its columns are sand on top with sandstone underneath and I scattered cacti on the sand using the random2 hash. The frozen peaks use fbm(abs(Perlin)) like the mountains, but I raised the noise to a power so the peaks are sharper and the valleys are flatter. These columns are capped with snow and any water in them freezes into ice. I also added a small random offset per column so the borders between biomes aren't perfectly smooth lines.

The hardest part for me was tuning the temperature thresholds. Perlin noise mapped to [0, 1] mostly stays around 0.5, so I had to set the thresholds close to the middle for the new biomes to actually show up. My first version of the frozen peaks also had cliffs that were way too steep so I made the grid size larger to match the mountains.

Water Waves

I made it so that the mesher marks the top vertices of any water block with air above it using the existing animation attribute. In the vertex shader, these vertices move up and down based on a sum of three sine waves going in different directions over time. The waves only move the surface down so the water never goes above its block and since neighboring blocks share corners the surface stays connected.

For the normals, I took the derivative of the wave function in X and Z and used it in the fragment shader to get the normal for each pixel. This makes the lighting change with the waves. I also added a Blinn-Phong highlight to the water so the normals are easier to see. The highlight uses the sun color so it fades at night and the fog is applied after it so far away water still blends into the sky.

The hardest part for me was keeping the wave function the same in both shaders since any mismatch made the lighting not line up with the surface. I also had to merge my lighting with the day/night and fog changes that were made to the same shader.
