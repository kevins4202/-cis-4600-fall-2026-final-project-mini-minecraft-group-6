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

Belle Hsieh - Caves

I implemented 3D Perlin noise in noise.cpp following the lecture slides. A random3 hash maps each point to a pseudo-random gradient which I remapped to [-1, 1]. For any point, perlinNoise3D sums eight surflets with one per corner of its cell. Each is the dot product of that corner's gradient with the vector from the corner to the point and scaled by the quintic falloff along each axis. In generateColumn, I made it so that Y = 0 becomes bedrock and every block from Y = 1 to 128 samples the noise at its center. Wherever the noise is negative, the block is carved out as empty or lava below Y = 25 and everything else stays stone. I also added a check in the mouse handler so left-clicking bedrock does nothing.

For the player physics, Terrain::isSolidAt now treats water and lava as non-solid so they no longer block movement or the block-picking rays. Blocks can also be placed into liquids. Each physics step checks the blocks at the player's feet and mid-body. If either is a liquid, the movement is scaled to 2/3 speed and holding Space sets a constant upward swim velocity as outlined in the spec.

To make the tints, I used the FrameBuffer provided. The scene is rendered into its texture first and then drawn to a screen quad by a post-process shader. MyGL checks which block the camera's eye is in each frame and passes it to the shader which tints the view blue in water and red in lava with a slight animated wobble.

The hardest part for me was tuning the noise scale so caves formed connected tunnels instead of scattered pockets. Getting the framebuffer to work on macOS was also a bit of a challenge. I had to rebind QOpenGLWidget's own framebuffer instead of 0 and size the depth buffer for Retina displays.

Lucas Qu - Texturing and Texture Animation

I adapted the texture-loading code from Homework 5 to load the texture atlas using QImage, convert it to RGBA, flip it vertically, and upload it to the GPU. I bound the texture to a texture unit and connected it to a sampler2D in the Lambert fragment shader. I created a lookup table for the atlas’s 16 x 16 grid and assigned UV coordinates based on each block’s type and face direction, so grass uses different textures for its top, sides, and bottom.

I extended the interleaved vertex data with UV coordinates, an animation flag, and the width of the animation strip, then updated ShaderProgram to read these attributes with the correct stride and offsets. I passed elapsed time to the fragment shader and used it to continuously scroll water and lava UVs across their repeated texture strips. The offsets wrap within those strips, while other block textures remain stationary. Texture colors are shaded using Lambert lighting, with the texture’s alpha preserved. For transparency, I enabled alpha blending and integrated the texture data with the separate opaque and transparent meshes, drawing opaque blocks before water and ice. I also updated face generation so opaque surfaces next to transparent blocks remain visible through them, while internal faces between adjacent water blocks are omitted.

My main challenges were keeping the vertex layout consistent between the CPU and shaders, handling the atlas’s flipped Y coordinates, and making transparency work without hiding the terrain beneath water.

Milestone 3 - Inventory GUI and Block Collection (Kevin Song)

A Minecraft-style nine-slot hotbar stays visible at the bottom of the screen, showing
textured block cubes, item counts, and a raised border around the selected slot.
Press I to open three rows of storage (27 slots) above the hotbar. Click a
stack, then a destination slot to move it, merge matching stacks, or swap
unlike stacks. Right-click cancels a pending move; closing inventory also
cancels without removing any items. Grass, dirt, stone, snow, and ice are supported. Keys 1-9 directly select a slot and the scroll wheel cycles slots
in either direction, wrapping at the ends, without opening inventory. Slots
1-5 start with the five supported block types; slots 6-9 start empty and can
hold stacks moved from elsewhere in the inventory. Empty slots cannot place blocks. The selected block's name appears above the row. I or Esc returns
to gameplay. Esc still quits when the inventory is closed.

Each supported block starts with 16 items. Stacks hold up to 64 blocks.
Collection tops up existing stacks, then fills empty hotbar and storage slots.
If inventory is full, breaking is refused so blocks are not lost. Left-clicking a breakable solid block
removes it and adds one of that exact type. Right-clicking places the selected
block only when the selected hotbar stack has items. Blocks in storage must
be moved into the hotbar before placement. One item is deducted only after placement
passes the existing ray, loaded-chunk, occupancy, and player-overlap checks and
the terrain edit succeeds. Bedrock cannot be collected; water and lava remain
outside this solid-block inventory. Counts are session-only and are not saved.

Inventory owns the supported block list, counts, and selection. InventoryWidget
uses Qt painting and icons cropped from the existing texture atlas, so the UI
needs no new OpenGL shader or vertex layout. MyGL connects input and terrain
edits to the inventory. Opening the panel clears held keys and mouse deltas,
pauses player physics, reveals the cursor, and hides the crosshair. The overlay
captures mouse events across the whole game view to prevent accidental world
edits. Closing it restores camera control without changing flight mode. Terrain
streaming and rendering continue while the panel is open.

Verification targets: tests/inventory.pro checks inventory accounting, invalid
types, and GUI slot clicks. tests/inventory_world.pro exercises the actual MyGL
break/place and keyboard handlers, including empty inventory, missed rays,
player overlap, bedrock, and menu input blocking. The latter uses Clang/GCC's
-fno-access-control only in the test build to inspect private state without
adding test hooks to the production API. Build either with qmake and make in a
separate build directory. The GUI-only test supports QT_QPA_PLATFORM=offscreen;
the world test requires an OpenGL 3.2 core context.


Target Block Outline (Kevin Song)

The block under the crosshair is outlined with a dark wireframe when it is
within the existing three-block interaction reach. The outline uses the same
Player::getTargetBlock ray as block breaking and placement and is hidden while
inventory is open, when nothing is in reach, and for unloaded chunks. Bedrock
can be targeted but remains unbreakable. Water and lava are skipped by the
existing interaction ray. A reusable GL_LINES cube is uploaded once and
translated to the target block each frame. Its edges extend 0.002 blocks beyond
the faces to avoid flickering. It uses the existing flat-color shader, retains
depth testing so terrain occludes it, and renders into the scene framebuffer
before the liquid post-process pass.


Milestone 3 - Day and Night Cycle (Kevin Song)

The sky and terrain lighting follow a ten-minute cycle, starting in the morning.
N jumps to the next major phase (noon, sunset, midnight, sunrise), and P pauses
or resumes time. Phase stepping also works while paused. The cycle continues
while inventory is open, but the inventory captures gameplay keys.

DayNightCycle uses a normalized phase and a monotonic elapsed timer independent
of physics and fluid animation. It derives one sun direction, direct-light
color, ambient-light color, and sky palette shared by both rendering passes.
Sunrise and sunset have different palettes, smoothly interpolated between
explicit time intervals, including the wrap back to sunrise. Direct sunlight
fades to zero as the sun goes below the horizon; dim blue ambient illumination
keeps night terrain navigable. Lighting remains directional Lambert lighting
without shadow maps, so this does not add terrain-cast shadows.

The procedural sky is generated in sky.frag.glsl. It unprojects screen pixels
through the inverse camera view-projection matrix and subtracts the camera eye
to recover world-space viewing rays. A horizon/zenith gradient changes over
time. Orange twilight is concentrated around the sun's horizon direction,
while the opposite sky stays dusky. The sun moves overhead and sets, and a
subdued moon appears opposite it at night. This shader is written for this
project and does not use the Piazza sky example.

MyGL draws the sky into the scene framebuffer before terrain, with depth writes
disabled, then restores terrain depth testing and writing. The existing liquid
post-process pass affects the sky and terrain together. ShaderProgram supplies
default daylight uniforms for existing standalone terrain rendering tools.

Verification: tests/daynight.pro checks clock timing, pausing, phase stepping,
wrap continuity, below-horizon sunlight, shader linking, and rendered day/night
brightness. It renders four phase previews, tests the localized dawn glow, moon,
camera translation, terrain visibility, and water/lava post-processing. The
existing inventory_world test also checks N/P through the actual game handlers
and reruns inventory, hotbar, outline, and depth-occlusion checks.

Lucas Qu - Redstone Circuits

I implemented redstone wire, levers, torches, and lamps using the existing texture atlas. Levers toggle between powered and unpowered states, while torches invert the signal applied to the block they are attached to. This allows circuits to represent logic gates such as NOT, OR, NOR, and AND. Wire carries a signal strength from 0 to 15, decreasing by one for each connection. It connects across chunk boundaries and up or down one-block steps when there is enough clearance.

I use a multi-source breadth-first traversal to propagate power from active components, keeping the strongest signal that reaches each wire. I distinguish between strong and weak block power so a powered support can disable an attached torch without feeding power back into its own input wire. Torch changes are applied together on 0.1-second circuit ticks. Handling feedback was particularly important because repeatedly updating torches until the circuit stopped changing could hang the game when the circuit forms a clock.

For rendering, I added small lever and torch models with mounting orientations, a lever handle that changes position when toggled, and different appearances for powered and unpowered components. Wire geometry follows its connections, including vertical segments on steps. I encoded power and orientation in the block types so the existing mesh snapshots include the complete component state.

I also added the components to the inventory and updated placement, targeting, and breaking. Components use smaller selection bounds and do not block player movement. Removing a supporting block collects its attached components as well. I tested signal decay, disconnected circuits, mounting states, feedback clocks, and basic logic-gate truth tables with standalone tests.

Lucas Qu - Distance Fog, Post-process Camera Overlay, and Sound

I implemented distance fog by passing linear camera depth from the vertex shader to the terrain fragment shader. I use smoothstep to blend the shaded terrain color into the fog color, starting at 32 blocks and reaching full strength at 96 blocks. The fog color follows the existing day/night cycle’s horizon color so distant terrain blends with the sky throughout the day. I preserve texture alpha so transparent blocks still render correctly.

For the camera overlay, I extended the existing framebuffer post-process pass. I combine four octaves of smooth value noise and animate the sampling coordinates over time to distort the rendered scene. Water uses gentler distortion, blue-green coloration, and slight offsets between color channels to suggest refraction. Lava uses slower, stronger distortion with orange-red coloration and animated brightness. The effect depends on the block containing the camera, so standing in shallow water does not activate the underwater overlay until the camera is submerged.

I added a SoundManager using QSoundEffect with bundled WAV files for footsteps, wind, water, and lava. Footsteps alternate between two variants and use different sounds for soft surfaces and stone-like blocks. Their timing depends on the horizontal distance the player actually moves after collision handling. Nearby water and lava sounds fade with distance, while wind plays in exposed locations. I scan nearby blocks four times per second and smoothly interpolate volume between updates. Pressing M toggles sound, and opening the inventory or switching windows suspends playback.

The main implementation issues were preventing distortion from stretching the screen edges and keeping footsteps synchronized with movement. I fade distortion near the borders and clamp texture coordinates to valid texel centers. For footsteps, I check grounded, flight, and liquid states so jumping, swimming, flying, or pushing against a wall does not trigger walking sounds.
