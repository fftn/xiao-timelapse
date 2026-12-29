# AirS3 R19 外壳

R19 上盖保留中央镜头窗口。底壳带双挂绳环，内托用于定位板卡，独立背托用于支撑摄像头与 TF 卡附近的组件。模型按当前 OV3660、Sense 扩展板和电池布局制作，零件尺寸以毫米计。

| 文件 | 用途 |
| --- | --- |
| [AirS3_R19.FCStd](AirS3_R19.FCStd) | FreeCAD 装配模型，可检查零件和干涉 |
| [Build.FCMacro](Build.FCMacro) | 用代码参数修改外壳并重新生成 CAD 和 STL |
| [Case.step](Case.step) | 外壳零件的 STEP 交换模型 |
| [Print](Print) | 底壳 Tray、上盖 Cover、板卡内托 Carrier 和背托 Saddle 的 STL |
| [validation.txt](validation.txt) | R19 建模时的几何检查记录 |

## 打印与装配

用适配自己打印机和耗材的切片配置导入 STL。只更换上盖时打印 `Cover.stl`。新装配先试放内托、板卡和背托，确认 TF 卡、USB-C 插头和摄像头排线的空间，再试扣上盖。挂绳穿过底壳两侧的环。此处提供的模型用于重新切片，打印装配公差以实物为准。

## 修改和重新生成

直接在 FreeCAD 打开 FCStd 可查看装配。修改参数后重新生成时，从 Seeed 资源页下载 XIAO ESP32-S3 Sense 3D Model ZIP，把其中的 `Seeed Studio XIAO-ESP32-S3-Sense.step` 解压为相邻目录 `mechanical/Seeed/Sense.step`。宏使用该版本模型的实体顺序做干涉检查。[Seeed 官方资源页](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/#for-seeed-studio-xiao-esp32-s3-sense)

在 FreeCAD 执行 `Build.FCMacro`。宏会写入当前目录的 FCStd、STEP、`Print/` 和几何检查记录，并生成 `Work/` 中间文件。修改后请复查镜头窗口、TF 卡、USB-C 插头、排线和卡扣的间隙。

![R19 外壳装配示意](Assembly.png)
