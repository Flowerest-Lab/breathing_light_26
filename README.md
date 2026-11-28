# 呼吸灯硬件部分

此处保存呼吸灯原型的 PCB 工程和外壳模型

## 文件

| 文件 | 内容 | 使用软件 |
| --- | --- | --- |
| [`ProPrj_breathing_light_2026-11-29.epro2`](ProPrj_breathing_light_2026-11-29.epro2) | 嘉立创EDA工程 | 嘉立创EDA专业版 |
| [`breathing_light.bbmodel`](breathing_light.bbmodel) | 呼吸灯外壳的可编辑模型，供3D打印 | Blockbench |
| [`breathing_light_main1.stl`](breathing_light_main1.stl) | 分三个部件导出obj模型，在Bambu Studio调整好尺寸后导出的stl文件，供3D打印 | Bambu Studio |

- 在嘉立创EDA专业版中导入 `.epro2` 工程，查看和编辑原理图与 PCB。
- 在 Blockbench 中打开 `.bbmodel` 文件，查看和编辑外壳模型。.bbmodel 内尺寸与现实比例为1:1cm。
- Bambu Studio 中直接导入 `.stl` 文件，切片后打印外壳。

## 制作前检查

本目录提供的是可编辑的设计源文件。打样或打印前，请在软件中核对当前版本的原理图、PCB 设计规则、封装和接线，以及外壳尺寸、安装孔位与实体器件的配合；生产文件应从确认过的版本重新导出。
