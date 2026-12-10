# V0.3／Phase 5 紅外線發射驗收

日期：2026-09-30。硬體：ESP32 DevKit V1（ESP32-D0WD-V3）、GPIO27 VS1838B 接收器、GPIO25 5 V 紅外線發射模組、nRF24L01+。使用者確認發射模組 DAT/GND/外部 5 V 已接妥。

| 項目 | 實際結果 |
| --- | --- |
| 編譯 | PlatformIO `esp32dev`、Arduino、RF24 1.6.0、IRremoteESP8266 2.9.0 成功；RAM 6.8%、Flash 28.0% |
| 燒錄 | 115200 baud 成功，映像雜湊校驗通過 |
| 開機與回歸 | nRF24 偵測成功；`[IR-RX] Ready on GPIO27`、`[IR-TX] Ready on GPIO25 (carrier=38 kHz); idle until commanded` |
| 無訊號保護 | 開機後 `ir status` 顯示 0 筆可重播時序；`ir send last` 回覆 `[ERROR][IR-TX] No saved capture`，未發送 |
| 學習 | `ir learn` 後，使用者對 GPIO27 接收器按燈遙控器「開」；收到 NEC、Address `0x80`、Command `0x1`、Data `0x1FE807F`、32 bits，鎖定 71 筆 raw 時序 |
| 鎖定 | 後續原廠遙控操作又被接收，但 `ir status` 仍顯示 `Replayable raw entries: 71`、`Learning: idle`，未覆蓋已學訊號 |
| 發射 | 使用者確認目標燈已關、發射器已對準後，執行一次 `ir send last`；序列回覆 `[IR-TX] Sending 71 raw entries at 38 kHz` 與 `command sent` |
| 目視驗收 | 使用者確認 ESP32 的單次紅外線重播成功打開那盞燈 |

本階段只測試該燈「開」鍵的一筆 NEC 時序；未測其他按鍵、空調長封包、非 38 kHz 裝置或不同距離／角度。學習資料只保存在 RAM，重開機後須重新學習。Phase 4 接收驗收見 [phase4-validation.md](phase4-validation.md)。
