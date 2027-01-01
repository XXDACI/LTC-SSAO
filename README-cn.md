[English](README.md) | **简体中文**

# LTC + SSAO

一个 OpenGL 实时渲染项目，从 CS5610 期末演示独立出来，主要做了两件事。

- **[LTC 面光源](#ltc-面光源)**：有真实形状和大小的灯，照亮地板和模型，影子随灯的大小变软，最多四盏。
- **[SSAO](#ssao)**：先把每个像素的表面记进 G-Buffer，再找出缝里和角落这些环境光不容易照到的地方，把它们压暗。

![一盏橙灯、一盏蓝灯，单独开和一起开](Docs/Phase15/lights.jpg)

导入模型、摆放、相机和面板这些两边都用到的功能，写在[编辑器与场景](#编辑器与场景)。

## 下载和运行

需要 64 位 Windows，以及支持 GLSL 3.30 和 OpenGL 兼容模式的显卡驱动。

1. 安装 Visual Studio 2026，勾选 **使用 C++ 的桌面开发**，它带有 MSVC v145 和 Windows SDK。其他库都在项目里，不用另外装。
2. 在 GitHub 页面点 **Code → Download ZIP**，下载后全部解压。
3. 双击 `LTC_SSAO.slnx`，在上方选 **Release** 和 **x64**，按 **Ctrl + F5**。要调试就选 Debug，按 F5。
4. 程序打开后点 **Scene → Model demo**，在画面里按住右键，用鼠标和 W A S D 移动。

也可以不打开 Visual Studio 界面，用命令编译和运行。

在 Developer PowerShell 里进入项目根目录，执行以下命令。

```powershell
msbuild .\LTC_SSAO.slnx /p:Platform=x64 /p:Configuration=Release
Push-Location .\build\x64\Release
.\LTC_SSAO.exe
Pop-Location
```

每次生成都会把 shader 和素材复制到 exe 旁边。改 shader 时改项目里的，不要改 `build` 下的副本。

## LTC 面光源

一盏有面积的灯，照出来的亮度是把灯上每个点的光全部加起来。LTC（Linearly Transformed Cosines，线性变换余弦）能直接算出这个总和，不用在灯上随机取点，所以没有随机噪点。影子再用深度图单独算。

### LTC 怎么算

**难点**。表面上一点收到的光，是对整块灯 P 做积分：

```math
L = \int_{P} f(\omega_v, \omega_l)\,\cos\theta_l \; d\omega_l
```

f 是 GGX 这样的反射模型，它没有能直接套用的积分公式。随机取点能算，但会有噪点，也更慢。

**办法**。余弦分布在多边形上的积分是有公式的。LTC 用一个 3×3 矩阵 M，把余弦分布拉伸、压扁成接近 GGX 的样子。反过来，用 M 的逆矩阵去变换灯的顶点，就能把难的积分换成简单的那个：

```math
\int_{P} D(\omega)\,d\omega = \int_{M^{-1}P} D_{\cos}(\omega)\,d\omega
```

右边只要沿着多边形的边走一圈就能算完，每条边贡献“夹角 × 法向的 z 分量”：

```math
E = \frac{1}{2\pi}\sum_{i} \theta_i \, \left(\frac{v_i \times v_{i+1}}{\lVert v_i \times v_{i+1} \rVert}\right)_{z}
```

**一个像素的步骤**

```mermaid
flowchart LR
  A[灯的顶点] --> B[转到表面的<br/>局部坐标]
  B --> C[裁掉表面<br/>下方的部分]
  C --> D[漫反射<br/>沿边积分]
  C --> E[高光<br/>乘 M 的逆矩阵]
  E --> F[再裁一次<br/>沿边积分]
  F --> G[乘幅度和<br/>Fresnel]
  D --> H[乘影子比例<br/>相加]
  G --> H
```

| 技术点 | 做法 | 代码 |
| --- | --- | --- |
| 查表 | 按粗糙度和观察角从 64×64 的表里取矩阵，另一张表取高光的幅度和 Fresnel 项 | `Shade` |
| 裁剪 | 多边形在表面以下的部分不发光，要切掉。切一次最多多一个顶点 | `ClipAbove` |
| 沿边积分 | 夹角用 `atan(s, dot)`，不用 `acos`，方向很接近或张得很开时也稳定 | `IntegrateEdge` |
| 星形灯 | 星形是凹的，不能直接裁，所以拆成五个凸四边形分别算 | `LTC_Evaluate` |
| 提速 | 顶点放在一个全局数组里就地裁剪，不在函数之间复制，画面逐字节不变 | `poly` |
| 能量 | 高光拿走多少，漫反射就少多少，避免表面反射的光比收到的还多 | `Shade` |

代码都在 `Shaders/LTC/light.glsl`。

### 灯的形状与旋转

![矩形、圆盘、椭圆、三角形、正多边形和星形](Docs/Phase7/shapes.png)

在 **2. Area Light → Shape** 里换形状，下面的滑条调大小和角度。圆盘和椭圆用 32 边形近似，灯的背面不发光。点 **Scene → Star demo** 直接看星形灯。

![上方灯板，下方地板。从左至右为初始、滚转、组合旋转、重置后提高粗糙度](Docs/Phase7/rotation.png)

### 移动面光源

点 **Play sweep**，灯以现在的位置为中心左右来回走，8 秒一圈。拖 **Cycle** 可以停在任意位置。

| 左 | 中 | 右 |
| --- | --- | --- |
| ![左](Docs/left.png) | ![中](Docs/center.png) | ![右](Docs/right.png) |

### 多盏面光源

最多 4 盏灯，每盏都有自己的影子。

![移动、旋转、缩放，最后复制一盏再拖开](Docs/Phase15/handles.jpg)

- **Add light** 加一盏，**Duplicate** 复制，**Delete light** 删除。列表里行首的勾是开关。
- 双击列表里的一行可以改名字，比如 `Key light`。回车或点别处确定，**Esc** 取消，清空就变回 `Light 1` 这样的编号。名字会存进预设。只能用英文、数字和符号。
- 在画面里点一下灯板就选中它，用法和[摆模型](#在视口里摆放模型)一样。
- **Warm / cool** 和 **Orange / blue** 一点就在模型两侧摆好两盏灯。

![左边 Warm / cool，右边 Orange / blue](Docs/Phase15/pairs.jpg)

**怎么算**。光可以直接相加，所以每盏灯画一遍，用混合（Blending）加上去。环境光只在第一遍算，灯再多，暗处也不会变亮。每盏灯有自己的一叠深度图，只有动过的那盏重画。

**耗时**。RTX 5090 笔记本显卡，1920×1080，只含场景渲染。第一盏 32 个影子点，后加的 16 个。

| 灯 | 茶壶 | 花瓶 | 花瓶，一直转动 | 深度图显存 |
| --- | --- | --- | --- | --- |
| 1 盏 | 2.7 ms | 2.9 ms | 5.5 ms | 128 MiB |
| 2 盏 | 5.3 ms | 4.8 ms | 8.5 ms | 192 MiB |
| 3 盏 | 6.0 ms | 6.8 ms | 11.1 ms | 256 MiB |
| 4 盏 | 7.7 ms | 9.3 ms | 13.2 ms | 320 MiB |

### 软阴影

![左边 1 个点，右边 32 个点](Docs/Phase19/soft.png)

加载一个模型，影子默认就开着。灯越大，影子越软。贴近物体的影子清楚，越远越淡。

![左边小灯，右边大灯](Docs/Phase19/size.png)

- **2. Area Light → Shadow points**：灯面上取多少个点，1 到 64，第一盏默认 32。越多越准，也越慢。
- **3. Shadows & AO**：影子的开关和 Bias。Bias 太小会出现条纹，太大影子会跟物体脱开。

#### 影子怎么算

LTC 假设灯和表面之间没有东西挡着，所以要另外算“灯有多少露出来”，再乘到 LTC 的结果上。

1. **在灯面上取点**。按向日葵的螺旋排列，方向用黄金比例，离中心的距离取平方根，这样从中间到边缘一样密。六种形状都适用（`AreaLight::SurfacePoints`）。
2. **每个点画一张深度图**。存进一个 Texture Array，32 位深度，视野按模型的包围球收紧。1 个点用 2048²，更多点用 1024²。灯、模型和点数都没变时不重画，只转镜头不增加这部分开销（`Renderer::DrawShadowMaps`）。
3. **找挡光的东西**。每个点代表灯上的一小块。先查 8 个位置，算出挡光物的平均远近。
4. **算软边的宽度**。和 PCSS 一样用相似三角形，挡光物离表面越远，边越宽：

```math
w_{\text{edge}} = w_{\text{patch}} \cdot \frac{d_{\text{surface}\to\text{blocker}}}{d_{\text{blocker}\to\text{light}}}
```

5. **PCF 平均**。在这个宽度里查 16 次，取平均。每个点的软边正好接上下一个点的影子，所以看不出一层一层（`PatchVisibility`）。
6. **按亮度加权**。灯上不同位置对漫反射和高光的贡献不一样，所以分别加权，得到两个比例，再分别乘 LTC 的漫反射和高光（`SoftShadow`）。
7. **跳过不可能有影子的像素**。灯和模型各用一个球包住，连线碰不到模型的像素直接算全亮（`MayBeShadowed`）。

代码在 `Shaders/LTC/shadow.glsl`。

![以前只有硬边叠在一起，现在每个点有软边，右边是 800 个点的标准答案](Docs/Phase19/blend.png)

#### 修过的瑕疵

**贴地的锯齿**。物体贴着地面时，软边比深度图的一格还窄，格子就露出来成了锯齿。现在不够 3 格的部分，让查询位置沿深度图再散开来补足（`MIN_WIDTH`）。

![上面修之前，中间修之后，下面是 512 个点的参考](Docs/Phase19/foot.png)

**明暗交界处的黑块**。以前按平的三角形判断影子，交界处会出现一格一格的黑块（Shadow Terminator）。现在模型表面用和光照相同的平滑法线。

![左边修之前，中间修之后，右边关掉影子](Docs/Phase19/smooth.png)

#### 影子的耗时

RTX 5090 笔记本显卡，1920×1080，一盏灯，32 个影子点，只含场景渲染。LTC 改成在全局数组里就地裁剪以后，快了 5 到 7 倍，画面不变。花瓶两行是网格加密前量的，现在会慢一些。

| 画面 | 改之前 | 改之后 | 帧数 |
|---|---|---|---|
| 茶壶 | 17.2 ms | 2.4 ms | 58 → 418 |
| 花瓶与近处大灯 | 34.0 ms | 5.9 ms | 29 → 171 |
| 同上，凑近影子 | 54.9 ms | 10.2 ms | 18 → 98 |

### 地板材质与视差

![石砖地板](Docs/Phase5/demo.png)

点 **Scene → Floor demo** 看石砖特写。在 **5. Floor Material → Surface** 里换木板、瓷砖、混凝土、金属等材质，六种贴图（底色、法线、粗糙度、金属度、AO、高度）都能换成自己的。

| 平面 | 加法线贴图 | 再加视差 |
| --- | --- | --- |
| ![平面](Docs/Phase5/flat.png) | ![法线](Docs/Phase5/normal.png) | ![视差](Docs/Phase5/stone.png) |

- **法线贴图**：改变每个像素的朝向，让平面看起来有凹凸。
- **视差贴图（POM）**：沿着视线在高度图里一步一步找交点，砖缝会随视角移动。它只改贴图的位置，不改变几何和轮廓。

### 斜视反射与能量分配

越斜着看，表面反光越强，这就是 Fresnel。左边关闭，右边开启。

| 关闭 | 开启 |
| --- | --- |
| ![关闭](Docs/Phase6/fresnelOff.png) | ![开启](Docs/Phase6/fresnelOn.png) |

高光的比例查表得到，R 和 G 是预先算好的两个值。C 是高光的分布落在表面上方的比例。高光拿走多少，漫反射就少多少：

```math
k_S = F_0 R + (1 - F_0)\,G
```

```math
k_D = \text{base} \cdot (1 - \text{metallic}) \cdot (1 - k_S\,C)
```

**远处的倒影**。从远处斜看粗糙的木地板时，只用一个 LTC 不够准，所以再加一个专门拟合 Fresnel 的 LTC，两个按比例混合。左边关闭，右边开启，从上到下越来越远。

![木地板同机位比较](Docs/Phase6.1/wood-comparison.png)

## SSAO

平常的环境光到处一样亮，所以缝里和壶底看起来像飘着。SSAO（Screen Space Ambient Occlusion，屏幕空间环境光遮蔽）只用屏幕上已经有的深度和法线，估计每个像素周围有多挤，再把挤的地方的环境光压暗。

### 一帧怎么画

```mermaid
flowchart LR
  A[每盏灯的<br/>深度图] --> B[G-Buffer<br/>记下表面]
  B --> C[SSAO<br/>撒 32 个点]
  C --> D[横着抹平]
  D --> E[竖着抹平]
  E --> F[每盏灯铺一次<br/>全屏光照]
  F --> G[画灯板]
  G --> H[HDR<br/>后处理]
```

SSAO 需要每个像素的位置和法线，所以先做 G-Buffer，再做 SSAO。每盏灯的结果用混合加在一起，环境光只在第一盏灯那遍算，SSAO 也只乘在那里。

### G-Buffer 与延迟渲染

![左上颜色，右上法线，左下深度，右下算完光的画面](Docs/Phase12/gbuffer.jpg)

以前画到一个像素就马上算光（Forward）。花瓶挡住的地板也算过一遍，然后被盖掉。现在分两遍（Deferred）：第一遍只记下每个像素最前面是什么，第二遍再给每个像素算一次光。画面不变，近看花瓶时快两到三倍。

**View → Deferred rendering** 可以切回旧画法对比。旧画法没有 SSAO，其他画面几乎一样。

**每个像素存什么**。一共 16 字节。

| 表 | 格式 | 内容 |
|---|---|---|
| Base | SRGB8_ALPHA8 | 颜色、金属度 |
| Normal | RG16 | 世界空间法线，八面体编码 |
| Material | RGB10_A2 | 粗糙度、AO、F0 的平方根、编号（0 背景，1 地板，2 模型） |
| Depth | DEPTH24 | 深度，位置由它算回来 |

**省空间的办法**

- **不存位置**，从深度算回来，省一张图。
- **法线只存两个数**。把球面折成八面体再摊平成正方形，两个 16 位就够（Octahedral Encoding）。
- **F0 存平方根**。常见的 F0 很小，开方以后小的数值分得更细。
- **编号只用 2 位**，和粗糙度、AO、F0 挤在同一张图里。

**耗时**。RTX 5090 笔记本显卡，1920×1080，32 个影子点，只含场景渲染。

| 画面 | Forward | Deferred | 帧数 |
|---|---|---|---|
| 空的纯色地板 | 0.26 ms | 0.32 ms | 3812 → 3088 |
| 茶壶 | 1.34 ms | 1.26 ms | 746 → 793 |
| 整个花瓶，4×4 的灯 | 3.28 ms | 1.56 ms | 305 → 643 |
| 花瓶近看 | 7.41 ms | 3.50 ms | 135 → 286 |
| 花瓶放大 3 倍近看 | 12.98 ms | 4.25 ms | 77 → 235 |

没有东西被挡住时没得省，所以空地板反而慢一点。

### 找出很挤的地方

![左边平常的画面，右边只看 SSAO](Docs/Phase13/ssao.jpg)

白是空旷，越暗越挤。加载一个模型，点 **View → Show SSAO only** 就能看到右边的画面。

#### 怎么撒点

代码在 `Shaders/SSAO/ssao.frag`，每个像素做这几步：

1. **算回位置**。不存位置，用深度 d 和远近平面 n、f 算出离相机多远，再按像素在屏幕上的位置得到 XY：

```math
z = \frac{n f}{f - d\,(f - n)}
```

2. **撒 32 个点**。沿着法线，在表面上方的半球里均匀撒开，方向按黄金比例转，远近混着取。
3. **逐个检查**。把点投影到屏幕上，看那里的深度是不是比这个点更近。更近就说明它被挡住了。
4. **排除太远的东西**。比半径远的慢慢不算，超过两倍就完全不算，否则前面的物体会给远处的背景描一圈黑边。
5. **留一点余量**。深度图有精度限制，表面越斜、越远，允许的误差越大，否则平地会自己挡自己。

```math
\text{openness} = 1 - \frac{1}{32}\sum_{i=1}^{32} \text{blocked}_i
```

相邻像素的点转不同的角度，高低和远近也错开，每 8 × 8 个像素重复一次，顺序用 Bayer 排列。只转角度的话，每个点会在暗处留下一道棱。半径是模型最长边的四分之一，跟着 Scale 走。地板用平的法线，砖缝不影响它。结果写进 `GBuffer` 的一张 R8 纹理。

#### 怎么抹平网点

撒的点每 8 × 8 个像素重复，会留下一粒一粒的网点。`Shaders/SSAO/blur.frag` 先横着、再竖着各平均 9 个像素，两张 R8 纹理轮流用。分两遍每个像素只读 18 次，一次读完整的 9 × 9 要 81 次。两头算半票，8 种刚好各算一次。

直接平均会把暗带过物体的边，所以三种邻居不算：

- 不是同一种东西（地板或模型）
- 不在这个像素的切面上
- 法线朝向差得多

![左边没抹平，中间不管边直接平均，右边是现在用的](Docs/Phase13/blur.jpg)

### 乘进环境光

![左边没乘，右边乘了。上面 Ambient 0.02，下面 0.1](Docs/Phase14/ssao.jpg)

只有环境光变暗，灯直接照的光、反光和影子都不变：

```math
\text{color} = \sum_{\text{lights}} \text{direct} + k_D \cdot \text{ambient} \cdot \text{AO}_{\text{map}} \cdot \text{openness}^{\,\text{strength}}
```

环境光是 **2. Area Light → Ambient**，默认 0.02。拖到 0.1，SSAO 看得最清楚。

### 调整 SSAO

![上面 Strength 关、1、4，下面 Radius 0.1、0.5、2](Docs/Phase14/sliders.jpg)

在左侧 **3. Shadows & AO** 里调。

- **Enable SSAO** 开关。
- **Radius** 看多远，0.1 到 2，默认 0.5。小的只剩窄缝，大的摊得很开。
- **Strength** 多黑，0 到 4，默认 1。空旷的地方始终不变。

SSAO 在 1080p 下大约多花 1 到 1.7 毫秒，没有模型时自动跳过。

## 编辑器与场景

![三窗编辑器](Docs/Docking.png)

左边是参数面板，右上是画面，右下是日志和命令。窗口和栏目都能拖动换位置。**F1** 只看画面，**F2** 恢复布局，**F11** 全屏。

### 界面语言

第一次打开是英文。点 **Language → 中文**，菜单、面板和悬停提示马上换成中文，下次打开还是中文。命令和它的回答只有英文。鼠标停在不容易看懂的控件上，会出现说明。

### 模型选择与导入

在 **4. Model → Source** 选内置的花瓶、茶壶或圆环，或者点 **Import OBJ / FBX...** 打开自己的文件。模型会自动缩放到合适的大小。只支持静态模型，不读模型自带的贴图和动画，单个文件最大 128 MiB。

### 在视口里摆放模型

![移动、旋转和等比缩放](Docs/Phase11.1/modes.png)

点一下模型选中它，点空白处取消。

| 按键 | 作用 |
| --- | --- |
| **W** / **E** / **R** | 移动 / 旋转 / 等比缩放 |
| **Space** | 换下一个工具 |
| **F** | 把镜头对准模型 |
| **Esc** | 拖动时取消这一次 |

### 撤销和重做

![左边原来的样子，中间挪走了橙灯，右边撤销以后](Docs/Phase11.1/undo.jpg)

**Ctrl + Z** 撤销，**Ctrl + Y** 重做，最多 100 步。灯、模型、地板、影子、SSAO 和曝光的改动都能退，镜头不能。

### 自由相机

按住右键转头，**W A S D** 移动，**Q** 下降，**E** 上升，滚轮调速度，松开右键就停。视野、灵敏度和 Walk / Fly 模式在 **1. Camera** 里调。

### HDR 与后处理

画面先用浮点数（HDR）计算，最后一步依次做曝光、色调映射（Reinhard / ACES / Linear）和 Gamma 校正，再加抖动，减少暗处的色带。都在 **6. Post Processing** 里调。

![从左到右为 Reinhard、ACES、Linear](Docs/Phase8/tones.png)

暗处的色带，上面关掉抖动，下面打开，对比度调高：

![上面关掉抖动，下面打开](Docs/Phase8/compare.png)

### 预设

在 **Presets** 里填名字，点 **Save** 保存灯、地板、影子、SSAO、曝光和相机。模型不保存。

### Debug Log 命令

面板上的参数也能用命令改。在右下角 **Debug Log** 底部的输入框里打一行，按回车。

```text
light.add
light.width 4
light.width
save wide
load wide
```

写数字是修改，不写就是查看现在的值。输入 `help` 看全部命令。

<details>
<summary>展开命令表</summary>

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

</details>

## 代码导航

| 位置 | 内容 |
| --- | --- |
| `Core/`、`Input/`、`Camera/` | 窗口、键鼠和相机 |
| `Scene/` | 灯、材质、影子和 SSAO 的参数，撤销记录 |
| `Renderer/Renderer.cpp` | 一帧的顺序：深度图、G-Buffer、SSAO、光照、灯板、后处理 |
| `Shaders/LTC/light.glsl` | LTC 光照 |
| `Shaders/LTC/shadow.glsl` | 软阴影 |
| `Shaders/LTC/gbuffer.frag`、`deferred.frag` | 延迟渲染的两遍 |
| `Shaders/SSAO/` | 撒点和抹平 |
| `Shaders/Post/` | 后处理 |
| `Model/` | 读取 OBJ 和 FBX |
| `Debug/` | 面板、界面语言、命令和摆放手柄 |

## 依赖与参考

- [FreeGLUT](Dependencies/freeglut/Copying.txt)、[GLEW](Dependencies/glew/LICENSE.txt)、[Dear ImGui](Dependencies/imgui/LICENSE.txt)、[ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo)、[ufbx](Dependencies/ufbx/LICENSE) 和 cyCodeBase，都在 `Dependencies` 里。
- 地板贴图的来源见 [CREDITS.md](Assets/Floors/CREDITS.md)。茶壶模型来自 Cem Yuksel。
- LTC：[Heitz 等人的论文及说明](https://eheitzresearch.wordpress.com/415-2/)、[拟合代码](https://github.com/selfshadow/ltc_code)。
- ACES：[Narkowicz 的近似曲线](https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/)。
