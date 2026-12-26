# 开发与复验

面向 GU 1.4.0，Windows x64。实测宿主为用户的 MHGUXX-Relink master-4f3d6fa1，Native ABI 17。独立 Native Mod，增加了头文件形式的 Relink SDK 工具，宿主程序保持原版。运行时不需要 Forge。

## 构建

使用 Python 3.12、FFmpeg（libopus 编码器）、libopus 动态库（通过 YUKUMO_OPUS 指定）、NumPy、Pillow、Zig、Relink 的 runtime/mod_native.h 和 sdk/runtime-mod/rmod_check.py，以及 MT_Framework_Tools 中的 MTframework_MHGU_tex.py 及其依赖。P3 输入来自用户本地 NPJB40001 镜像，使用 [TeamGDB/Yakumo](https://github.com/TeamGDB/Yakumo/tree/1d461e128a36afc71b46a4189bf5e0d717b593d6) 的读取工具取得条目 5177（P_V00A01、节点、碰撞和 TMH）、5178（几何指令和顶点）、4283（猎人动作）、4086、4087、4089、4090（NPC）。同目录放 5815 的原始 RIFF 音频 hall06.at3（含文件头共 1375252 字节，不含块尾填充）。GU 输入为本地 romfs，内部应有 nativeNX/arc。源码包不含游戏数据、存档和第三方工具。

源码包中的 Relink SDK 增量包含 sdk/runtime-mod/lib/guest_buffer.h 和 mhgu_resource.h。使用未合入该文件的宿主源码时，将增量复制到 Relink 源码的相同位置即可。游戏程序无需重编译。开发者在源码目录按实际路径运行以下命令。

```powershell
python -X utf8 package.py --scene D:/path/5177 --geometry D:/path/5178 --motion D:/path/4283 --romfs D:/path/romfs --mt D:/path/MT_Framework_Tools --relink D:/path/Relink --zig D:/path/zig.exe --out ./dist
D:/path/zig.exe cc -target x86_64-windows-gnu -O2 -I D:/path/Relink/runtime -I D:/path/Relink/sdk/runtime-mod/lib -I ./dist/YukumoHall-0.6.0 test_bath.c -o test.exe
./test.exe
```

package.py 生成自包含 GUI 安装器和手动合并用的 ZIP，均不含批处理脚本。install.c 将十个文件从 RCDATA 写到同一卷的临时目录，备份旧目录与启用清单，保留现有 ID、注释与顺序。TEST_INSTALL 仅用于空白测试目录下的安装逻辑测试。portable.c 是单独的便携启动器示例，需要按实际路径编译 DATA_DIRECTORY，保留与程序同目录的 save。它不属于通用发行包。

## 运行机制

- p3.py、build.py 和 gu.py 将导入场景转换为 GU 的 MOD、MRL、TEX。layout.py 使用统一坐标变换。地面由 5177 子文件 13 转换，剔除 39 个水面和 3 个朝下的岩石面。墙体由子文件 14 的有效边与转角重建，两处分叉手动收口，构建法线、AABB 与 grco，人物和猫使用同一地面。水面边缘沿用 P3 顶点透明度。
- lighting.py 按 SDL 轨道名、属性、类型和子类型迁移 GU 结云村的灯光及滤镜，并调整雾、泛光和颜色校正。spring.py 使用结云村水面着色器、法线、环境贴图与蒸汽网格和材质，调整透明混合及放置位置。处理位于地图资源层。对话、隐藏 HUD 与移动镜头不会移除这些资源。
- stream.h 在进入前准备五个 ARC 差异包和音频、简中台词，分支开启后只在指定路径合并。NPC 323、324 使用结云村的模型、动作与声音。502 和 503 保留 GU 服务和骨架层级，使用结云村 302 或 303 的模型。4086、4087、4089、4090 的调色板和衣服、脸部纹理按 GU 材质槽重排。进入时临时调整 base_v00 里的两处单字节索引与 npcLocateData 中的两处映射，离开恢复。游戏自身完成红色交互标识、对话选择和本地化脚本读取。原版柜台与商店的服务保持不变。
- hall.c 的 0x992728 和 0x5de4b0 只在必要时隔离浴场按键。0xb54640 经 guest_call_fp 设置猎人动作层，运行时仅在坐浴时阻止主角基础待机打断动作。p3_motion.py 解出 4283 第 6 组的 60、61、62、63、64、66，按 GU 的骨骼次序转换髋、腰、脊柱和四肢，写入 LMT 6 型四元数和 5 型位置轨道。native_poses.h 在原生动作入口临时绑定并在离开时恢复。挂接空闲事件表，避免伸展等动作触发原酒杯事件。结束伸展使用 lco_2 的 7。转换动作不可用时回退到既有 GU 片段。
- scenery.h 根据生成的顶点范围修改本分支的 MOD，检查顶点数量和字节数，按初始顶点重算，避免逐帧累积漂移。18 和 20 号贴图各为 4×4 帧序列。灯笼与光晕共用支点，33 号网格为达摩本体。除贴图外，动效的时间和幅度采用近似参数。
- 进入结云村楼梯顶端门口时，临时借用远端 ACN 动作 16，离开范围或开始转场前恢复。镜头独立于 HUD 和可操作状态。门口到楼梯沿高度过渡。village.py 对原 MOD 的 15 段三角带清空索引，替换两段墙并补上两侧和门口。
- 可选执行 python p3_motion.py D:/path D:/out，将已提供的 NPC 子文件、原始片段和键值 NPZ 导出到本地。额外研究条目为 4091、4092、4093、4278、4280、4282 和 4284。所有原始资产与生成头文件均留在本地构建目录。
- 猎人衣橱可通过 wardrobe.selection 或 hw_query_v1 报告当前自定义服装。只在原版外观下使用临时浴衣 620。自定义外观时不重写装备请求、不隐藏腰部，也不额外触发全身重绑，避免遗漏原有装备的 CTC 物理链、碰撞和附属资源。
- commands.h 借用本区的四个交互槽并按需临时切换 LobbyMsg 第 42、7 号文本指针。离开、进任务和停用时恢复。自定义 HUD 仅补充泡澡按键、完成信息和原生入口不可用时的提示。任务切换期间的角色基础数值仍可能被装备初始化覆盖。对照 Relink 的 quest_join_actor_adapter.h，在 sQuest 的阶段字段为 2、任务编号一致且本地猎人已就绪时才合并一次体力和耐力上限。联机时停止本地分支。
- 文件服务绑定依赖宿主导出的 hle_register、guest_call、ldn_net_up 和 GU 服务表。场景地址、原生动作入口和数据格式均针对实测版本，升级宿主或游戏后需要再做回归。调用 rm_mhgu_resource_borrow 读取已加载的资源，按名称和类型复核指针，避免累积引用导致从结云返回普通集会所时残留旧模型。未提交外部 PR。

- sound.py 把用户提供的 5815 音轨重封装为 48 kHz 双声道定长 Nintendo Opus。每个 20 ms 包含 240 字节编码数据和 8 字节帧头，外层偏移 16 是包长 248，内层偏移 28 为预跳过样本数。原始循环按 44100 Hz 的 667265 至 3606846（含）换算。只重定向本次集会用的两个 v00 音频路径，保留 GU 混音和音量控制。
- details.py 使用 GU 本地特效纹理和带深度测试的场景面片。起身粒子由动作计时驱动。与喝药事件的游戏逻辑独立。gu.undyed 只把 620 身体和腿部的可染布料改为本身普通布料材质。

## 回归路径

1. 隔离 HOME、存档和网络，运行 MHGU_HIDDEN 与 MHGU_CONTROL。走到尽头红帘前，确认原生双行入口。进入后开关菜单，确认视角稳定。南侧出口回到同一扇门。另从地图进普通集会所检查隔离。
2. 到前台按搜索键确认不会换衣，再按确认键，更衣不能打开对话。检查另一侧出现前的镜头和外观恢复。准备区确认到结云自宅。
3. 下水按 Y 坐下，确认原举杯键无效。短浴不加成。坐满 4 秒起身应有粒子和提示，前台按 A 返回集会区。接取 10301 后进入任务检查 140 / 150。模拟测试还覆盖加载期、受伤后禁止重复补充和保留更高数值。
4. 另用猎人衣橱自定义外观测试过门、肩部和裙摆。原生外观检查白色浴巾。
5. 使用测试存档把游戏内音乐音量调高，用 MHGU_AUDIO_WAV 记录模拟混音。抽取多段和循环后与原始音轨做互相关，确认音频包未重复。不要把录音加入源码包。
