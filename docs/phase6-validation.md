# V0.4／Phase 6 Wi-Fi API 驗收

日期：2026-09-30。硬體：ESP32 DevKit V1、nRF24L01+、GPIO27 紅外線接收器、GPIO25 紅外線發射模組。Wi-Fi 憑證與 API 金鑰只存在本機 `include/secrets.h`，不包含於交付 ZIP。

| 項目 | 實際結果 |
| --- | --- |
| 編譯與燒錄 | PlatformIO `esp32dev` 成功；RAM 14.0%、Flash 66.8%；115200 baud 燒錄及映像雜湊驗證成功 |
| 未設定憑證 | 韌體開機顯示 `[WIFI] Disabled`；nRF24、IR 接收與發射模組仍正常啟動 |
| Wi-Fi | 填入本機憑證重新燒錄後，ESP32 以 STA 模式成功連線並提供區域網路 API |
| 授權 | 未附 `X-API-Key` 的 `GET /api/status` 回 401；授權請求回 200，狀態顯示 radio 與 light ready |
| 輸入驗證 | 亮度 17、色溫 7000 K 各回 400；未學訊號時 `POST /api/ir/send` 回 409 |
| 掛燈亮度 | `POST /api/light/brightness` 使用 `{"level":8}` 回 200；使用者目視確認亮度變化 |
| 掛燈色溫 | `POST /api/light/temperature` 使用 `{"value":4000}` 回 200，映射 step 5；使用者目視確認色溫變化 |
| 掛燈開關 | 兩次 `POST /api/light/toggle` 均回 200；使用者確認先關閉、再恢復亮著 |
| 紅外線學習 | 序列 `ir learn` 捕捉到 NEC「開」鍵 `0x1FE807F`、71 筆 raw；授權狀態轉為 `ir_replay_ready:true` |
| 紅外線 API 修正 | 初版直接在 HTTP handler 內發送，雖回 200 並記錄已發送，目標燈未反應；同版序列 `ir send last` 可開燈。改為 handler 回 202、主迴圈稍後發射後，狀態顯示 `ir_send_pending:false`、`last_ir_send_ok:true`，使用者確認目標燈成功打開 |

HTTP 200／202 及 `last_ir_send_ok` 只代表軟體已嘗試發送，並非設備狀態回讀；實際變化以上述使用者目視結果為準。IR 只實測一盞燈的 NEC「開」鍵，其他協定／設備、Wi-Fi 斷線後重連與長時間穩定性尚未做實機驗收。此 API 只供可信任的區域網路使用：HTTP 不加密，不可直接公開到網際網路。官方 [IRremoteESP8266 FAQ](https://github.com/crankyoldgit/IRremoteESP8266/wiki/Frequently-Asked-Questions) 提醒發送時序可能受其他工作干擾；本案的初版失敗原因不能僅憑現有紀錄斷定，但延後發送的實測有效。
