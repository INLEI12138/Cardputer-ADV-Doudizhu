# 斗地主 for M5Stack Cardputer ADV

<img src="docs/cover.png" width="720">

在 Cardputer / Cardputer ADV 上单机玩斗地主：你 vs 两个电脑 AI，叫分制，全中文界面，键盘操作。

<p>
  <img src="docs/bid.png" width="360">
  <img src="docs/play.png" width="360">
</p>
<p>
  <img src="docs/deal.png" width="360">
  <img src="docs/rocket.png" width="360">
  <img src="docs/result.png" width="360">
</p>

> 截图是在电脑上模拟固件绘图代码生成的，真机上字体为像素风。

## 功能

- 标准规则：单张、对子、三张、三带一、三带二、顺子、连对、飞机（带单/带对）、四带二、炸弹、王炸
- 叫分 1/2/3 分，炸弹/王炸/春天翻倍，总分保存在设备里（断电不丢）
- 电脑 AI：会拆牌组合、农民之间会让牌、对手快走完时才用炸弹
- 开局发牌动画：一叠牌横向摊开、逐张翻面
- 牌桌界面：像素头像（地主帽/农民草帽，地主头像金色边框）、剩余牌数、报警闪烁、倒计时闹钟、出牌按钮、牌型特效、结算面板
- 你的回合 25 秒倒计时，超时自动不出/出提示牌

## 安装

### 方法一：Launcher（推荐）
1. 下载 [`bin/DouDiZhu.bin`](bin/DouDiZhu.bin) 放到 SD 卡
2. 在 Cardputer 上用 [Launcher](https://github.com/bmorcelli/Launcher) 选择该文件安装

### 方法二：整包烧录（M5Burner / esptool）
[`bin/DouDiZhu-merged.bin`](bin/DouDiZhu-merged.bin) 包含 bootloader + 分区表 + 程序，从地址 `0x0` 烧录：

```bash
esptool.py --chip esp32s3 write_flash 0x0 DouDiZhu-merged.bin
```

### 方法三：自己编译
需要 [PlatformIO](https://platformio.org/)：

```bash
pio run -t upload
```

依赖：M5Cardputer ≥ 1.1、M5Unified、M5GFX（自动下载）。

## 按键

| 按键 | 作用 |
|---|---|
| `,` `/` | 左右移动光标 |
| 空格 | 选中 / 取消当前牌 |
| `;` / `.` | 选中并右移 / 取消选中 |
| `3`–`9` `0` `J` `Q` `K` `A` `2` | 按点数直接选牌（`0` = 10） |
| `X` / `Z` | 选小王 / 大王 |
| OK（回车） | 出牌 |
| DEL / `P` | 不出 |
| `H` | 提示（多按切换不同出法） |
| `C` | 清空选择 |
| `0`–`3` | 叫分阶段：不叫 / 1 / 2 / 3 分 |

## 说明

- 出牌顺序：你 → 下家（右）→ 上家（左）
- 头像、牌面均为原创像素绘制
- 新版 M5GFX 已默认横屏，程序会自动判断是否需要旋转，新旧库都能正确显示

## License

MIT
