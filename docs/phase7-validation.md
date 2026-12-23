# V0.5／Phase 7 紅外線訊號持久化驗收

日期：2026-09-30。硬體：ESP32 DevKit V1、GPIO27 紅外線接收器、GPIO25 紅外線發射模組，以及上一階段測試的紅外線燈。Wi-Fi 憑證與 API 金鑰只在本機 `include/secrets.h`，不納入分享檔案。

| 項目 | 實際結果 |
| --- | --- |
| 編譯、燒錄 | PlatformIO `esp32dev` 成功；RAM 14.1%、Flash 67.4%；115200 baud 燒錄與映像雜湊驗證成功 |
| 空儲存區及防誤存 | 初次開機顯示 `0/8 codes`；未學習時 `ir save lamp_on` 被拒絕 |
| 學習、儲存 | `ir learn` 收到 NEC `0x1FE807F`、71 筆可重播時序；`ir save lamp_on` 成功，`ir list` 顯示 `1/8` 與名稱 |
| 重啟持久化 | 重新開啟序列埠使 ESP32 重啟後，`ir_replay_ready:false`、RAM raw 長度為 0，但 NVS 顯示 `1/8`，`ir list` 仍列出 `lamp_on` |
| API 列表與狀態 | 授權 `GET /api/ir/codes` 回 200 與 `lamp_on`；`GET /api/status` 回 `ir_saved_count:1` |
| API 輸入驗證 | 不合法名稱回 400；不存在的名稱回 404，兩者均未排入發射 |
| 具名 API 發送 | `POST /api/ir/send` 使用 `{"name":"lamp_on"}` 回 202；稍後狀態顯示 `ir_send_pending:false`、`last_ir_send_ok:true`。兩次發送後使用者目視回報目標燈仍關閉 |
| 具名序列發送 | 重啟後 `ir send lamp_on` 可載入 71 筆資料且記錄發送完成；使用者目視回報目標燈仍關閉 |
| 重新學習對照 | 重新擷取同一 NEC「開」鍵，RAM 中 71 筆 raw 直接重播兩次、連續重播三次，使用者均回報目標燈仍關閉；新擷取未寫入 NVS |
| 發射距離 | 使用者表示發射頭到目標燈約 3 公尺，無法移到近距離；過去成功時也是這個距離，因此不能單憑距離判定原因 |
| NEC 診斷 | 新增序列 `ir test nec 0xHEX [repeats=0..2]`，可發送標準 NEC 時序；`0x1FE807F` 分別以 0 與 2 個 repeat frame 發送，後者使用者確認目標燈仍關閉 |

| 標準 NEC 連發 | 手機相機拍到 GPIO25 發射 LED 閃光，使用者確認連續發送六次後開燈成功 |
| 重啟後具名重播 | 在約 3 公尺處，透過序列每隔約 0.7 秒發送一次 `ir send lamp_on`。ESP32 從 NVS 載入六次並完成六次發射，使用者確認原先關閉的燈已亮起 |

持久化訊號已通過重啟與實際開燈測試。這盞燈在上述測試中以六次連發成功，所需的最少次數仍未知。

2026-12-10 重新接板後，燒錄與映像驗證成功，重啟仍列出 `lamp_on`。透過序列連續六次載入並送出 71 筆時序，本次使用者觀察燈沒有變化。這次結果與先前成功的測試均予以保留。

## 2026-12-11 · 學習中防誤存回歸

修正版 `8d6ca24` 已推送到 GitHub 並燒錄。README 將刪除指令移出一般操作範例。主機端測試涵蓋等待期間拒絕儲存、收到新碼後可儲存，以及既有同名按鍵保留。

| 實板條件 | 操作與結果 |
| --- | --- |
| 正式韌體，RAM 空白 | 原有 NVS 僅 `lamp_on`。執行 `ir learn` 後立即 `ir save lamp_off`，回覆 `Still learning`，清單仍為 1/8。 |
| 暫時測試韌體，RAM 預置 3 筆測試時序 | 經正式序列命令進入學習，確認 `Learning: armed`、`Replayable raw entries: 3`。執行 `ir save lamp_off` 明確被拒絕，NVS 仍只有 `lamp_on`。這次用合成時序重現舊碼情境；真正的關燈鍵待取得原廠遙控器後學習。 |
| 刷回正式修正版後 | 映像校驗通過，重啟後 `ir status` 顯示 RAM 0 筆、idle，`ir list` 只列出 `lamp_on`（1/8）。 |
