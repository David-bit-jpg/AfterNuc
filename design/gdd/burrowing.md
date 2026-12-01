# 钻地（burrowing）

## Overview
玩家驾驶自己搭的家在土里移动。土是介质，钻过会合拢，不留通道。速度、能不能停住、会不会上浮，都由土力学公式算出。

## Player Fantasy
闷在自己家里，往看不见的地方开；钻进一个空洞，灯亮起来，才知道那里有什么。

## Detailed Rules
- 至少一半车体采样点在土里时，按本文公式运动；否则按空气里的重力和地面支撑。
- 钻头只能往车头方向推进。功率 = min(引擎总功率, 钻头总功率)。
- 钻头转动时，周围的土被扰动，强度降为原来的 1/灵敏度；停下后恢复原强度。
- 土里打不开舱门；门外必须是空气（空洞或地面）。

## Formulas
数值全部在 `Data/burrow_soil.json`，代码在 `Source/UE5Game/OWSoilPhysics.h`（纯函数），测试在 `OWSoilPhysicsTest.cpp`。

### F1 竖向土压（Terzaghi 土拱 / Janssen 筒仓）
`sigma_v = gamma * B / (2 K tan(phi)) * (1 - exp(-2 K tan(phi) z / B))`

| 符号 | 单位 | 范围 | 说明 |
|---|---|---|---|
| gamma | kN/m3 | 16–22 | 土的重度 |
| B | m | 2–20 | 车宽 |
| K | – | 0.5 | 侧压力系数 |
| phi | 度 | 20–38 | 内摩擦角 |
| z | m | 0–400 | 埋深 |

输出：0 到 gamma*B/(2K tan phi)。深处趋于定值（土拱），所以不会越深越钻不动。phi = 0 时取 gamma*z。
例：黏土 gamma 18.5、phi 20°、K 0.5、B 4.8、z 30 → 18.5*4.8/0.36397 * (1 - e^(-2.2748)) = 243.98 * 0.89718 = **218.9 kPa**。

### F2 抗剪强度（Mohr-Coulomb）与扰动
`s = c + K * sigma_v * tan(phi)`，扰动后 `s_r = s / S_t`（S_t 为灵敏度）
例：c 25 → 25 + 0.5*218.9*0.36397 = **64.8 kPa**；S_t 3 → **21.6 kPa**。

### F3 钻进速度（Teale 比能 + 侧壁摩擦 + 惯性阻力的功率平衡）
`eta * P = (E_s * A_face + s_r * A_side + 0.5 * rho * C_d * A_face * v^2) * v`

| 符号 | 单位 | 范围 | 说明 |
|---|---|---|---|
| P | MW | 0–400 | 可用功率 |
| eta | – | 0.6 | 效率 |
| E_s | MJ/m3 | 0.6–3 | 挖单位体积土的能量 |
| A_face / A_side | m2 | 6–200 | 迎面 / 侧面面积 |
| rho | kg/m3 | gamma/9.81 | 密度 |

用牛顿法解 v。例：P 80、A_face 12.96、A_side 132、E_s 1.0、s_r 21.6 → 阻力约 12.96 + 2.85 = 15.81 MN → v 约 **3.03 m/s**。
**诚实说明：** 公式是真实的，功率是科幻的（现实盾构机约 1–5 MW，每分钟只走几厘米）。

### F4 能不能停住（Bingham 屈服）
`net = (rho * V - m) * g`，`hold = s_now * A_side`；`|net| <= hold` 时不动，否则 `v = sign(net) * (|net| - hold) / (A_side * mu)`
s_now：钻头停时用 s，转时用 s_r。mu 单位 kPa·s/m。
例：V 124、m 40 t、黏土 → net = 1.90 MN 向上；停钻 hold = 8.6 MN → 不动；钻进 hold = 2.85 MN → 也不动。

## Edge Cases
- 没有钻头或没有引擎：速度 0，人和家停在原地（F4 仍生效）。
- 碰到孤石：钻头按 25 MJ/m3 磨；侧面碰到被推开。
- 埋深为负：sigma_v = 0。

## Dependencies
家（OWHome）、世界（OWHomeWorld）。

## Tuning Knobs
| 参数 | 安全范围 | 影响 |
|---|---|---|
| engine_mw / drill_mw | 10–100 | 整体速度 |
| specific_energy | 0.3–6 | 该层的快慢 |
| sensitivity | 1–8 | 越大，钻进时越容易上浮或下沉 |
| spin_up_s | 0.5–4 | 起步的笨重感 |

## Acceptance Criteria
- F1–F4 的例子由自动测试验证，误差 1% 以内。
- 默认的家在黏土里速度 2.5–3.5 m/s。
- 停钻后 5 秒内位移小于 0.5 m 并保持不动。

## Sources
土的重度、黏聚力、内摩擦角取自 TU Freiberg 和 Iowa DOT 常用值范围；比能公式来自 Teale (1965)。
灵敏度、黏度、比能的具体数值是在合理量级里按手感定的，不是实测值。
