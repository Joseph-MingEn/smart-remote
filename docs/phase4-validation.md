# V0.2／Phase 4 紅外線接收驗收

日期：2026-09-30。硬體：ESP32 DevKit V1（ESP32-D0WD-V3）、GPIO27 VS1838B 紅外線接收器、nRF24L01+；GPIO25 發射模組未供電。

| 項目 | 實際結果 |
| --- | --- |
| 編譯 | PlatformIO `esp32dev`、Arduino、IRremoteESP8266 2.9.0，成功；RAM 6.8%、Flash 27.9% |
| 燒錄 | 115200 baud 成功，映像雜湊校驗通過；首次較高速燒錄遇到序列雜訊，已在 `platformio.ini` 固定低速 |
| 開機與回歸 | `SMART REMOTE BOOT OK`、`[NRF24] radio detected`、`[IR-RX] Ready on GPIO27 (buffer=1024, timeout=50ms)` |
| CLI | `help` 包含 `ir status`；啟動時顯示 `[IR-RX] Captures: 0 (GPIO27)` |
| 真實紅外線擷取 | 使用者以另一盞燈的紅外線遙控器按「開」；連續收到 3 筆一致封包，均解碼為 NEC，Address `0x80`、Command `0x1`、Data `0x1FE807F`、32 bits、71 raw entries |
| 原始時序 | 3 筆皆輸出 `Raw (us)` 與 `End`；首筆以約 8958 µs mark、4532 µs space 起始，符合可供後續分析的完整序列輸出 |

本階段只接收與記錄，不發送紅外線，也不以收到的代碼推斷其他按鍵或設備功能。空調長封包／state 路徑、接收緩衝區溢位，以及 GPIO25 發射功能尚未做實機驗證。V0.1 掛燈控制的驗收紀錄見 [validation.md](validation.md)。
