# V0.1 實板驗收

日期：2026-09-29。板卡：ESP32 DevKit V1（實際辨識 ESP32-D0WD-V3），序列埠 `/dev/cu.usbserial-0001`，CP2102。

| 項目 | 實際結果 |
| --- | --- |
| PlatformIO 編譯 | 成功；`esp32dev`、Arduino、RF24 1.6.0 |
| 燒錄 | 成功；esptool 映像雜湊校驗通過 |
| Phase 0 開機 | 收到 `SMART REMOTE BOOT OK` 與週期 heartbeat |
| Phase 1 nRF24 | 收到 `[NRF24] radio detected` |
| 原廠旋鈕 ID | 捕捉到 `0xCF3514`；有效封包 CRC `C7B3` 與本地計算相符 |
| Phase 2 toggle | 使用原廠 ID 後，使用者目視確認掛燈切換 |
| 亮度 | 1 → 16 與 1 → 8 均由使用者目視確認 |
| 色溫 | 暖 → 冷 → 中性；中性首次漏收，重測暖 → 中性成功；四頻道版暖 → 冷成功 |
| Phase 3 CLI | `help`、`radio status`、`radio reset`、`light status` 與兩次 toggle 均有預期序列回覆；使用者確認燈先關再開 |

最後燒錄的韌體在 `include/config.h` 預設已驗證的 ID。四頻道發送後，使用者確認亮度與色溫均按預期變化。序列監看初期曾收到重複的非文字位元組，但開機、radio 與 CLI 訊息可完整擷取；若再次出現，檢查 UART TX/RX 腳位及外接模組。

IR 與 Wi-Fi 尚未進入實作或驗收範圍。
