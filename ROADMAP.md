# LTC + SSAO 开发路线图

| 阶段 | 内容 | 状态 |
| --- | --- | --- |
| 0 | 代码架构重构 | 已完成 |
| 1 | Dear ImGui Docking 三窗编辑器、离屏视口和 Debug Log 参数控制 | 已完成 |
| 2 | [UE 风格相机](README.md#自由相机)，按住视口右键时启用 WASD、鼠标观察和滚轮调速 | 已完成 |
| 2.1 | 相机操作优化，含可调视野与灵敏度、Walk/Fly、Q/E、Raw Input 和帧时间图 | 已实现，手感待反馈 |
| 3 | [固定材质、移动面光源](README.md#移动面光源)，移除独立颜色动画，支持暂停、定位与预设回读 | 已完成 |
| 4 | [核对 LTC 拟合表、积分与参考结果](README.md#phase-4-光照校验)，修正地板提亮和半球裁剪 | 已完成 |
| 5 | [PBR 材质系统、地板材质导入、法线贴图与 POM](#phase-5) | 已完成 |
| 6 | [Fresnel 与能量守恒](#phase-6) | 已完成，保留有限灯拟合误差说明 |
| 7 | [面光源参数与变换，含形状切换和左右旋转](#phase-7) | 已完成 |
| 8 | HDR / Tone Mapping / Post Processing，含[暗部色带](#phase-8) | 已完成 |
| 9 | [运行时模型加载](#phase-9) | 已完成，首版静态 OBJ |
| 9.1 | [模型初始落点、独立取景与相机默认速度](#phase-91) | 已完成 |
| 10 | 模型管理界面，选择、替换、清除 | 已有，11.1 复测通过 |
| 11 | 模型变换，支持位置调整与替换后复位 | 已有，11.1 复测通过 |
| 11.1 | [视口 Transform Gizmo](#phase-111) | 九项已完成，五项可选功能不做 |
| 12 | [G-Buffer 与延迟渲染](#phase-12) | 已完成 |
| 13 | [SSAO](#phase-13) | 已完成 |
| 14 | [SSAO 与 LTC 集成](#phase-14)，模型加载后自动参与 SSAO | 已完成 |
| 15 | [多盏面光源](#phase-15) | 已完成 |
| 19 | [面光源阴影](#phase-19) | 已完成，含硬阴影与软阴影 |

## Phase 5

- [x] **PBR 材质基础**。共用 Base Color、Metallic、Roughness 和 F0 参数，支持材质预设、Debug Log 命令和旧场景预设回读。
- [x] **地板材质选择与导入**。保留纯色地板，提供内置可平铺材质。允许从本机选择、替换和清除自定义贴图，支持 Base Color、Normal、Roughness、Metallic、AO 和 Height。缺少可选贴图时使用默认参数。
- [x] **法线贴图（Normal Mapping）**。在 LTC 光照中使用纹理提供的表面朝向，支持开关、法线强度、UV 平铺和偏移。
- [x] **视差遮蔽映射（Parallax Occlusion Mapping，POM）**。通过高度贴图表现斜视时的砖缝和纹理深度。提供独立开关和高度缩放。缺少高度图或关闭 POM 时保留法线贴图效果。保持地板网格和碰撞形状不变。
- [x] **面板与验证**。在 Control Panel 的 Floor Material 中提供上述控制，数值和开关同步到 Debug Log，保存及恢复材质配置。固定材质和照明，分别对比平面、仅法线、法线加 POM。再移动灯光检查高光，低角度横移相机检查视差。

## Phase 6

- [x] 补齐与原始等角 LTC 矩阵配套的 Schlick 幅度，按实际半球覆盖分配镜面与漫反射，保留材质贴图。
- [x] Floor Material 开关、material.fresnel 命令、LTC6 存档及旧版兼容。
- [x] 同机位对照、12 组线性参考、126 组平坦表面白炉回归，记录掠射角的近似误差。见 [验证结果](Docs/Phase6/fresnel-check.csv)。

### Phase 6.1  远景反光修正

- [x] 拆分有限面光源的 Schlick 方向分布，按缩小后的法线分散程度过滤镜面反光。支持 Refine 开关与 LTC7 预设。
- [x] 验证同方向距离变化、移灯、固定高度后退和低灯反例。见[数值](Docs/Phase6.1/reflection.csv)与[实景对照](Docs/Phase6.1/wood-comparison.png)。

- [x] 木地板方案 A。调节底色、粗糙度和 F0，保持零补光。新增 Albedo gain 与 LTC8 兼容读写。[同机位对照](Docs/Wood/comparison.png)

## Phase 7

- [x] **六种面光源**。矩形、圆盘、椭圆、三角形、正多边形和实心五角星。圆盘和椭圆为 32 边近似。支持尺寸、边数、星形内外半径控制。
- [x] **旋转**。Yaw、Pitch、Roll 和 Reset rotation，保留独立平移动画。
- [x] **光照联动**。共享轮廓、星形分区积分、单面发光与三次裁剪。面板、命令、LTC9 及旧档兼容。
- [x] **验证**。Scene → Star demo。[形状对照](Docs/Phase7/shapes.png) · [旋转与粗糙度](Docs/Phase7/rotation.png) · [24 组积分](Docs/Phase7/shape-integrals.csv)。

## Phase 8

- [x] **HDR 与后处理**。灯板和地板写入线性 RGBA16F，由独立全屏 pass 完成曝光、色调映射和 Gamma 2.2 编码，最后输出 SDR 8-bit。
- [x] **面板与预设**。Exposure、Reinhard / ACES fit / Linear、Reset post、LTC10 起保存，LTC1–9 回读。[面板](Docs/Phase8/panel.png) · [同机位木地板对照](Docs/Phase8/tones.png)
- [x] **消除地板反光暗部的可见色带（Color Banding）**。默认开启静态 IGN，配合三角分布和原生 DPI 渲染。[同灰段复测](Docs/Phase8/revision.png)从初版最长 62 像素降到 10 像素。在 View 或 Debug Log 输入命令切换。同机位 8×8 块均值的平均绝对误差由 0.16248 降至 0.02071 级。连续静帧一致，未照亮区域保持黑色。显示设备与压缩链路仍可能引入色带。[放大对比](Docs/Phase8/compare.png)

## Phase 9

- [x] 运行时导入静态 Wavefront OBJ，合并分组、三角化、法线补算、GPU 索引绘制。独立的纯色模型材质接入现有 LTC 和 HDR。示例入口为 Scene → Model demo。
- [x] Debug Log 支持 model.load、model.info、model.view、model.color、model.roughness 和 model.clear。失败保留当前模型，Phase 9.1 起由用户主动取景。LTC10 不保存模型。
- [x] [编辑器实测](Docs/Phase9/editor.png) · [光照与机位](Docs/Phase9/compare.png) · [粗糙度和颜色](Docs/Phase9/material.png)。模型管理面板和手动变换已在 Phase 10、11 完成，SSAO 见 Phase 13。

### Phase 9.1

- [x] 成功加载或替换后，底面中心落在 (0, 0, 2)。普通导入保留场景设置，示例使用侧后方的灯。加载和清除保留相机全部设置。
- [x] [Scene → Focus model 与 model.view](Docs/Phase9/focus.png) 单独取景，保留用户视野、速度、模式与鼠标设置。相机启动和重置速度为 20。
- [x] 通过自定义机位、替换、清除、30° 窄视野、菜单输入与 GPU 画面对照。模型管理和变换已在 Phase 10、11 完成。[当时没有地面投影](Docs/Phase9/shadow.png)，已在 [Phase 19](#phase-19)补上。

## Phase 11.1

- [x] 11.1.1 集成 ImGuizmo，复用编辑器视口、相机和模型数据。
- [x] 11.1.2 可见像素拾取，点空白取消。
- [x] 11.1.3 世界轴移动和双轴平面移动。
- [x] 11.1.4 三轴旋转。
- [x] 11.1.5 等比缩放。
- [x] 11.1.6 视口工具栏。
- [x] 11.1.7 W/E/R、Space、F、Esc 和右键飞行隔离，Ctrl + Shift + R 全部重置。
- [x] 11.1.8 面板数值双向同步。[操作指南](README.md#phase-111--在视口里摆放模型) · [实测图](Docs/Phase11.1/modes.png)

- [x] 11.1.13 Undo / Redo，Ctrl + Z 和 Ctrl + Y，菜单 Edit。[操作指南](README.md#撤销和重做) · [实测图](Docs/Phase11.1/undo.jpg)

以下五项不做（2026-12-30 由用户决定）。编号保持不变，Phase 11 到此收尾。

- 11.1.9 World / Local 切换（不做）
- 11.1.10 Snapping（不做）
- 11.1.11 Ground Lock（不做）
- 11.1.12 Selection Outline（不做）
- 11.1.14 隐藏操作工具的展示模式（不做）

## Phase 12

- [x] 第一步，拆分 shader。材质、影子、光照各成一个文件，深度改成纹理。画面逐字节不变。
- [x] 第二步，G-Buffer。先记每个像素的表面，再统一算光，旧画法保留为开关。每像素 16 字节，近看花瓶时快两到三倍。[操作指南](README.md#phase-12--先记表面再算光) · [存下来的表](Docs/Phase12/gbuffer.jpg)
- [x] 第三步，模型的环境光。模型和地板共用 Ambient，默认由 0 改为 0.02，SSAO 以后只减弱它。[前后对比](Docs/Phase12/ambient.jpg)

## Phase 13

- [x] 第一步，只算不用。每个像素撒 16 个点，算出周围有多挤，View 菜单里能把结果画成灰色来看。平常的画面不变。[操作指南](README.md#phase-13--ssao) · [实测图](Docs/Phase13/ssao.jpg)
- [x] 第二步，抹平网点，不跨过物体的边。[对比图](Docs/Phase13/blur.jpg)

## Phase 14

- [x] 第一步，SSAO 乘进环境光，灯直接照的光不动。模型加载后自动生效。[操作指南](README.md#phase-14--ssao-乘进环境光) · [前后对比](Docs/Phase14/ssao.jpg)
- [x] 第二步，开关、Radius 和 Strength 滑条，ssao 命令和 LTC13 预设。用不上时自动跳过，茶壶和花瓶当时多花 0.7 到 1.1 ms。[滑条效果](Docs/Phase14/sliders.jpg) · [面板](Docs/Phase14/panel.png)
- [x] 第三步，暗处平滑。点从 16 个加到 32 个，高低和远近错开，抹平加宽并拆成横竖两次，壶底不再有一道一道的棱。茶壶和花瓶共多花 1.0 到 1.7 ms。[前后对比](Docs/Phase14/steps.jpg)

## Phase 15

最多 4 盏灯，每盏都有自己的影子。[操作指南](README.md#phase-15--多盏面光源)

- [x] 第一步，把一盏灯改成一组灯。每盏灯单独算一遍，结果相加。面板还只有一盏灯，画面逐字节不变。
- [x] 第二步，能加灯。列表、添加、删除、开关、位置和 LTC14 预设，新灯一加出来就有影子。[两盏灯照花瓶](Docs/Phase15/lights.jpg) · [面板](Docs/Phase15/panel.png)
- [x] 两个现成的灯光。Area Light 里一点就在模型的左后和右后摆好两盏灯，都带影子。[柔和暖冷与浓橙蓝](Docs/Phase15/pairs.jpg)
- [x] 第三步，复制灯，在视口里点选灯，用手柄移动、旋转和缩放。[四种操作](Docs/Phase15/handles.jpg)

## Phase 19

- [x] 第一步，硬阴影。从灯的中心画一张深度图，影子落在地板和模型自己身上。含面板开关、Bias、Reset、Debug Log 命令和 LTC11 预设。[操作指南](README.md#phase-19--模型的影子) · [实测图](Docs/Phase19/shadow.png)
- [x] 第二步，软阴影。从灯面上 1 到 64 个点各画一张深度图，按漫反射和镜面反射分别加权后与 LTC 合成，影子随灯的大小变软。含 Area Light 的 Shadow points 滑条、light.points 命令和 LTC12 预设。[1 个点与 32 个点](Docs/Phase19/soft.png)
- [x] 第三步，消除重影。每个点的影子加一条随距离变宽的 PCF 软边，相邻的影子连成一片。1 个点仍是硬影子。[前后对比](Docs/Phase19/blend.png)
- [x] 第四步，消除模型身上一格一格的黑三角。影子改用与光照相同的平滑法线。[前后对比](Docs/Phase19/smooth.png)
- [x] 第五步，提速。LTC 的多边形改在一个全局数组里就地裁剪，不再按值复制，画面不变。茶壶、花瓶等三个画面快 5 到 7 倍。[耗时表](README.md#phase-19--模型的影子)
- [x] 第六步，花瓶网格加密到 3 倍，消除亮面上的淡格子。[前后对比](Docs/Phase19/vase.png)
- [x] 第七步，消除贴地影子边上的小锯齿。软边至少有深度图的 3 格宽，放大的模型和小灯也一样。[前后对比](Docs/Phase19/foot.png)
- [x] 第八步，消除花瓶凹槽里漏光的细条纹。光擦着表面时，深度的斜度修正加上限。[前后对比](Docs/Phase19/grooves.png)
- [x] 面板调整。Shadows 改名为 Shadows & AO，移到 Area Light 和 Floor Material 之间，后面各栏编号顺延。[面板](Docs/Phase19/panel.png)
- [x] 面板栏目可以拖动换顺序，栏里的小分类也可以。顺序存进布局文件，View 菜单里能恢复默认。[拖动](Docs/Phase19/order.png)

## 已知问题

- [ ] **影子里的砖缝有亮的细线**。只在单独画出影子的遮挡比例时看到，平常的画面里几乎看不出，原因没有查。条件：Model demo 的花瓶，石头地板（`material.preset stone`），关掉灯光移动，默认的 32 个影子点，相机在花瓶旁约 7 个单位、yaw -35、pitch 22。位置：花瓶投在地板上的影子里，靠外的半影一带的砖缝。
