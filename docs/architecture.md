# 架構與開發階段

- Phase 0：Arduino/PlatformIO 韌體啟動與序列訊息。
- Phase 1：獨立 `radio` 模組初始化 SPI 與 nRF24L01+，確認硬體回應。
- Phase 2：`xiaomi_lightbar` 模組被動擷取原廠旋鈕 ID 並提供 toggle；掛燈目視確認後再加入亮度與色溫。
- Phase 3：加入序列命令與回覆。
- Phase 4：`infrared/ir_receiver` 在 GPIO27 被動接收、解碼並輸出原始時序；不控制其他設備。
- Phase 5：`infrared/ir_transmitter` 在 GPIO25 以 38 kHz 重播學到的原始時序；`ir learn` 只儲存下一筆完整訊號，避免後續操作覆蓋。
- Phase 6：`network/api_server` 以 ESP32 Wi-Fi STA 提供需 API 金鑰的區域網路 REST API，呼叫既有掛燈與紅外線模組。
- Phase 7：`infrared/ir_storage` 把明確指定的紅外線 raw 時序以具名 NVS blob 保存，重啟後可用序列命令或 API 發送。
- v0.6 MQTT：`network/mqtt_client` 以 PubSubClient 連上區網 broker，與 HTTP 共用 `network/device_control`（請求解析、狀態 JSON）及 `infrared/ir_send_queue`（延後發射佇列，由主迴圈驅動）。見 [MQTT 文件](mqtt.md)。
- Phase 8（規劃中）：由 ESP32 提供[手機控制頁](phase8-mobile-control.md)，呼叫既有區網 API 發送室內紅外線燈的開、關按鍵。

每階段先編譯，再在真實硬體上確認輸出。若 nRF24L01+ 未檢出，暫停燈控開發並檢查接線與電源。

V0.1 已完成 Phase 0–3。V0.2 加入 Phase 4 接收程式，使用 1024 個 raw buffer entry、50 ms 封包結束逾時，並保留完整擷取資料以供慢速序列輸出；可顯示辨識協定、位址、指令、位元數、完整微秒時序，以及支援的空調協定狀態位元組。解碼為 `UNKNOWN` 時仍保留 raw 資料供後續分析。V0.3 加入 Phase 5：收到 `ir learn` 才儲存下一筆完整封包，`ir send last` 關閉接收後重播儲存的 mark/space 微秒時序，再恢復接收。只支援記憶體內的一筆訊號，重開機後需重新學習；發射載波固定 38 kHz，非 38 kHz 裝置及長空調封包仍須各自測試。V0.4 加入 Phase 6：Wi-Fi 設定缺失時停用網路；連線後以 `X-API-Key` 授權所有 HTTP 路由，連線中斷時停止服務並嘗試重連。掛燈 API 成功回覆表示已發送；IR API 先回覆 202，再離開 HTTP handler、由主迴圈發射，`GET /api/status` 提供佇列及上次發送結果。V0.5 加入 Phase 7：最多八筆具名訊號各自以單一 NVS blob 保存原始時序與版本、長度、38 kHz 載波及校驗碼；`last` 仍是 RAM 暫存。只有明確 `ir save` 才寫入，重名拒絕覆寫，`ir delete` 只刪指定名稱。API 的具名發送沿用 Phase 6 的延後發射佇列。任何「發送成功」都不代表目標設備的最終狀態已確認。
