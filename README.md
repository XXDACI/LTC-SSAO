**English** | [简体中文](README-cn.md)

# LTC + SSAO

A real-time OpenGL renderer that grew out of a CS5610 final project. It focuses on two things.

- **[LTC area lights](#ltc-area-lights)**: lights with a real shape and size that light the floor and the model. Shadows get softer as the light gets bigger. Up to four lights.
- **[SSAO](#ssao)**: stores the surface of every pixel in a G-Buffer, then finds the creases and corners that ambient light can hardly reach and darkens them.

![An orange light and a blue light, on their own and together](Docs/Phase15/lights.jpg)

Model import, object placement, the camera and the panels are shared by both parts. See [Editor and scene](#editor-and-scene).

## Download and run

You need 64-bit Windows and a graphics driver that supports GLSL 3.30 and the OpenGL compatibility profile.

1. Install Visual Studio 2026 with the **Desktop development with C++** workload. It includes MSVC v145 and the Windows SDK. All other libraries are in the repository.
2. On the GitHub page, choose **Code → Download ZIP** and extract the whole archive.
3. Open `LTC_SSAO.slnx`, select **Release** and **x64**, and press **Ctrl + F5**. To debug, select Debug and press F5.
4. In the program, choose **Scene → Model demo**. Hold the right mouse button in the viewport to look around, and move with W A S D.

You can also build and run from the command line. Open Developer PowerShell in the project folder and run:

```powershell
msbuild .\LTC_SSAO.slnx /p:Platform=x64 /p:Configuration=Release
Push-Location .\build\x64\Release
.\LTC_SSAO.exe
Pop-Location
```

Every build copies the shaders and assets next to the executable. Edit the shaders in the project, not the copies under `build`.

## LTC area lights

The light that reaches a surface from an area light is the sum over every point of the light. LTC (Linearly Transformed Cosines) computes this sum directly. It needs no random samples on the light, so there is no random noise. Shadows are computed separately with depth maps.

### How LTC works

**The problem.** The light reflected at a point is an integral over the whole light P:

```math
L = \int_{P} f(\omega_v, \omega_l)\,\cos\theta_l \; d\omega_l
```

Here f is a reflection model such as GGX, and this integral has no simple closed form. Random sampling works, but it is noisy and slower.

**The idea.** The integral of a cosine lobe over a polygon does have a closed form. LTC uses a 3×3 matrix M to stretch and squash the cosine lobe until it looks like GGX. Transforming the corners of the light by the inverse of M turns the hard integral into the easy one:

```math
\int_{P} D(\omega)\,d\omega = \int_{M^{-1}P} D_{\cos}(\omega)\,d\omega
```

The right side only takes one walk around the edges of the polygon. Each edge adds its angle times the z component of its normal:

```math
E = \frac{1}{2\pi}\sum_{i} \theta_i \, \left(\frac{v_i \times v_{i+1}}{\lVert v_i \times v_{i+1} \rVert}\right)_{z}
```

**Steps for one pixel**

```mermaid
flowchart LR
  A[Corners of<br/>the light] --> B[Move to the<br/>surface frame]
  B --> C[Clip what is<br/>below the surface]
  C --> D[Diffuse<br/>integrate edges]
  C --> E[Specular<br/>apply inverse M]
  E --> F[Clip again<br/>integrate edges]
  F --> G[Scale by magnitude<br/>and Fresnel]
  D --> H[Apply shadow<br/>and add]
  G --> H
```

| Topic | What it does | Code |
| --- | --- | --- |
| Lookup | Reads the matrix from a 64×64 table by roughness and view angle. A second table holds the specular magnitude and the Fresnel term | `Shade` |
| Clipping | Cuts off the part of the polygon below the surface, which gives no light. Each cut adds at most one corner | `ClipAbove` |
| Edge integral | Uses `atan(s, dot)` instead of `acos` for the angle, which stays stable for very small and very wide angles | `IntegrateEdge` |
| Star light | A star is not convex and cannot be clipped directly, so it is split into five convex quads | `LTC_Evaluate` |
| Speed | Clips the corners in place in one global array instead of copying them between functions. The image is identical, byte for byte | `poly` |
| Energy | Whatever the specular part takes is removed from the diffuse part, so a surface does not reflect more than it receives | `Shade` |

The code is in `Shaders/LTC/light.glsl`.

### Light shapes and rotation

![Rectangle, disk, ellipse, triangle, regular polygon and star](Docs/Phase7/shapes.png)

Pick a shape in **Area Light → Shape**. The sliders below set its size and angles. The disk and the ellipse are 32-sided polygons, and the back of a light is dark. **Scene → Star demo** shows the star right away.

![Lights on top, floor below. From left to right: start, roll, combined rotation, reset with higher roughness](Docs/Phase7/rotation.png)

*Lights on top, floor below. From left to right: start, roll, combined rotation, reset with higher roughness.*

### Moving light

**Play sweep** moves the light left and right around its current position, 8 seconds per cycle. Drag **Cycle** to stop it anywhere.

| Left | Center | Right |
| --- | --- | --- |
| ![Left](Docs/left.png) | ![Center](Docs/center.png) | ![Right](Docs/right.png) |

### Multiple lights

Up to four lights, each with its own shadow.

![Move, rotate, scale, then duplicate a light and drag the copy away](Docs/Phase15/handles.jpg)

- **Add light** adds one, **Duplicate** copies the selected one, **Delete light** removes it. The checkbox at the start of a row turns the light on or off.
- Double-click a row to rename the light, for example to `Key light`. Enter or a click elsewhere keeps the name, **Esc** cancels, and an empty box brings back the number. Presets keep the names. Letters, digits and symbols only, no Chinese.
- Click a light in the viewport to select it. The handles work the same way as for [models](#place-a-model-in-the-viewport).
- **Warm / cool** and **Orange / blue** place two ready-made lights on both sides of the model.

![Warm / cool on the left, Orange / blue on the right](Docs/Phase15/pairs.jpg)

**How it works.** Light simply adds up, so the scene is lit once per light and the results are blended together. Ambient light is only added in the first pass, so dark areas do not get brighter with more lights. Each light has its own set of depth maps, and only a light that changed is redrawn.

**Timing.** RTX 5090 laptop GPU, 1920×1080, scene rendering only. The first light uses 32 shadow points, the others 16.

| Lights | Teapot | Vase | Vase, always turning | Depth map memory |
| --- | --- | --- | --- | --- |
| 1 | 2.7 ms | 2.9 ms | 5.5 ms | 128 MiB |
| 2 | 5.3 ms | 4.8 ms | 8.5 ms | 192 MiB |
| 3 | 6.0 ms | 6.8 ms | 11.1 ms | 256 MiB |
| 4 | 7.7 ms | 9.3 ms | 13.2 ms | 320 MiB |

### Soft shadows

![1 shadow point on the left, 32 on the right](Docs/Phase19/soft.png)

*1 shadow point on the left, 32 on the right.*

Load a model and shadows are on by default. The bigger the light, the softer the shadow. Shadows are sharp near the object and fade with distance.

![A small light on the left, a large one on the right](Docs/Phase19/size.png)

*A small light on the left, a large one on the right.*

- **Area Light → Shadow points** sets how many points on the light are used, from 1 to 64. The first light starts at 32. More points are more accurate and slower.
- **Shadows & AO** has the shadow switch and the bias. Too little bias causes stripes, too much separates the shadow from the object.

#### How the shadows work

LTC assumes that nothing stands between the light and the surface. The visible part of the light is therefore computed separately and multiplied with the LTC result.

1. **Place points on the light.** They follow a sunflower spiral: the golden ratio picks the direction, and a square root picks the distance from the center. This keeps them equally dense everywhere, for all six shapes (`AreaLight::SurfacePoints`).
2. **Draw a depth map from each point.** The maps live in one texture array with 32-bit depth, and the view is fitted to the bounding sphere of the model. One point uses 2048², more points use 1024² each. Nothing is redrawn while the light, the model and the point count stay the same, so moving the camera adds no cost here (`Renderer::DrawShadowMaps`).
3. **Search for blockers.** Each point stands for a small piece of the light. Eight lookups give the average distance of what blocks it.
4. **Compute the width of the soft edge.** Similar triangles, as in PCSS. The farther the blocker is from the surface, the wider the edge:

```math
w_{\text{edge}} = w_{\text{patch}} \cdot \frac{d_{\text{surface}\to\text{blocker}}}{d_{\text{blocker}\to\text{light}}}
```

5. **Filter with PCF.** Average 16 lookups over that width. The soft edge of each point reaches the shadow of the next one, so no layers show (`PatchVisibility`).
6. **Weight by brightness.** Parts of the light contribute differently to diffuse and specular, so each gets its own visible fraction, which is multiplied with the matching LTC term (`SoftShadow`).
7. **Skip pixels that cannot be in shadow.** The light and the model are each wrapped in a sphere. If no line between a pixel and the light can touch the model, the pixel is fully lit (`MayBeShadowed`).

The code is in `Shaders/LTC/shadow.glsl`.

![Before, after, and a reference with 800 points](Docs/Phase19/blend.png)

*Left: before, with overlapping hard edges. Middle: now, with a soft edge for every point. Right: reference with 800 points.*

#### Artifacts that were fixed

**Jagged contact shadows.** Where an object touches the floor, the soft edge is narrower than one texel of the depth map, and the texels showed up as teeth. Edges narrower than 3 texels are now widened by spreading the lookups across the depth map (`MIN_WIDTH`).

![Before on top, after in the middle, reference with 512 points at the bottom](Docs/Phase19/foot.png)

**Black blocks at the shadow terminator.** Shadows used to be tested against the flat triangles, which left black blocks where light turns into shade. The model now uses the same smooth normals for shadows as for lighting.

![Before, after, and with shadows off](Docs/Phase19/smooth.png)

*Left: before. Middle: after. Right: shadows off.*

#### Shadow timing

RTX 5090 laptop GPU, 1920×1080, one light, 32 shadow points, scene rendering only. Clipping the LTC polygon in place in a global array made these scenes 5 to 7 times faster without changing the image. The two vase rows were measured before its mesh was refined, so they are somewhat slower now.

| Scene | Before | After | FPS |
|---|---|---|---|
| Teapot | 17.2 ms | 2.4 ms | 58 → 418 |
| Vase with a large light nearby | 34.0 ms | 5.9 ms | 29 → 171 |
| Same, close to the shadow | 54.9 ms | 10.2 ms | 18 → 98 |

### Floor materials and parallax

![Paving stone floor](Docs/Phase5/demo.png)

**Scene → Floor demo** shows the paving stones up close. **Floor Material → Surface** switches between wood, tiles, concrete, metal and more. All six maps (base color, normal, roughness, metallic, AO, height) can be replaced with your own.

| Flat | With normal map | With parallax |
| --- | --- | --- |
| ![Flat](Docs/Phase5/flat.png) | ![Normal map](Docs/Phase5/normal.png) | ![Parallax](Docs/Phase5/stone.png) |

- **Normal map**: changes the direction each pixel faces, so a flat surface looks bumpy.
- **Parallax occlusion mapping (POM)**: steps along the view ray through the height map until it hits the surface, so the gaps shift as you move. It only moves the texture and does not change the geometry or the outline.

### Fresnel and energy balance

The more grazing the view, the stronger the reflection. This is the Fresnel effect.

| Off | On |
| --- | --- |
| ![Off](Docs/Phase6/fresnelOff.png) | ![On](Docs/Phase6/fresnelOn.png) |

The specular share comes from a table. R and G are two precomputed values, and C is the fraction of the specular lobe above the surface. The diffuse part loses what the specular part takes:

```math
k_S = F_0 R + (1 - F_0)\,G
```

```math
k_D = \text{base} \cdot (1 - \text{metallic}) \cdot (1 - k_S\,C)
```

**Distant reflections.** For a rough wooden floor seen from far away at a low angle, one LTC lobe is not accurate enough. A second lobe, fitted to the Fresnel term, is mixed in.

![Wooden floor from the same camera positions](Docs/Phase6.1/wood-comparison.png)

*Off on the left, on on the right. The camera moves farther away from top to bottom.*

## SSAO

Plain ambient light is equally bright everywhere, so creases look flat and objects seem to float. SSAO (Screen Space Ambient Occlusion) uses only the depth and normals already on screen to estimate how closed in each pixel is, and darkens the ambient light there.

### One frame

```mermaid
flowchart LR
  A[Depth maps<br/>of each light] --> B[G-Buffer<br/>store surfaces]
  B --> C[SSAO<br/>32 samples]
  C --> D[Blur<br/>along x]
  D --> E[Blur<br/>along y]
  E --> F[Full-screen lighting<br/>once per light]
  F --> G[Draw the<br/>lights]
  G --> H[HDR<br/>post processing]
```

SSAO needs the position and normal of every pixel, so the G-Buffer comes first. The lights are blended together. Ambient light is only added in the pass of the first light, and SSAO only applies there.

### G-Buffer and deferred rendering

![Color, normals, depth and the lit image](Docs/Phase12/gbuffer.jpg)

*Top left: color. Top right: normals. Bottom left: depth. Bottom right: the lit image.*

Forward rendering lights every pixel as soon as it is drawn. The floor behind the vase was lit too, and then covered. Deferred rendering takes two passes: the first stores what is in front at each pixel, the second lights each pixel once. The image stays the same, and a close view of the vase is two to three times faster.

**View → Deferred rendering** switches back to forward rendering for comparison. Forward has no SSAO. Otherwise the images are nearly identical.

**What each pixel stores.** 16 bytes in total.

| Buffer | Format | Content |
|---|---|---|
| Base | SRGB8_ALPHA8 | Color, metallic |
| Normal | RG16 | World-space normal, octahedral encoding |
| Material | RGB10_A2 | Roughness, AO, square root of F0, ID (0 background, 1 floor, 2 model) |
| Depth | DEPTH24 | Depth, also used to recover the position |

**How it stays small**

- **No position.** It is recovered from the depth, which saves a whole texture.
- **Two numbers per normal.** The sphere is folded onto an octahedron and flattened into a square, so two 16-bit values are enough.
- **Square root of F0.** Common F0 values are small, and the square root gives them finer steps.
- **A 2-bit ID.** It shares a texture with roughness, AO and F0.

**Timing.** RTX 5090 laptop GPU, 1920×1080, 32 shadow points, scene rendering only.

| Scene | Forward | Deferred | FPS |
|---|---|---|---|
| Empty plain floor | 0.26 ms | 0.32 ms | 3812 → 3088 |
| Teapot | 1.34 ms | 1.26 ms | 746 → 793 |
| Whole vase, 4×4 light | 3.28 ms | 1.56 ms | 305 → 643 |
| Vase, close view | 7.41 ms | 3.50 ms | 135 → 286 |
| Vase at 3x, close view | 12.98 ms | 4.25 ms | 77 → 235 |

With nothing hidden there is nothing to save, so the empty floor is slightly slower.

### Finding closed-in places

![The normal image on the left, SSAO only on the right](Docs/Phase13/ssao.jpg)

*The normal image on the left, SSAO only on the right.*

White is open, and darker means more closed in. Load a model and choose **View → Show SSAO only** to see the right side yourself.

#### Sampling

The code is in `Shaders/SSAO/ssao.frag`. Each pixel goes through these steps:

1. **Recover the position.** The depth d and the near and far planes n and f give the distance from the camera. The place on the screen gives X and Y:

```math
z = \frac{n f}{f - d\,(f - n)}
```

2. **Place 32 samples.** They are spread evenly over a half sphere on the surface. The golden ratio turns the direction, and the distances are mixed.
3. **Test each sample.** Project it to the screen and compare depths. If the stored depth is closer than the sample, the sample is hidden.
4. **Ignore things that are too far away.** Beyond the radius they count less and less, and beyond twice the radius not at all. Otherwise objects in front would draw a dark outline on a distant background.
5. **Leave a small margin.** Depth has limited precision. The more tilted and distant the surface, the larger the allowed error. Otherwise flat ground would hide itself.

```math
\text{openness} = 1 - \frac{1}{32}\sum_{i=1}^{32} \text{blocked}_i
```

Neighboring pixels use different angles, heights and distances, in a Bayer order that repeats every 8 × 8 pixels. With angles alone, each sample would leave a visible ridge in the dark areas. The default radius is a quarter of the longest side of the model and follows its scale. The floor uses its flat normal, so the gaps between stones have no effect. The result goes into an R8 texture in `GBuffer`.

#### Removing the dot pattern

The samples repeat every 8 × 8 pixels, which leaves a pattern of dots. `Shaders/SSAO/blur.frag` averages 9 pixels along x and then 9 along y, using two R8 textures in turn. This takes 18 reads per pixel instead of 81 for the full 9 × 9 block. The two ends count half, so each of the 8 steps of the pattern counts exactly once.

A plain average would carry the darkness across the edges of objects, so three kinds of neighbors are left out:

- Pixels of a different kind (floor or model)
- Pixels that are not on the plane of this pixel
- Pixels that face a very different direction

![Before blurring, plain average, and the current blur](Docs/Phase13/blur.jpg)

*Left: not blurred. Middle: plain average, with blurry edges. Right: the current blur, with sharp edges.*

### Applying it to ambient light

![Without SSAO on the left, with SSAO on the right](Docs/Phase14/ssao.jpg)

*Without SSAO on the left, with it on the right. Ambient is 0.02 on top and 0.1 below.*

Only ambient light gets darker. Direct light, reflections and shadows stay the same:

```math
\text{color} = \sum_{\text{lights}} \text{direct} + k_D \cdot \text{ambient} \cdot \text{AO}_{\text{map}} \cdot \text{openness}^{\,\text{strength}}
```

Ambient light is **Area Light → Ambient**, 0.02 by default. Set it to 0.1 to see SSAO most clearly.

### SSAO settings

![Strength on top, radius below](Docs/Phase14/sliders.jpg)

*Top: off, strength 1 and strength 4. Bottom: radius 0.1, 0.5 and 2.*

The settings are in **Shadows & AO**.

- **Enable SSAO** turns it on or off.
- **Radius** sets how far to look, from 0.1 to 2, 0.5 by default. Small values keep only narrow creases, large values spread out.
- **Strength** sets how dark it gets, from 0 to 4, 1 by default. Open areas never change.

SSAO costs about 1 to 1.7 ms at 1080p and is skipped when no model is loaded.

## Editor and scene

![The editor with its three windows](Docs/Docking.png)

The control panel is on the left, the viewport at the top right, and the log with its command line at the bottom right. Windows and panel sections can be dragged to new places. **F1** shows only the viewport, **F2** resets the layout, and **F11** toggles full screen.

### Language

The editor starts in English. **Language → 中文** switches every menu, panel and tooltip to Chinese at once, and the choice is kept for the next start. Commands and their replies stay in English. Controls with a less obvious name explain themselves when the mouse rests on them.

### Load a model

Choose the built-in vase, teapot or torus in **Model → Source**, or use **Import OBJ / FBX...** to open your own file. Models are scaled to a suitable size. Only static models are supported. Their own textures and animations are not loaded, and a file can be up to 128 MiB.

### Place a model in the viewport

![Move, rotate and uniform scale](Docs/Phase11.1/modes.png)

Click the model to select it, and click an empty area to deselect it.

| Key | Action |
| --- | --- |
| **W** / **E** / **R** | Move / rotate / uniform scale |
| **Space** | Next tool |
| **F** | Focus the camera on the model |
| **Esc** | Cancel the current drag |

### Undo and redo

![Before, after moving the orange light, and after undo](Docs/Phase11.1/undo.jpg)

*Left: before. Middle: the orange light has been moved. Right: after undo.*

**Ctrl + Z** undoes and **Ctrl + Y** redoes, up to 100 steps. This covers lights, model, floor, shadows, SSAO and exposure, but not the camera.

### Free camera

Hold the right mouse button to look around. **W A S D** moves, **Q** goes down, **E** goes up, and the wheel changes the speed. Release the button to stop. Field of view, sensitivity and the Walk / Fly mode are in **Camera**.

### HDR and post processing

The image is computed in floating point (HDR). The last step applies exposure, tone mapping (Reinhard / ACES / Linear) and gamma correction, then dithering to reduce banding in dark areas. The settings are in **Post Processing**.

![Reinhard, ACES and Linear from left to right](Docs/Phase8/tones.png)

*From left to right: Reinhard, ACES, Linear.*

![Dithering off on top, on below](Docs/Phase8/compare.png)

*Banding in a dark area with raised contrast. Dithering is off on top and on below.*

### Presets

Enter a name in **Presets** and click **Save** to store the lights, floor, shadows, SSAO, exposure and camera. The model is not saved.

### Debug Log commands

Panel settings can also be changed with commands. Type one line in the box at the bottom of **Debug Log** and press Enter.

```text
light.add
light.width 4
light.width
save wide
load wide
```

With a number, a command changes the value. Without one, it shows the current value. `help` lists all commands.

<details>
<summary>Show the command table</summary>

| Command | Use |
| --- | --- |
| `help` / `info` / `history` | Show the commands, all settings, or the last 32 inputs |
| `light.list` / `light.add` / `light.duplicate` / `light.remove` | List all lights, add one, duplicate or remove the selected one. At most 4 lights, at least 1 |
| `light.preset` | Replace the lights with a ready-made pair, warm-cool or orange-blue |
| `light.select` | Select a light by number, starting at 1. The other light commands only change the selected light |
| `light.enabled` / `light.position` | Turn the selected light on or off. X, Y and Z go from -50 to 50, such as `light.position 2.8 2.4 2` |
| `light.width` / `light.height` / `light.size` | Width and height from 0.2 to 10. Set both with `light.size 4 2` |
| `light.intensity` | Intensity from 0 to 10, 2 by default |
| `light.points` | Shadow points on the light, a whole number from 1 to 64. 32 by default for the first light, 16 for added ones |
| `material.roughness` | Roughness from 0.02 to 1 |
| `light.sweep` / `light.phase` | on or off to play or pause. phase goes from 0 to 1 and pauses the sweep |
| `light.color` / `material.diffuse` / `material.specular` | Light color, and the diffuse and specular colors of the legacy mode. The last two switch to that mode. RGB from 0 to 1, such as `light.color 1 0.5 0.25` |
| `camera.rotation` / `camera.yaw` / `camera.pitch` | Orbit camera, such as `camera.rotation -25 31`. Pitch goes from -89 to 89 |
| `camera.radius` | Orbit radius from 2 to 30 |
| `camera.position` | World position, such as `camera.position 0 4 15` |
| `camera.speed` | Scene units per second from 0.1 to 100, such as `camera.speed 8` |
| `camera.fov` / `camera.sensitivity` | Vertical field of view from 30 to 100 degrees, sensitivity from 0.005 to 0.5 |
| `camera.mode` | walk or fly |
| `camera.smoothing` / `camera.inverty` | on or off |
| `shadow.enabled` / `shadow.bias` | on or off for shadows. bias goes from 0 to 10, 2 by default |
| `ssao.enabled` / `ssao.radius` / `ssao.strength` | on or off for SSAO. radius from 0.1 to 2, 0.5 by default. strength from 0 to 4, 1 by default |
| `render.path` / `render.view` | forward or deferred. final or ssao to show the image or the occlusion |
| `light.info` / `material.info` / `shadow.info` / `ssao.info` / `camera.info` | Show one group. Use .reset instead of .info to reset it |
| `save wide` / `load wide` | Save or restore the scene settings and the sweep position. Saving under the same name overwrites |
| `reset` / `quit` | Reset everything, or close the program |

</details>

## Code overview

| Location | Content |
| --- | --- |
| `Core/`, `Input/`, `Camera/` | Window, mouse and keyboard, camera |
| `Scene/` | Settings for lights, materials, shadows and SSAO, and the undo history |
| `Renderer/Renderer.cpp` | The order of a frame: depth maps, G-Buffer, SSAO, lighting, lights, post processing |
| `Shaders/LTC/light.glsl` | LTC lighting |
| `Shaders/LTC/shadow.glsl` | Soft shadows |
| `Shaders/LTC/gbuffer.frag`, `deferred.frag` | The two passes of deferred rendering |
| `Shaders/SSAO/` | Sampling and blur |
| `Shaders/Post/` | Post processing |
| `Model/` | OBJ and FBX loading |
| `Debug/` | Panels, languages, commands and handles |

## Dependencies and references

- [FreeGLUT](Dependencies/freeglut/Copying.txt), [GLEW](Dependencies/glew/LICENSE.txt), [Dear ImGui](Dependencies/imgui/LICENSE.txt), [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo), [ufbx](Dependencies/ufbx/LICENSE) and cyCodeBase, all in `Dependencies`.
- Sources of the floor textures are in [CREDITS.md](Assets/Floors/CREDITS.md). The teapot model is by Cem Yuksel.
- LTC: [paper and notes by Heitz et al.](https://eheitzresearch.wordpress.com/415-2/), [fitting code](https://github.com/selfshadow/ltc_code).
- ACES: [approximate curve by Narkowicz](https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/).
