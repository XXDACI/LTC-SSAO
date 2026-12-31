# LTC + SSAO

这是从 CS5610 期末演示独立出来的实时渲染项目。当前支持运行时导入静态 OBJ 和 FBX、六种形状和三轴旋转的 LTC 面光源、UE 风格自由相机和轨道参数、移动灯光演示、随灯的大小变软的影子、PBR 地板材质、法线与视差贴图和 Dear ImGui 三窗停靠布局。后续功能见[开发路线图](ROADMAP.md)。

## 构建

使用 Visual Studio 2026、MSVC v145、C++20 和 Windows SDK。驱动需要支持 GLSL 3.30 及 OpenGL 兼容模式。打开 `LTC_SSAO.slnx`，选择 x64 / Release，按 Ctrl+F5。调试可切换到 Debug 并按 F5。

在 Developer PowerShell 中也可以从项目根目录执行以下命令。

```powershell
msbuild .\LTC_SSAO.slnx /p:Platform=x64 /p:Configuration=Release
Push-Location .\build\x64\Release
.\LTC_SSAO.exe
Pop-Location
```

程序按工作目录读取文件。每次生成都会把改过的 shader 和素材复制到可执行文件旁，只改 shader 时也一样。部署时保留可执行文件旁的 `Shaders/LTC/`、`Assets/LTC/`、`Assets/Floors/`、`Assets/Models/`、`Shaders/Post/`、`Shaders/Shadow/`、`Shaders/SSAO/`、`ImGuizmo-LICENSE.txt`、`ufbx-LICENSE.txt`、`glew32.dll` 和 `freeglut.dll`。只改 shader 时使用“生成项目”并核对输出目录，勿直接编辑 build 下的副本。

## Phase 15  多盏面光源

![左上只开橙灯，右上只开蓝灯，左下两盏都开，右下把蓝灯往后移](Docs/Phase15/lights.jpg)

最多 4 盏灯，每盏都有自己的影子。灯可以在画面里直接点选和拖动。

**怎么用**。[Area Light 栏](Docs/Phase15/panel.png)最上面是灯的列表，一行一盏。

- **Add light** 加一盏灯，自动放在没有灯的地方，默认 16 个影子点。加到 4 盏后按钮变灰。
- **Duplicate** 复制选中的灯，形状、颜色、亮度、角度都一样，放在它的右边（X 方向）。复制后直接选中新的那盏。
- 点一行选中那盏灯。下面的滑条、方向键和 light 命令都只改选中的这一盏。
- 行首的勾是开关。关掉的灯不发光，灯板不显示，深度图的显存也还回去。
- **Delete light** 删掉选中的灯。最后一盏删不掉，可以把它关掉。
- **Position** 拖动 X、Y、Z 移动灯，范围 −50 到 50。Play sweep 以这个位置为中心来回走。
- **Reset light** 只重置选中的灯，回到没有别的灯的地方。三个 demo 会把灯换回一盏。

![左边 Warm / cool，右边 Orange / blue](Docs/Phase15/pairs.jpg)

![移动、旋转、缩放，最后复制一盏再拖开](Docs/Phase15/handles.jpg)

**在画面里摆灯**。点一下灯板就选中那盏灯，灯上出现手柄。点花瓶，手柄就回到花瓶。点空白处取消选择。操作和 [Phase 11.1](#phase-111--在视口里摆放模型) 摆模型一样。

- **W** 移动，**E** 旋转，**R** 等比缩放，**Space** 换工具，拖动时按 **Esc** 退回原来的样子。
- 点列表里的一行、Add light 或 Duplicate，手柄也会出现在那盏灯上。灯跑到画面外或者被花瓶挡住时，从列表里选。
- 缩放保持宽高比例，碰到 0.2 或 10 就停。只想改宽或高，用滑条。
- 正在 Play sweep 的灯，一抓住就停下来，按 Esc 会接着走。
- **F** 仍然是把镜头对准模型。拖错了按 **Ctrl + Z**，见[撤销和重做](#撤销和重做)。

**一点就摆好**。**Warm / cool** 是暖黄和淡蓝两盏长方形灯，**Orange / blue** 是橙色长方形灯和蓝色圆灯。两盏灯站在模型的左后和右后，都对着模型，三者成三角形，每盏 16 个影子点。

- 点一下会换掉现在所有的灯，相机、模型、地板和其他设置都不动。
- 左和右按点按钮时的镜头算。镜头转到另一边以后，再点一次就重新摆好。
- 距离和大小跟着模型。灯最大 10，最远 50，所以花瓶放大到 4 倍以上时，灯相对变小。
- 没有模型时，围着平常放模型的地方摆。

Debug Log 里也能用：

```
light.preset warm-cool
light.preset orange-blue
light.list
light.add
light.duplicate
light.select 2
light.position 2.8 2.4 2
light.enabled off
light.remove
```

**预设**。LTC14 保存所有的灯，包括位置和开关。LTC1 至 LTC13 读进来是一盏灯，放在原来的位置。哪一盏被选中不保存，读完选中第一盏。

**怎么算**。光可以直接相加。`Scene::lights` 是一张名单，每一行是一盏灯。`Renderer::Render` 每盏灯画一遍，第一遍写进画面，后面的用混合（Blending）加上去。环境光只在第一遍算，灯再多，暗处也不会变亮。灯全关时也画一遍，只有环境光。每盏灯有自己的一叠深度图（`Renderer::shadows_`），只有动过的那盏重画。`Shaders/LTC` 一行没改，每一遍仍然只认识一盏灯。

- Deferred 只记一次表面，每盏灯多铺一次全屏。
- Forward 每盏灯把地板和模型重画一遍，用 `GL_EQUAL` 只给看得见的那一层加光。

**耗时**。RTX 5090 笔记本显卡，1920×1080，Deferred，Release x64，三轮的中位数，只含场景渲染。第一盏 32 个影子点，后加的 16 个。转动模型时每盏灯的深度图都要重画。

| 灯 | 茶壶 | 花瓶 | 花瓶，一直转动 | 深度图显存 |
| --- | --- | --- | --- | --- |
| 1 盏 | 2.7 ms | 2.9 ms | 5.5 ms | 128 MiB |
| 2 盏 | 5.3 ms | 4.8 ms | 8.5 ms | 192 MiB |
| 3 盏 | 6.0 ms | 6.8 ms | 11.1 ms | 256 MiB |
| 4 盏 | 7.7 ms | 9.3 ms | 13.2 ms | 320 MiB |
| 4 盏，都是 32 点 | 没有量 | 13.1 ms | 19.6 ms | 512 MiB |

笔记本显卡的频率会变，同一项三轮之间能差到 3 毫秒。旧画法（Forward）看花瓶，1 盏 5.1 ms，4 盏 13.2 ms。只有一盏灯时，和改动前没有量得出的差别。

**验证**。只有一盏灯时，14 个画面和改动前逐字节相同，包括星形、圆盘、1 个、32 个和 64 个影子点、关影子，两种画法都有。Tests/FrameCheck.cpp 的 CheckLights 检查多盏灯，两种画法都测：

- 四个方向各放一盏，全开的画面等于四张单灯画面相加，影子也算在内，最多差 1.3 级（满分 255）。
- 亮度 4 的一盏拆成 1 和 3 的两盏，最多差 1 级。交换两盏不同的灯，也最多差 1 级。
- 关掉一盏灯和没有这盏灯逐字节相同。删掉中间一盏后，其余的影子不会错位。

CheckControls 从 8 个方向摆两种灯，模型用三种大小，检查灯在左后和右后、对着模型、不碰到地板。CheckCommands 检查摆灯只换灯，存进预设再读回来一样。

CheckCommands 存取 4 盏不同的灯，再把文件从不同的地方切断或改坏，都会报错并保持原来的灯。

## Phase 12  先记表面，再算光

![左上颜色，右上法线，左下深度，右下算完光的画面](Docs/Phase12/gbuffer.jpg)

以前画到一个像素就马上算光（Forward）。花瓶挡住的地板也算过一遍，然后被盖掉。现在分两遍（Deferred）：第一遍只记下每个像素最前面是什么，第二遍再给每个像素算一次光。画面不变，近看花瓶时快两到三倍。

**切换**。菜单 **View → Deferred rendering**，默认打开，取消勾选就是旧画法。两种画面几乎一样，只差 SSAO：旧画法没有，缝里和壶底会亮一点。看右上角的 FPS。Debug Log 里也能用：

```
render.path
render.path forward
render.path deferred
```

预设不保存这个开关，读预设时保持当前的选择。Reset all 恢复为 Deferred。

**每个像素存什么**。一共 16 字节，其中深度原来就有，新增 12 字节。1080p 下显存由 23.7 MiB 变成 47.5 MiB，不含影子的深度图。Phase 13 的两张遮挡图再加 2 字节，4.0 MiB。第一次用 Deferred 时才分配。

| 表 | 格式 | 内容 |
|---|---|---|
| Base | SRGB8_ALPHA8 | 颜色、金属度 |
| Normal | RG16 | 世界空间法线，八面体编码 |
| Material | RGB10_A2 | 粗糙度、AO、F0 的平方根、编号（0 背景，1 地板，2 模型） |
| Depth | DEPTH24 | 深度，位置由它算回来 |

**实现**。`Shaders/LTC/gbuffer.frag` 查材质并写表。`Shaders/LTC/deferred.frag` 读表、算回位置，再调用和旧画法相同的 `Shade`，所以 LTC 和影子只有一份代码。`gbuffer.glsl` 管打包、拆包和位置还原，SSAO 也会用它。`Graphics/GBuffer` 管这些纹理。编号照样写进 HDR 的 alpha，点选和抖动不用改。灯板自己发光，最后单独画，和同一张深度比远近。

**耗时**。RTX 5090 笔记本显卡，1920×1080，32 个影子点，Release x64，两种画法轮流画 6 轮取中位数。帧数由毫秒换算，只含场景渲染。

| 画面 | Forward | Deferred | 帧数 |
|---|---|---|---|
| 空的纯色地板 | 0.26 ms | 0.32 ms | 3812 → 3088 |
| 石头地板，开视差 | 0.67 ms | 0.70 ms | 1485 → 1437 |
| 茶壶 | 1.34 ms | 1.26 ms | 746 → 793 |
| Model demo | 1.47 ms | 1.45 ms | 678 → 689 |
| 整个花瓶，4×4 的灯 | 3.28 ms | 1.56 ms | 305 → 643 |
| 花瓶近看 | 7.41 ms | 3.50 ms | 135 → 286 |
| 花瓶放大 3 倍近看 | 12.98 ms | 4.25 ms | 77 → 235 |

没有东西被挡住时没得省，还多了写表和读表，所以空地板慢 0.06 ms。

**验证**。CheckDeferred 用 14 个场景逐像素比较两种画法，每个场景再点选 576 个位置。13 个场景最多差 2 级（满分 255）。1 个影子点的硬影子有 2 个像素在亮和暗之间翻转，因为位置是从深度算回来的，有极小误差。改大小后的第一帧和第二帧相同。旧画法与改动前逐字节相同。x64 与 Win32 的 Debug、Release 均通过。

### 模型的环境光

![同一个画面，Ambient 0、0.02 和 0.05](Docs/Phase12/ambient.jpg)

以前只有地板有环境光，模型背着灯的一面全黑。现在两者共用 **4. Floor Material → Ambient**，默认 0.02。SSAO 只会减弱环境光，所以先补上它。

拖到 0，画面和以前完全一样。Legacy 地板自己不受影响，但这条滑条仍管模型。README 里更早拍的图都是 Ambient 0。

```text
material.ambient 0.02
```

## Phase 13  SSAO

![左边平常的画面，右边只看 SSAO](Docs/Phase13/ssao.jpg)

SSAO 找出周围很挤、环境光不容易照到的地方。它把环境光压暗，灯直接照亮的部分不动，见下面的 Phase 14。也能把结果画成灰色单独看：白是空旷，越暗越挤。

**怎么看**。加载一个模型，菜单 **View → Show SSAO only**，再点一次回到平常的画面。Debug Log 里也能用：

```
render.view ssao
render.view final
```

- 灯板在这张图里看不见。它自己发光，不参加遮挡。
- 用旧画法（Deferred rendering 没勾）或关掉 SSAO 时这一项是灰的，画面照常。旧画法没有 G-Buffer，算不了 SSAO。
- 预设不保存这个开关，Reset all 会关掉它。

**实现**。`Shaders/SSAO/ssao.frag` 对每个像素从 G-Buffer 取出位置和法线，在表面上方的半球里撒 32 个点，看相机的深度图里有没有东西挡在点的前面。相邻像素的点转不同的角度，高低和远近也错开，每 8 × 8 个像素重复。只转角度的话，每个点会在暗处留下一道棱。半径是模型最长边的四分之一，跟着 Scale 走。比半径远的东西慢慢不算，超过两倍就完全不算。地板用平的法线，砖缝不影响它。结果写进 `GBuffer` 的一张 R8 纹理。

**抹平网点**。撒的点每 8 × 8 个像素重复，会留下一粒一粒的网点。`Shaders/SSAO/blur.frag` 先横着、再竖着各平均 9 个像素，两张 R8 纹理轮流用。两头算半票，8 种刚好各算一次。为了不把暗带过物体的边，三种邻居不算：不是同一种东西（地板或模型），不在这个像素的切面上，法线朝向差得多。

![左边没抹平，中间不管边直接平均，右边是现在用的](Docs/Phase13/blur.jpg)

**耗时**。RTX 5090 笔记本显卡，1920×1080，Release x64。空地板多 0.25 ms，其中抹平约 0.1 ms。茶壶多 0.35 ms。花瓶近看多 0.3 到 1.4 ms，显卡会自己变速，两轮量的差得较多。这是 Phase 13 时打开和不打开的差，最后的结果见 Phase 14。

**验证**。CheckOcclusion 检查：空地板在 18 个机位都是纯白，换灯、材质和曝光时这张图一个字节都不变，茶壶放大 20 倍和缩小到 0.2 倍时壶底一样暗，悬空 3 个单位时地板不变暗，旧画法不受影响，网点抹掉了，暗没有漏过物体的边。抹平以前，另外用 CPU 按同样的公式算了一遍茶壶，有遮挡的 31 万个像素里 99.5% 相差不超过 1（满分 255）。平常的画面在 6 个场景里和改动前逐字节相同。

## Phase 14  SSAO 乘进环境光

![左边没乘，右边乘了。上面 Ambient 0.02，下面 0.1](Docs/Phase14/ssao.jpg)

缝里、壶嘴根部和壶底的环境光变暗了。灯直接照的光、反光和影子都不变。加载模型就有，不用打开。默认的 Ambient 只有 0.02，所以变化不大，把 **4. Floor Material → Ambient** 拖到 0.1 看得最清楚。Ambient 为 0 时画面和没有 SSAO 完全一样。

**实现**。`Shaders/LTC/deferred.frag` 把抹平后的结果乘到 `s.ao` 上。`light.glsl` 里只有环境光用到它，贴图自带的 AO 也在这里，两者相乘。旧画法没有 G-Buffer，所以没有 SSAO，两种画法在缝里和壶底会有差别。

**验证**。CheckOcclusion 关掉灯，只留环境光，检查画面等于旧画法的画面乘以灰色的图。茶壶和花瓶在 Scale 1 和 20 时最多差 1.4（满分 255）。和改动前比较 9 个画面，没有像素变亮，空地板和 Ambient 为 0 时逐字节相同。CheckDeferred 比较两种画法时，关掉 SSAO。

**调整**。左侧 **3. Shadows & AO** 的 SSAO 一组。[面板](Docs/Phase14/panel.png)

![上面 Strength 关、1、4，下面 Radius 0.1、0.5、2](Docs/Phase14/sliders.jpg)

- **Enable SSAO** 开关。关掉后不再计算，不花时间。
- **Radius** 看多远，0.1 到 2，默认 0.5，也就是模型最长边的四分之一，跟着 Scale 走。小的只剩窄缝，大的摊得很开。
- **Strength** 多黑，0 到 4，默认 1。算法是求次方，空旷的地方始终不变，0 等于没有。
- **Reset SSAO** 只还原这一组。打开 **View → Show SSAO only** 时调整，灰色的图也会跟着变。
- 没有勾 Deferred rendering 时这一组是灰的。

**暗处平滑**。以前壶底的暗处有一道一道的棱，Strength 越大越明显。现在 32 个点、错开高低和远近、抹平加宽到 9 格，棱就没了。

![左边以前，右边现在。上面只看 SSAO，下面平常画面，对比度调高](Docs/Phase14/steps.jpg)

```text
ssao.info
ssao.enabled off
ssao.radius 0.8
ssao.strength 2
ssao.reset
```

没有模型或 Ambient 为 0 时结果不会变，自动跳过计算。LTC13 预设保存这三项，读取更早的预设时保持当前值。

**耗时**。RTX 5090 笔记本显卡，1920×1080，Release x64，关和开逐帧交替测量，三轮的中位数。这次显卡只跑在约 1.8 GHz，毫秒数不能和别处的表直接比，看差值。

| 画面 | 关 | 开 | 多花 |
|---|---|---|---|
| 空地板 | 0.36 ms | 0.36 ms | 0 |
| 整个茶壶 | 3.2 ms | 4.7 ms | 1.5 到 1.6 ms |
| 整个花瓶 | 3.7 ms | 5.2 ms | 1.4 到 1.7 ms |
| 花瓶近看 | 6.3 ms | 7.7 ms | 1.0 到 1.6 ms |

加入滑条时，默认设置下 8 个画面与之前逐字节相同。之后平滑暗处改变了 SSAO 的画面。

## Phase 19  模型的影子

![左边 1 个点，右边 32 个点](Docs/Phase19/soft.png)

加载一个模型，影子默认就开着，而且是软的。灯越大，影子越软。贴近物体的影子清楚，越远越淡。

在左侧 **2. Area Light** 里调 **Shadow points**，范围 1 到 64，默认 32。它是灯面上用来看模型的点数。

- 1 个点只从灯的中心看，影子是硬的，适合对比。
- 2 个点以上时，每个点的影子都有一条软边，宽度正好接上下一个点的影子，所以看不到一层层的重影。[以前、现在和 800 个点的标准答案](Docs/Phase19/blend.png)
- 点越多，影子越准。觉得慢可以降到 16。[4、16、32、64 个点的对比](Docs/Phase19/points.png)
- 点数不决定影子有多软，那由灯的大小和物体离地面的远近决定。[小灯和大灯](Docs/Phase19/size.png)
- 滑条下面显示深度图占用的显存。32 个点 128 MiB，64 个点 256 MiB。**Reset light** 把第一盏还原成 32，后加的灯还原成 16。[面板](Docs/Phase19/light.png)

紧接着的 **3. Shadows & AO** 管影子的开关和 Bias。同一栏下面是 SSAO，见 Phase 14。

- **Enable shadows** 开关影子。关掉后画面和加影子以前一样。
- **Bias** 把被检查的点从表面抬起来一点，单位是深度图的格子，范围 0 到 10，默认 2。调到 0 会看见模型身上出现条纹，调得太大影子会跟物体脱开。
- **Reset shadows** 只还原这一组。

移动、旋转灯或模型，影子每帧跟着更新。影子落在地板和模型自己身上。Ambient 补光不受影子影响，默认 0.02，所以影子里还看得见一点。调到 0，影子里是全黑。

以下三张是 1 个点时拍的。[关和开](Docs/Phase19/shadow.png) · [模型自己身上的影子与 Bias 0 的条纹](Docs/Phase19/self.png) · [移动灯](Docs/Phase19/move.png) · [Shadows & AO 面板](Docs/Phase19/panel.png)

```text
light.points 1
light.points 32
shadow.info
shadow.enabled off
shadow.enabled on
shadow.bias 2
shadow.reset
```

LTC12 起的预设保存点数、开关和 Bias。读取 LTC11 时点数保持当前值，读取 LTC1 至 LTC10 时影子设置全部保持当前值。

**实现**。AreaLight::SurfacePoints 把点均匀撒在灯的真实形状里。Renderer::DrawShadowMaps 从每个点画一张 32 位深度图，存进 Graphics/ShadowMaps 的一个 Texture Array，视野按模型包围球收紧。1 个点用 2048²，更多点用 1024²。灯、模型和点数都没变时不重画，只转镜头不会增加这部分开销。Shaders/LTC/shadow.glsl 里的 Visibility 判断一个点看不看得见，PatchVisibility 让每个点代表灯上的一小块（AreaLight::Patch）：先查 8 个位置找挡光物的远近，算出软边该多宽，再在这个宽度里做 16 次 PCF 取平均。物体贴着地面时，软边会比深度图的一格还窄，格子就露出来成了锯齿，所以不够 3 格的部分由查询位置沿深度图再散开来补足（MIN_WIDTH）。[修之前与之后](Docs/Phase19/foot.png)SoftShadow 按每个点对漫反射和镜面反射的贡献加权，得到两个比例，再乘 LTC 的结果。模型表面用与光照相同的平滑法线判断影子，否则明暗交界处会按平三角形出现一格一格的黑块（Shadow Terminator）。[修之前与之后](Docs/Phase19/smooth.png)影子不可能到达的像素直接跳过。

**边界**。灯很大、物体很粗时，影子最黑的部分比真实的小一点。贴着地面的影子边比真实的略软，最窄是深度图的 3 格。8 个点以下时影子中间和模型身上仍看得见边。灯钻进模型包围球以后，深度图只看灯朝向的 152 度，其余方向的遮挡会漏掉。镜面反射的加权是近似，光滑地板上会用比真实更宽的反射范围来避免格子状的影子。

**耗时**。测试程序在 RTX 5090 笔记本显卡、1920×1080 下量的 GPU 时间，三轮的中位数。以前 LTC 的多边形数组（35 格）在函数之间按值传递，每个像素都要复制好几遍，方形灯只用其中 4 格也一样。现在 `Shaders/LTC/light.glsl` 用一个全局数组就地裁剪，画面逐字节相同。帧数由毫秒换算，只含场景渲染，不含界面和显示等待。

| 画面 | 以前 16 点 | 现在 16 点 | 以前 32 点 | 现在 32 点 | 32 点帧数 |
|---|---|---|---|---|---|
| 茶壶 | 13.2 ms | 1.6 ms | 17.2 ms | 2.4 ms | 58 → 418 |
| 花瓶与近处大灯 | 22.3 ms | 2.7 ms | 34.0 ms | 5.9 ms | 29 → 171 |
| 同上，凑近影子 | 36.9 ms | 5.4 ms | 54.9 ms | 10.2 ms | 18 → 98 |

灯或模型移动时，重画 32 张深度图另加约 0.5 ms。

**花瓶的网格**。原来的花瓶每条棱横着只有约 8 个顶点，亮面上会露出淡淡的格子。`Assets/Models/Flute.obj` 已按原来的曲面把两个方向都加密到 3 倍，共 277440 个三角形，原有顶点不动，凹槽保持原样。[前后对比](Docs/Phase19/vase.png)。代价是 32 个点时整个花瓶由 5.6 ms 变成 7.4 ms，放大到 3 倍近看由 10.9 ms 变成 14.9 ms，移动时 32 张深度图约 1.4 ms。加载时间 Release 约 0.4 秒，Debug 约 5.7 秒。上表的花瓶两行是加密前测的。放大后凹槽里还剩的细条纹不是网格造成的，见下面的“凹槽里的细条纹”。

**凹槽里的细条纹**。查询位置往旁边挪时，要按表面的斜度修正深度。光几乎擦着表面时，这个修正大得越过了真正的遮挡物，光就从 32 个点一层一层漏进来。PatchVisibility 里的 drop 把它限制在光与表面夹角约 6 度时的大小。[修之前与之后](Docs/Phase19/grooves.png)耗时没有可测的变化。棱边上偶尔还有一排很淡的小齿，是 Bias 把点抬过棱边造成的，调小 Bias 会消失，但调到 0 会出现条纹。

**验证**。Tests/FrameCheck.cpp 中的 CheckShadows 用一块竖板核对影子边缘的位置，再用 CPU 从每个采样点朝灯中心发射射线，与画面逐点对照。茶壶和圆环四组共 11956 个点，4 个不同，影子边缘的过渡像素不计入，这部分用 1 个点。软影子另用朝整个灯面发射的射线核对地板漫反射，矩形、星形、椭圆、三角四种情况下，32 个点的均方根误差为 0.007 到 0.011，1 个点为 0.10 到 0.12。重影另有一项检查：花瓶后面的地板上，相邻像素的最大亮度差在 32 个点时由 16 降到 3（满分 255）。瓶身上影子突然跳变的像素由 765 个降到 54 个，网格加密后是 87 个，多数在瓶身一侧的棱边。超过 150 个就算测试失败，在加密后的花瓶上换回旧写法是 205 个。茶壶底下的影子边另有一项检查：灯宽 1.2 和 0.5，模型 1 倍和 3 倍，两种画法共八种情况，边偏离光滑曲线的均方根在 0.059 到 0.109 像素之间，超过 0.13 就算失败，旧写法是 0.154。花瓶放大到 3 倍和 4 倍，两处本该全黑的凹槽里，漏光的像素由 71620 个（4 倍那处）降到 0，超过 500 就算失败。x64 与 Win32 的 Debug、Release 均通过。

## Phase 11.1  在视口里摆放模型

![依次为移动、旋转和等比缩放](Docs/Phase11.1/modes.png)

先在 **5. Model** 选择模型，按需要点 **Focus**。视口左上角出现 Select、Move、Rotate、Scale。点击模型表面进入移动模式，点击空白或 Select 取消选择。当前只有一个模型，也可以直接选择工具。工具栏在窄视口下使用简写。

- **W** 移动。拖红、绿、蓝箭头分别沿世界 X、Y、Z 移动。拖绿色平面手柄可以沿地板移动，保持 Y。拖白色中心点沿屏幕平面移动。
- **E** 旋转。拖动彩色圆弧绕对应的世界轴旋转。白色外环绕视线旋转。
- **R** 等比缩放。拖任意轴或者左右拖中心点，最小 0.1 倍，没有上限。旋转和缩放保留面板里的离地高度。
- **Space** 循环三个工具。**F** 主动取景。拖动时按 **Esc** 退回这一次还没松手的变换。松手以后按 **Ctrl + Z** 撤销。参数和视口使用同一套 Scene 数据。
- 快捷键在鼠标位于视口或视口获得焦点时使用，输入框编辑期间停用。右键飞行优先，WASD、Q/E 和滚轮仍控制相机。全场景重置改为 **Ctrl + Shift + R**，也可使用 Scene → Reset all。

### 撤销和重做

![左边原来的样子，中间挪走了橙灯，右边撤销以后](Docs/Phase11.1/undo.jpg)

**Ctrl + Z** 退回上一步，**Ctrl + Y** 重做。菜单 **Edit** 里也有。最多退 100 步，关掉程序就清空。

- 能退的有灯、模型、地板、影子、SSAO 和曝光的所有改动，包括在画面里拖、拖滑条、加灯、复制、删灯、预设按钮、换模型、demo、读预设和 Reset all。
- 从按下到松手算一步。按住方向键不放也算一步。
- 不能退的有镜头、选中了哪盏灯、View 菜单里的选项和窗口布局。读预设以后撤销，场景回去，镜头不动。
- 退回去以后又改了新的东西，就不能再重做。
- 拖动、飞行和在输入框里打字时，这两个键不会动场景。

[视口与面板实测](Docs/Phase11.1/move.png) · [沿地面移动](Docs/Phase11.1/plane.png) · [旋转实测](Docs/Phase11.1/turned.png)

Debug/TransformGizmo.cpp 集成 [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo)（MIT，版本记录见 Dependencies/ImGuizmo/SOURCE.md）。深度测试后，HDR alpha 为 0、−1、−2、−3 表示第几盏灯的灯板，1 表示背景或地板，2 表示模型。只在选取时读一个像素。切换或清空模型会释放旧手柄。当前模式固定使用世界方向，模型和灯共用一套手柄，同一时刻只在其中一个上面。

## Phase 9  模型选择与静态 OBJ / FBX 导入

在 **Control Panel → 5. Model → Source** 选择 Vase、Utah Teapot 或 Torus。选择 Custom... 或点击 **Import OBJ / FBX...** 可从磁盘加载文件。每次显示一个模型，取消或读取失败会保留当前模型，错误显示在 Debug Log。选择 None 或 Clear 可清空模型。

**Focus** 将镜头对准当前模型。**Reload** 从原路径重读几何，保留位移、旋转、缩放、颜色和粗糙度。模型的 Base color 和 Roughness 独立于地板。通过 Source 切换模型时，灯光、地板、相机和后处理保持不变。

**Transform** 下拖动 XYZ 数值调整位置和旋转，按住 Ctrl 单击可直接输入。各轴位置范围为 −50 到 50。Y 表示最低点到地面的有符号高度。Ground 仅将 Y 设为 0。旋转按 X、Y、Z 顺序应用，每轴范围为 ±180°。Scale 为等比缩放，最小 0.1 倍，没有上限。左右拖动数值按当前大小的 1% 变化，按住 Ctrl 单击可直接输入，减号和加号每次调整 0.1 倍，1x 仅恢复原始大小。

**Reset transform** 恢复加载时的位置、角度和大小。**Reset material** 仅恢复模型的颜色和粗糙度。普通加载恢复中性灰，Model demo 恢复青绿色。

内置 Utah Teapot 来自用户提供的 Cem Yuksel 2026 版 OBJ，项目副本的顶点和法线均已从 Z-up 转为 Y-up。Torus 通过参数曲面生成。

在顶部点 **Scene → Model demo** 查看内置的螺旋纹陶瓷瓶。演示会更换模型并设置地板、灯和后处理，镜头留在原地。初始视角会看见背光的一面。需要观察正面时点 **Scene → Focus model** 或输入 `model.view`。先保存想保留的场景参数。LTC10 不保存模型及其材质，读取旧预设时保留当前会话的模型，Reset all 会清除模型。

![同一视野下，左边加载保留机位，右边主动取景](Docs/Phase9/focus.png)

![模型四帧，默认、粗糙度 0.77、暖色、俯视](Docs/Phase9/cover.png)

在 Debug Log 逐行执行。把第一行换成自己的文件，或使用下面的内置相对路径。路径可加双引号，支持空格和 UTF-8。相对路径从工作目录解析。

```
model.load "D:\My Models\chair.obj"
model.load Assets/Models/Flute.obj
model.load Assets/Models/utah_teapot.obj
model.load Assets/Models/Torus.obj
model.load "D:\My Models\example.fbx"
model.reload
model.info
model.view
model.color 0.28 0.68 0.68
model.roughness 0.24
model.position 1 0 2.5
model.rotation 0 45 0
model.scale 1.5
model.material.reset
model.transform.reset
model.clear
model.demo
```

**导入约定**。静态 OBJ 按 Y-up 读取，FBX 按文件坐标轴转换到 Y-up。两种格式都按最长边等比缩放至 2 个场景单位，包围盒底面中心默认放在世界坐标 (0, 0, 2)，三个内置模型均放在 (0, 0, 2.5)。加载、替换、清除和模型材质调整均保留相机。加载文件使用中性灰预览材质并保留原灯光、地板和后处理。model.color 接受三个 0 到 1 的分量。model.roughness 范围为 0.02 到 1。model.view 只调整机位、角度和轨道半径，保留当前视野和操作参数。取景距离随缩放比例变化，按竖向视野估算，并受相机轨道半径范围限制。直接光需要有合适的灯光朝向和非零强度。

**FBX** 使用 [ufbx v0.25.0](https://github.com/ufbx/ufbx/tree/29903ab594e6c569e41ec1bf683aff23a5356116) 读取 ASCII 和二进制文件。合并节点变换后的静态网格，保留法线及第一套 UV。使用统一预览材质，不播放骨骼动画，不加载贴图或外部引用。单文件上限为 128 MiB，输出顶点上限为 200 万，索引上限为 900 万。许可见 [Dependencies/ufbx/LICENSE](Dependencies/ufbx/LICENSE)。

**OBJ**。导入几何、UV、显式法线和正负索引。支持简单多边形，建议导出前先三角化并统一绕序。缺失法线按平滑组补算，未指定平滑组时按面处理。合并组，不解析 MTL 和外部图像。文件最多 128 MiB，单面最多 256 个角，各类源属性和输出顶点各限 200 万，索引限 900 万。同步加载会短暂停顿。大文件可用内存还受进程位数限制，建议 x64。

**实现与验证**。Model/ObjLoader.cpp 和 Model/FbxLoader.cpp 分别负责解析 OBJ 和 FBX，Model/Model.cpp 在主线程一次上传 VAO、VBO、EBO。Renderer 使用模型表面方向计算 LTC，地板保持自己的法线贴图路径。Tests/FrameCheck.cpp 的 CheckModel 验证中文路径、凹多边形、硬边、平滑组、无效替换、预设、材质和清理，CheckPanel 覆盖实际菜单事件。
[面板](Docs/Phase9/editor.png) · [光照与相机](Docs/Phase9/compare.png) · [材质](Docs/Phase9/material.png) · [内置 OBJ](Assets/Models/Flute.obj)

## Phase 8  HDR 与后处理

在左侧找到 **6. Post Processing**。展开后能看到 Exposure、Tone map、Dithering 和 Reset post。也可在纯视口模式选 View → Dithering。默认 0 EV、Reinhard、开启抖动。Reset post 仅还原这三项。LTC10 起保存这三项，LTC1 至 LTC9 使用默认值。

在 Debug Log 输入以下命令。省略参数会显示当前状态。保持灯光不动再改曝光，+1 EV 让映射前的信号翻倍。范围为 -5 至 +5 EV。

```
post.info
post.exposure -1
post.tone aces
post.tone linear
post.tone reinhard
post.dither off
post.dither on
post.reset
```

[三种映射从左到右为 Reinhard、ACES fit、Linear](Docs/Phase8/tones.png)。Linear 在 1 处截断，适合检查过曝。ACES fit 采用 [Narkowicz 的近似曲线](https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/)，仅拟合亮度响应。

**实现**。Shaders/LTC/area.frag 输出线性 RGB，Renderer/Renderer.cpp 先写浮点 RGBA16F，再用全屏三角形运行 Shaders/Post/display.frag，统一曝光、压缩高光、Gamma 2.2 编码和静态 IGN 量化。内部 HDR，最终视口为 8 位 SDR，UI 不经过后处理。新增一次全屏绘制与一张带深度的 HDR 目标，分辨率不变时重复使用。灯板用内部 alpha=0 跳过抖动，最终 alpha 固定为 1。

**验证**。Tests/FrameCheck.cpp 中的 CheckPostProcessing 对照同一张 HDR 场景的浮点显示参考与 8 位结果。960×540 默认地板，左下为原点，x ∈ [96,864)，y ∈ [16,144)，对 1536 个 8×8 块分别求显示灰度均值误差的绝对值再平均。RTX 5090 Laptop 实测 0.16248 → 0.02071 级。该指标衡量局部平均亮度，单像素允许相差 1 级。

[关闭原图](Docs/Phase8/band-off.png) · [开启原图](Docs/Phase8/band-on.png) · [暗部同范围增强，上关下开，灰度减 10 后乘 12](Docs/Phase8/compare.png) · [木地板关闭](Docs/Phase8/band-wood-off.png) · [木地板开启](Docs/Phase8/band-wood-on.png)

### 高 DPI 下的残余色带

旧版默认机位的灰度块均值误差为 0.01423，但接近整数时抖动变少。新版对 IGN 阈值做三角分布变换并限制极值，黑白端点保持单边取整。默认地板相同暗区中，每行逐个比较相邻像素，最长连续同灰段由 62 像素缩短至 10 像素。这里牺牲了少量局部平均值精度，换取不同灰度处更一致的颗粒分布。[前后对照，上旧下新](Docs/Phase8/revision.png) · [旧版原图](Docs/Phase8/band-first.png)

Core/Dpi.manifest 启用 PerMonitorV2，界面适配窗口 DPI，视口按物理像素绘制。检查新版本时请重新启动程序，保持 Dithering 开启。FrameCheck 在 144 DPI 下验证窗口模式和字体缩放，并检查 F1 模式下最终合成的 1280×200 底部像素与同尺寸直接绘制逐字节相同。[原生视口实测](Docs/Phase8/native-focus.png) · [Windows 高 DPI 说明](https://learn.microsoft.com/en-us/windows/win32/hidpi/high-dpi-desktop-application-development-on-windows)

## Phase 7  面光源形状与旋转

先保存当前场景。Scene → Star demo 或 Debug Log 输入 `light.demo`，会设置抛光金属、白灯和演示机位。只想换灯形时，使用 Area Light → Shape。默认启动仍为矩形。背面不发光。

![从左到右为矩形、圆盘、椭圆、三角形、正多边形和星形](Docs/Phase7/shapes.png)

| Shape | 命令 | 尺寸 |
| --- | --- | --- |
| Rectangle | `light.shape rectangle` | `light.size 3 2` 宽高 |
| Disk | `light.shape disk` | `light.radius 1.5` |
| Ellipse | `light.shape ellipse` | `light.radii 1.7 0.94` 两条半轴 |
| Triangle | `light.shape triangle` | `light.size 3 2.8` 宽高 |
| Polygon | `light.shape polygon` | `light.radius 1.5` 和 `light.sides 6` |
| Star | `light.shape star` | `light.radius 1.5` 后 `light.inner 0.62` |

宽高 0.2 至 10，半径 0.1 至 5。圆盘和椭圆采用 32 边近似。正多边形 3 至 32 边。星形内半径为外半径的 10% 至 78%，改变外半径时等比缩放。方向键调整尺寸，圆盘、正多边形和星形按直径同步缩放。切到等轴椭圆时默认缩短第二条半轴，最小值处改为增大第二轴。

```text
light.demo
light.roll 36
light.rotation 32 20 23
light.rotation.reset
material.roughness 0.25
```

![上方灯板，下方地板。从左至右为初始、滚转、组合旋转、重置后提高粗糙度](Docs/Phase7/rotation.png)

三个角度均为 −180 至 180 度。也可单独使用 `light.yaw`、`light.pitch`、`light.roll`。正 Pitch 朝下。Reset rotation 只清零角度。Reset light 恢复选中那盏灯的默认设置。Play sweep 单独移动灯心。从 LTC9 开始保存形状、边数、星形比例和角度。LTC1 至 LTC8 恢复为未旋转的矩形。

[面板](Docs/Phase7/panel.png) · [数值验证](Docs/Phase7/shape-integrals.csv)。在 Tests/LtcReference.cpp 中用独立三角形面积求积与 GPU 边积分对照。pose 0 至 3 依次为初始、平移旋转、大尺寸倾斜和背面。24 组漫反射和基础 LTC 镜面项最大绝对差约 0.0000463。此误差不代表与完整 GGX 的差异。

## 木地板方案 A  /  保留黑场下的木色

在 Floor Material → Surface 选 Wood deck，或执行 `material.preset wood`。选择预设会重置地板参数。旧场景仍按保存时的外观载入。若要保留已调好的木地板贴图、平铺和法线，在当前木地板上逐行执行以下命令。

```text
material.gain 4
material.roughness 0.58
material.f0 0.035
material.ambient 0
```

在 Texture maps 下使用 Albedo gain，范围 1 至 6。1 保留原底图。只对启用的底色贴图进行线性空间调整，按同一比例缩放 RGB，并限制最大通道不超过 1。默认其他材质为 1。高光仍然反映灯色，极斜视角下木色也会变弱。没有添加环境光、相机距离衰减或改变灯色。

左列为原木板，右列为方案 A。由上至下为相机 Z 位置 8、20、60。采用下节相同的机位和灯光，Refine 均开启。另见[默认强度 2](Docs/Wood/default.png)。

![强度 10 下的木板对照](Docs/Wood/comparison.png)

## Phase 6.1  远处木地板的倒影

在 Floor Material 打开 Fresnel + energy balance，切换 Refine。它默认开启。命令为 material.refine off / on。LTC7 存储两个开关，读 LTC6 时默认启用 Refine。复现下面的 Phase 6 历史画面请在选材质后关闭 Refine。

在 Debug Log 依次输入 reset、material.preset wood、material.gain 1、material.roughness 0.45、material.f0 0.04、light.intensity 10、camera.rotation 0 5、camera.position 0 2 20，再开关 Refine。把最后的位置参数换为 8 或 60 做对照。以下画面来自同一组 960 × 540 渲染帧的局部，依次为 Z=8、20、60。左边关闭，右边开启。

![木地板同机位比较](Docs/Phase6.1/wood-comparison.png)

运行 python Tools/BakeSchlick.py 可用 NumPy 重新生成随项目提供的 ltc_schlick.dds。新表拟合 Schlick 五次项偏好的方向。两项分别对矩形积分并用实际半球覆盖量分配能量。缩小时从平均法线长度估算方差，适当增加有效粗糙度。保留镜头沿同一射线后退时的辐亮度，未引入相机距离衰减。此处为实时近似，增加一次矩阵采样和一次多边形积分，尚未进行计时分析。

[固定点对照](Docs/Phase6.1/reflection.csv)中 retreat 四行对应 Z=2、8、20、60，黑色平面粗糙度 0.45，高度 2。第五行使用不同的低灯。另见 [126 组白炉](Docs/Phase6.1/white-furnace.csv)。

## Phase 6  斜视反射与能量分配

保持机位、光照和材质不动。左图关闭 Fresnel，右图开启。屏幕坐标以左上为原点，像素 (480,304) 的红通道从 48 变成 87。这两项为显示编码后的值。

| Phase 5 常量 F0 | Phase 6 查表与能量分配 |
| --- | --- |
| ![关闭](Docs/Phase6/fresnelOff.png) | ![开启](Docs/Phase6/fresnelOn.png) |

先保存场景，再在 Debug Log 逐行执行。最后两次切换之间观察地板亮斑。也可以在 **Floor Material → Fresnel + energy balance** 勾选。新建 PBR 材质默认开启。载入 LTC5 时沿用常量 F0，LTC1 至 LTC4 仍走 Legacy。LTC6 记录 Fresnel，LTC7 加入 Refine，LTC8 再记录 Albedo gain，LTC9 加入光源形状和姿态，LTC10 加入后处理设置。选择其他 Surface 会初始化该材质。

```text
reset
material.preset black
material.refine off
camera.position 0 1 12
material.fresnel off
material.fresnel on
material.info
```

保留原始 ltc_amp.dds。用 Python 3 和 NumPy 执行 `python Tools/BakeFresnel.py` 可重新生成 Assets/LTC/ltc_fresnel.dds。已附生成好的表，应用运行不依赖 Python。R 是原幅度 A，G 是 A 乘 GGX 可见法线采样得到的 Schlick 加权平均。使用原等角轴，保持 64×64。公式依据 [LTC 拟合代码](https://github.com/selfshadow/ltc_code/blob/master/fit/fitLTC.cpp) 和 [球冠采样方法](https://ggx-research.github.io/publication/2023/06/09/publication-ggx.html)。

片元用 kS = F0 × R + (1 − F0) × G。实际着色半球只覆盖变换余弦的一部分，比例 C = (1 + 1/√(1 + g²))/2，g 来自矩阵表 G 分量。kD = base × (1 − metallic) × (1 − kS × C)。AO 继续只作用于环境补光。关闭时还原 Phase 5 的公式。强度、法线、视差、相机和灯板显示逻辑保持原样。

[白炉测试](Docs/Phase6/white-furnace.csv) 在平坦地板上让五个矩形覆盖上半球，分别用 GPU 渲染到浮点目标再求和。126 组最大值从 1.03999993 降到 1.00000003。另见 [12 组有限灯测试](Docs/Phase6/fresnel-check.csv)。GPU 和同模型 CPU 最大 RGB 绝对差 0.0000266。对 F0 为 0.04 的黑底非金属，最明显的 GGX 镜面绝对差约 0.02119，出现在 grazing。此方法按整个半球拟合 Fresnel，有限灯的角分布仍有误差。仅验证这些平面样例，不涵盖任意扰动法线、互易性或多次散射。测试命令见下方验证章节。

## 地板材质与视差

![Scene 菜单中的 Floor demo](Docs/Phase5/demo.png)

在场景预设中保存需要保留的参数。点 **Scene → Floor demo**，切换到石砖特写，相机与灯光组自动收起。演示会改变机位、灯光和地板。**Reset all** 恢复默认纯色与 Fly 相机。只换材质可在 **4. Floor Material → Surface** 选 Plain、Paving stone、Wood deck、Floor tiles、Concrete、金属、塑料或 Legacy。切换 Surface 会重置材质参数。数值是可调整的演示起点。

| 石砖 · Ambient 0 | 木板 · Ambient 0 |
| --- | --- |
| ![石砖](Docs/Phase5/stoneDark.png) | ![木板](Docs/Phase5/woodDark.png) |

| 同机位平面 | 只开 Normal | Normal 加 POM |
| --- | --- | --- |
| ![平面](Docs/Phase5/flat.png) | ![法线](Docs/Phase5/normal.png) | ![视差](Docs/Phase5/stone.png) |

- **Normal** 用贴图改变局部光照方向。Strength 调强度。贴图默认按 OpenGL 法线解释，DirectX 贴图可勾 Flip Y。两个 Normal 复选框控制同一个贴图。
- **POM** 使用高度图的红通道，白高黑低。Depth 调节视差。关闭、Depth 为零、缺少或停用 Height 时保留原 UV。低角度按住右键用 A/D 移动更容易看到深度。只影响表面的采样，不改变几何、轮廓、深度缓冲或碰撞。
- **Texture maps** 每行都能 Load、Replace、Clear 和独立启停。悬停可查看来源。支持 PNG、JPEG、BMP、TIFF，最大 4096² 像素总量，单边最多 8192。导入前先切到 Plain 可从空白开始。仅 Base color 按 sRGB 解码。其余按线性数据读取，标量图各自取 R，不自动拆分 ORM。Tiling 为 1 时每四个场景单位重复一次。
- **Base color** 为底色乘数。Roughness 无图时直接使用，带图时 0.5 保持原值，其余值作偏移。Metallic 图存在并启用时取代滑条。F0 为非金属垂直入射反射率。AO 只调制 Ambient 漫反射补光，地板和模型共用这一份补光，Legacy 地板除外。所有内置材质和 Floor demo 默认 Ambient 为 0.02，灯后的地板微微可见。旧存档保留原补光值，LTC1 至 LTC4 没有这一项，按 0 读取。要灯后全黑，把 Ambient 调到 0。默认使用 Phase 6 Fresnel，可关闭重现常量 F0。
- **Presets** 保存 LTC14，比 LTC13 多出所有灯的位置、开关和后加的灯。LTC13 比 LTC12 多一行 SSAO 的开关、Radius 和 Strength。读取更早的预设时 SSAO 保持当前值。LTC1 至 LTC7 读取时底色增益沿用 1。内置贴图相对程序工作目录，自定义贴图记录绝对路径。移动外部文件后加载会报告缺图并使用回退值。替换失败保留原图。LTC1 至 LTC4 兼容旧着色模式，切换到 Legacy 可复现实验。

在 Debug Log 中逐条输入。路径可包含空格。

```text
material.demo
material.list
material.preset wood
material.base 1 1 1
material.metallic 0
material.roughness 0.5
material.f0 0.04
material.ambient 0.02
material.map normal on
material.strength 1.25
material.flipy off
material.pom on
material.depth 0.048
material.tiling 1 1
material.offset 0 0
material.import normal Assets/Floors/pavement_03_nor_gl_1k.jpg
material.info
material.clear normal
material.clear all
material.reset
```

贴图槽名为 base、normal、roughness、metallic、ao、height。预设键名见 material.list。素材来源见 [Assets/Floors/CREDITS.md](Assets/Floors/CREDITS.md)。

[木板](Docs/Phase5/wood.png) · [瓷砖](Docs/Phase5/tile.png) · [混凝土](Docs/Phase5/concrete.png) · [灯光横移](Docs/Phase5/sweepStone.png) · [相机横移](Docs/Phase5/sideStone.png)

## 三窗停靠布局

![三窗编辑器实测画面](Docs/Docking.png)

- **Control Panel** 默认在左侧。拖动滑块，或按住 Ctrl 单击数值精确输入。点击颜色样本打开取色器。Presets 中填入名称后点 Save，选择已有名称后点 Load。
- **Viewport** 默认在右上，画面直接从菜单下方开始。单独占用停靠区时隐藏标签栏，和其他面板合并时显示标签，方便切换。在渲染画面内按住鼠标右键进入自由相机模式，左键保留给编辑器。来自 `Graphics/ViewportTarget.cpp` 的 RGBA8 颜色纹理和 24 位深度纹理会随视口内容区调整大小。
- **Debug Log** 默认在右下。可查看编辑器提示、预设反馈和命令结果。Clear 只清空日志。底部输入框支持回车和 Run。
- 拖动标签可以在主窗口内浮动、合并或重新停靠，拖动分隔线可改尺寸。布局自动存到工作目录的 `ltc-layout.ini`，与灯光和相机预设分开保存。
- 控制面板的栏目可以换顺序。按住彩色标题上下拖，蓝线标出会放到哪里，松开就放下，拖动时按 Esc 取消。单击标题仍是展开或收起。Floor Material 里的 Surface relief、Texture maps、Shadows & AO 里的 Shadows、SSAO 和 Model 里的 Transform、Material 也能拖，只在自己那一栏里换位置。[拖动中和换过以后](Docs/Phase19/order.png)
- 栏目前面的编号跟着位置变。顺序跟布局一起存进 `ltc-layout.ini`，下次启动还在。**View → Reset panel order** 恢复默认顺序，**F2** 只重置窗口布局，不改栏目顺序。
- **View → Viewport only** 隐藏控制面板和日志，保留顶部菜单。点击 **View → Back to editor** 即可返回之前的布局。**F1** 可来回切换，**F2** 重置默认布局，**F11** 切换主窗口全屏。编辑文本时先单击视口再按快捷键。

## 自由相机

![按住右键时的速度提示与相机参数](Docs/Flight.png)

1. 在 Viewport 的场景画面内按住右键。光标隐藏，左上角显示移动模式、速度和输入来源。Raw 使用前台鼠标相对位移，注册失败或设备报告绝对坐标时以 Cursor 回退。从面板、标签或分隔线按下右键再拖入画面不会激活。
2. 移动鼠标原地转头。启动或重置相机时默认使用 Fly，W/S 沿视线前后移动。切换到 Walk 后，低头时按 W/S 也会保持高度。A/D 横移，Q 下降、E 上升。Walk 只锁定水平移动的高度，没有地面碰撞。
3. 按住右键时向上滚动一格加速至原来的 1.25 倍，向下滚动一格减速至原来的 0.8 倍。从 Phase 9.1 开始，启动或重置后每秒移动 20 个场景单位，范围为 0.1 到 100。只滚动不会改变位置或视角。
4. 松开右键停止移动，恢复光标。切走窗口后也会停止，切回来需要重新按下右键。F1 纯视口也支持这套操作。
5. 左侧 Camera 可调 Position、Speed、FOV (Y)、Sensitivity 和 Movement。默认垂直视野 60 度，灵敏度每输入单位 0.07 度。Smoothing 是可选的 25 ms 时间常数指数平滑，开启会引入跟随延迟。Invert Y 反向上下观察。两个开关默认关闭。Yaw、Pitch、Distance 收在 Orbit controls。Reset camera 恢复机位和全部相机默认值。
6. 在 Camera 或 View 菜单开启 Frame time，查看最近 180 帧的帧间隔和峰值，单位为毫秒。金线标记 16.67 ms。统计使用 steady_clock，包含程序与显示等待，不能直接当作 GPU 渲染耗时。图中为测试窗口截图，不能用来评估运行性能。

## 移动面光源

在左侧 **Area Light** 点 **Play sweep**。灯板默认居中静止，播放后以 Position 为中心，沿 X 轴左右各走 5，8 秒一圈。**Pause sweep** 停在当前帧，**Center** 停在正中。拖动 **Cycle** 会暂停，它表示一圈经过的时间比例。回到中心有三个刻度，0% 和 100% 继续向右，50% 继续向左。

先保持机位、灯色、粗糙度和材质颜色不动。依次在 Debug Log 执行以下命令，观察灯板和地板反光。

| 左侧 · `light.phase 0.75` | 中心 · `light.phase 0` | 右侧 · `light.phase 0.25` |
| --- | --- | --- |
| ![左](Docs/left.png) | ![中](Docs/center.png) | ![右](Docs/right.png) |

再单独调 **Light color**，灯板和地板都会受到灯色影响。旧版实验的 Diffuse 和 Specular 可在 **Surface → Legacy** 中调整。若要单独看视角的影响，点 Center，再按住视口右键横移。

## Debug Log 命令

在底部输入框逐条执行即可。默认不打开外部控制台。若需保留独立标准输入，可用 `LTC_SSAO.exe --console`。

```text
info
light.width 4
light.intensity 3
material.roughness 0.12
save wide
reset
load wide
```

查询参数时省略数值，例 `light.width`。命令使用小写，角度单位为度。范围外的数值会提示错误并保留旧状态。

| 命令 | 用法 |
| --- | --- |
| `help` / `info` / `history` | 查看命令、全部参数或最近 32 条输入 |
| `light.list` / `light.add` / `light.duplicate` / `light.remove` | 列出所有的灯，加一盏，复制选中的一盏，删掉选中的一盏。最多 4 盏，最少 1 盏 |
| `light.preset` | 换成两盏摆好的灯，warm-cool 或 orange-blue |
| `light.select` | 选中第几盏灯，从 1 数起。其余 light 命令只改选中的灯 |
| `light.enabled` / `light.position` | on 或 off 开关选中的灯。位置 X、Y、Z 各为 -50 到 50，如 `light.position 2.8 2.4 2` |
| `light.width` / `light.height` / `light.size` | 宽、高各为 0.2 到 10。一次设置两个值可用 `light.size 4 2` |
| `light.intensity` | 强度 0 到 10，默认 2 |
| `light.points` | 灯面上计算影子的点数，1 到 64 的整数，第一盏默认 32，后加的默认 16 |
| `material.roughness` | 粗糙度 0.02 到 1 |
| `light.sweep` / `light.phase` | on 或 off 播放或暂停。phase 取 0 到 1，设置后暂停 |
| `light.color` / `material.diffuse` / `material.specular` | 分别设置灯色、旧版漫反射色和镜面色。后两条会切到旧版模式。RGB 各分量为 0 到 1，如 `light.color 1 0.5 0.25` |
| `camera.rotation` / `camera.yaw` / `camera.pitch` | 轨道相机。例 `camera.rotation -25 31`，俯仰角 -89 到 89 |
| `camera.radius` | 轨道半径 2 到 30 |
| `camera.position` | 设置世界坐标，例 `camera.position 0 4 15` |
| `camera.speed` | 每秒移动的场景单位数，例 `camera.speed 8`，允许 0.1 到 100 |
| `camera.fov` / `camera.sensitivity` | 垂直视野 30 到 100 度，灵敏度 0.005 到 0.5 |
| `camera.mode` | walk 或 fly |
| `camera.smoothing` / `camera.inverty` | on 或 off |
| `shadow.enabled` / `shadow.bias` | on 或 off 开关影子。bias 取 0 到 10，默认 2 |
| `ssao.enabled` / `ssao.radius` / `ssao.strength` | on 或 off 开关 SSAO。radius 取 0.1 到 2，默认 0.5。strength 取 0 到 4，默认 1 |
| `render.path` / `render.view` | forward 或 deferred 选画法。final 或 ssao 选看画面还是看遮挡 |
| `light.info` / `material.info` / `shadow.info` / `ssao.info` / `camera.info` | 查询单组状态，改用 .reset 可复位对应组 |
| `save wide` / `load wide` | 保存或恢复当前场景参数与灯光周期位置，同名保存会覆盖 |
| `reset` / `quit` | 全部复位或关闭程序 |

LTC4 保存灯色、周期位置和静态材质颜色，加载后暂停。LTC1 至 LTC3 沿用保存的材质颜色，忽略旧动画标志，灯光恢复白色并居中。LTC3 预设增加 FOV、灵敏度、移动模式、平滑和反向选项。旧 LTC1 和 LTC2 仍按 40 度、0.15 灵敏度和 Fly 加载，LTC1 速度为 5，LTC2 使用文件内的速度。配置保存在程序工作目录下的 `presets/ltc-名称.txt`。例如用 x64 Release 启动时通常是 `build/x64/Release/presets/`。名称允许 1 到 48 个英文字母、数字、下划线或短横线。不同构建目录的预设分开保存。

窗口内命令由 `Debug/ControlPanel.cpp` 在主线程执行。可选的外部控制台 `Debug/DebugConsole.cpp` 使用独立输入线程和单槽队列。主线程在 FreeGLUT 空闲回调中调用 Pump，再由 `Debug/CommandParser.cpp` 校验和执行。读入命令时渲染线程不用等待键盘。小型预设文件的读写仍在主线程同步完成。

## 代码导航

- `main.cpp` → `Core/Application.cpp` 创建窗口、连接事件、安排绘制并在关闭窗口时释放渲染器。
- `Input/InputManager.cpp` 把键鼠事件交给 Camera、AreaLight 和 Material。参数范围归各自对象维护。
- `Camera/Camera.cpp` 维护机位和目标点，计算自由移动、原地转向、轨道构图和投影视图矩阵。
- `Scene/AreaLight.cpp` 维护灯板几何与运动。方向键调整宽高，Page Up / Page Down 调整强度。
- `Scene/Material.cpp` 维护地板材质。方括号调粗糙度。已移除数字键 1、2 的自动变色功能。Ctrl + Shift + R 复位，Esc 在拖动时取消操作，空闲时退出。
- `Renderer/Renderer.cpp` 需要时先画灯面各点的深度图，再按 `Scene::deferred` 选一条路：先写 G-Buffer 再统一算光，或者边画边算光。最后画灯板。`Shaders/Shadow/` 是深度图用的着色器。`Graphics/` 负责 VAO、VBO、DDS 纹理和深度图数组和 G-Buffer 的生命周期。
- `Shaders/LTC/area.frag` 用 `#include` 拼起四个文件，cyGL 读取时展开：`surface.glsl` 规定一个可见点有哪些材质数据，`material.glsl` 查贴图填好它，`shadow.glsl` 算影子，`light.glsl` 的 `Shade` 算光。旧画法用它，最后画灯板也用它。`gbuffer.frag` 和 `deferred.frag` 是延迟渲染的两遍，共用同样的文件。
- `Shaders/LTC/light.glsl` 在一个全局数组里按需裁剪几何地板、局部法线和变换余弦半球，再沿边积分，最后乘 `SoftShadow` 给出的可见比例。AreaLight 提供共用轮廓，星形显示用十个三角形，光照用五个凸四边形。`Debug/DebugOverlay.cpp` 只用于旧画面回归测试。

## 验证

在项目根目录执行。测试需要支持 OpenGL 的桌面会话，输出与主程序隔离。

```powershell
msbuild .\LTC_SSAO.vcxproj /p:FrameCheck=true /p:Platform=x64 /p:Configuration=Release
Push-Location .\build\tests\x64\Release
.\FrameCheck.exe
Pop-Location
```

`Tests/FrameCheck.cpp` 校验输入、参数上下限、暂停、复位和静态场景重复绘制。还覆盖命令解析、预设回读、损坏预设、管道半行退出、依序执行及命令与直接改参的结果对比。自由相机测试包含不同帧率下的位移、斜向速度、视角和速度上下限、右键激活区域、松手、模拟失焦、命令输入与旧版预设。另覆盖 Walk 和 Fly、Q/E、平滑残留、原始输入注册、帧间隔绘制和预设兼容。隐藏窗口使用虚拟输入，真实设备上的转向手感仍需实机体验。另测试三窗布局、分隔线拖动、日志浮动、输入隔离、命令和布局恢复。测试输出 1280×820 编辑器帧和 960×540 场景 RGBA8 原始帧，原点在左下方。此次迁移另将这些帧与同一台机器的旧程序稳定帧逐一比对。常规测试不依赖旧程序或特定 GPU 的哈希值。

Phase 3 的 CheckSweepFrames 在 960×540 固定机位读取左、中、右三帧。上下半区分别取红通道值至少为 100 的像素，按红通道加权求横坐标。Phase 3 当时的 x64 实测灯板为 373.28、479.50、585.72，地板亮区为 376.93、479.50、582.07。另检查暂停、回中、红灯和单独移动相机。该测试只验证联动，Phase 4 另有线性数值检查。

## Phase 4 光照校验

| 原版 | 校正后 |
| --- | --- |
| ![原版](Docs/Phase3Center.png) | ![校正后](Docs/center.png) |

相机、灯和材质保持一致。地板移除了 1.2 倍漫反射增强和额外的 softGlow。相机位于地板下方时上表面无光照。原有显示压缩与 gamma 编码保留，材质能量分配见 Phase 6。

### 为什么保留线性角度

这两张 64×64 DDS 与作者初版同名表的载荷并不完全一致，生成版本未知。按本地表验证读取方式。横轴是粗糙度 r，GGX 参考使用 α = r²。纵轴是观察角 θ 除以 90°。用第 0 列 A 通道估计镜面方向，前 63 行与等角排列的最大角差约 0.0007°，若采用新版坐标则约 3.80°。末行接近掠射，单独通过边界测试检查。采样坐标按 (63u + 0.5) / 64 对齐像素中心。

- ltc_mat.dds 为 RGBA32F。逆矩阵按行写作 [1,0,A]、[0,B,0]、[G,0,R]。GLSL 构造函数传列。
- ltc_amp.dds 为 RG32F。R 是镜面幅度，4096 个 G 全为 0，不能直接当作 Fresnel 拟合项。加载器核对尺寸、格式、数据长度与有限值。
- 先裁掉真实地板下方的部分，再对变换后的多边形裁剪一次。凸四边形最多产生六个顶点。对相邻单位方向 u、v 累加有向边贡献。每条边贡献为夹角乘单位叉积的 z 分量，总和除以 2π。方向相反的单面光不贡献光照。

### 如何复测

按“验证”中的命令执行 FrameCheck。结果写在测试程序工作目录的 ltc-check.csv。见 [12 组实测结果](Docs/LtcCheck.csv) 和 [修正前基线](Docs/LtcBaseline.csv)。代码在 [Tests/LtcReference.cpp](Tests/LtcReference.cpp)。

固定地板点在原点，法线 +Y，视线在 YZ 平面，矩形平行 XY。实际片元着色器用 RGBA32F 输出一个像素，绕过显示映射，R 为漫反射，G 为镜面，B 为两者之和。CPU 在灯上按 256² 和 512² 网格取中点，独立累计投影立体角。分别算 Lambert、变换余弦分布和 GGX（相关 Smith，F = 1）。CPU 的 LTC 读取同一表，不调用 GPU 多边形边积分。网格加密最大变化为 0.00000254 以内，不能视为严格误差界。

| 12 组最大绝对差 | 修正前 | 修正后 |
| --- | ---: | ---: |
| GPU 漫反射与 CPU Lambert | 0.062393 | 0.000000211 |
| GPU 镜面与 CPU 对同一 LTC 分布积分 | 0.031594 | 0.0000266 |
| CPU LTC 与 CPU GGX | 0.037064 | 0.037064 |

最后一行反映近似差异，最大值在灯穿过地板的 horizon 案例。测试阈值只用于这些固定样例的回归。另测最低粗糙度、近掠射、背面、相切和双面翻转。Phase 4 的范围不包含任意模型法线、阴影、能量守恒与 GPU 性能。

资料可查 [Heitz 等人的原论文及说明](https://eheitzresearch.wordpress.com/415-2/)、[早期拟合器](https://github.com/selfshadow/ltc_code/blob/50e8988cc9628632f065ff5f486858f5d5814bc9/fit/fitLTC.cpp)、[GGX 参考](https://github.com/selfshadow/ltc_code/blob/50e8988cc9628632f065ff5f486858f5d5814bc9/fit/brdf_ggx.h) 和 [坐标更改](https://github.com/selfshadow/ltc_code/commit/fa68f58fbaad51f8ba13b66e7182338545dda7a7)。

## 依赖

`Dependencies` 内含 cyCodeBase 头文件、FreeGLUT 和 GLEW 2.3.1。许可说明见头文件、`Dependencies/freeglut/Copying.txt` 与 `Dependencies/glew/LICENSE.txt`。停靠界面采用 [Dear ImGui v1.91.9b-docking](https://github.com/ocornut/imgui/tree/v1.91.9b-docking) 的核心、GLUT 和 OpenGL3 后端，见 `Dependencies/imgui/LICENSE.txt`。无需原课程仓库、外部 GLEW 安装目录或 vcpkg。
