# Smart Remote 進度與接手順序

更新於 2026-12-21（台北）。**板上是 v0.6（MQTT），以 espressif32 7.1.3 建置燒錄，原始碼在分支 `feat/mqtt-v0.6`。下一個可直接開始的工作是 Phase 8 手機控制頁。** 燒錄未清除 NVS，重啟後仍保有 `lamp_on`（1/8 筆），RAM 為空，學習狀態為 idle。使用者目前手邊沒有室內燈的原廠遙控器。

## 各階段進度

| 階段 | 已交付 | 驗收到哪裡 |
| --- | --- | --- |
| 0 · 韌體啟動 | ESP32 DevKit V1、PlatformIO、USB 序列輸出 | 編譯、燒錄、映像校驗及重啟均成功。[驗收](validation.md) |
| 1 · 無線模組 | nRF24L01+ 的 SPI 接線與初始化 | 實板可偵測 radio。[接線](wiring.md) |
| 2 · 小米掛燈 | 以原廠旋鈕 ID 控制開關切換、亮度與色溫 | 三項均有目視確認。[驗收](validation.md) |
| 3 · 序列控制 | 透過 USB 查詢模組並控制小米掛燈 | 已用 CLI 連續切換兩次，確認掛燈先關再開。[驗收](validation.md) |
| 4 · 紅外線接收 | GPIO27 接收並解碼原廠遙控器 | 室內燈「開」鍵為 NEC `0x1FE807F`，取得 71 筆時序。[驗收](phase4-validation.md) |
| 5 · 紅外線重播 | 把一筆按鍵學到 RAM，由 GPIO25 以 38 kHz 重播 | 曾由關燈狀態實際開燈。[驗收](phase5-validation.md) |
| 6 · Wi-Fi API | 具金鑰驗證的區網 API，可查狀態、控掛燈、發送紅外線 | 更新網路設定後，狀態與按鍵清單均回 200。最近一次具名六連發佇列完成，當時燈原已亮，無法判定是否開燈。[API 驗收](phase6-validation.md) |
| 7 · 按鍵持久化 | 具名儲存、列出、重播與刪除，重啟後保留。學習中會拒絕儲存 | 已驗證 `lamp_on` 跨重啟保留。約 3 公尺處六連發曾開燈成功，也曾無反應；可靠性待複測。[驗收與防誤存測試](phase7-validation.md) |
| 8 · 手機控制頁 | 已完成操作、API 與驗收規格 | ESP32 首頁待實作，手機瀏覽器待驗收。[規格](phase8-mobile-control.md) |
| v0.6 · MQTT | 經 broker 控制掛燈與紅外線燈，狀態以 retained 主題發布，序列以 `[MQTT]` 記錄 | 2026-12-21 已燒錄，七項全過：掛燈開關／亮度／色溫目視確認；燈已關且距離超過 3 公尺時，MQTT `lamp_on` 六連發讓燈亮起（發射模組須接外部 5 V）。[說明與驗收紀錄](mqtt.md) |

## 接手後先做什麼

1. **現在就能做手機頁。** 依 [Phase 8 規格](phase8-mobile-control.md) 在 ESP32 提供 `GET /`，讀取 `/api/ir/codes` 的實際清單。有 `lamp_on` 時啟用「開燈」，缺少 `lamp_off` 時停用「關燈」並說明原因。HTTP 202 顯示「已排入」；裝置狀態是整台 ESP32 最近一次發送的結果，多支手機共用時應顯示為裝置層級狀態。
2. **下次燈已關時驗證開燈。** 從序列開機訊息確認區網 IP，先查 `/api/status` 和 `/api/ir/codes`，再送出一組 `{"name":"lamp_on","count":6}`。分別記錄距離、角度、佇列結果，以及燈有沒有由關變亮。保留現有 `lamp_on` 供前後比對。
3. **取得原廠遙控器後補關燈。** 執行 `ir learn` 並按「關」，看到本次 `[IR-RX] Replay ready` 後才執行 `ir save lamp_off`。重啟後確認兩個名稱都在，再由燈亮狀態測試關燈。實機待辦追蹤於 [Issue #1 · lamp](https://github.com/Joseph-MingEn/smart-remote/issues/1)。

建置指令與憑證處理見 [AGENTS.md](../AGENTS.md)，硬體操作見 [README](../README.md)。後續交接請更新本頁的板上提交、實際按鍵清單與下一個待驗項目，再把測試條件和結果補到對應階段的驗收紀錄。
