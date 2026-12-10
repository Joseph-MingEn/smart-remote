# 接線

Phase 0 只接 ESP32 DevKit V1 的 USB。Phase 1 加接 nRF24L01+：

| ESP32 | nRF24L01+ |
| --- | --- |
| 3V3 | VCC |
| GND | GND |
| GPIO17 | CE |
| GPIO5 | CSN |
| GPIO18 | SCK |
| GPIO23 | MOSI |
| GPIO19 | MISO |
| 不接 | IRQ |

nRF24L01+ 只能使用 3.3 V。100 µF 電解電容跨接 VCC 與 GND，正極接 VCC、負極接 GND，盡量靠近模組。

Phase 4 紅外線接收：VS1838B 的 OUT 接 GPIO27、VCC 接 ESP32 3V3、GND 接 GND。接收韌體已啟用 GPIO27。務必依手上模組標示確認 OUT/VCC/GND，不要只靠外觀推測腳序。

Phase 5 紅外線發射：發射模組 DAT 接 GPIO25，模組 VCC 接其規格允許的外部 5 V，GND 與 ESP32 共地。使用者已確認實機接妥供電。請勿把 5 V 直接接入 ESP32 GPIO，也不要讓 GPIO25 直接供電給裸 IR LED；須使用含驅動電路的發射模組。GPIO25 開機後維持待命，只有輸入 `ir send last` 才會發射。所有模組需共地。
