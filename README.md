# Smart Remote

以 ESP32 DevKit V1 和 nRF24L01+ 控制 Xiaomi Mi Computer Monitor Light Bar **MJGJD01YL**。V0.1 的開關、亮度、色溫與序列 CLI 已在實板驗證。V0.2 增加 GPIO27 紅外線接收；V0.3 增加 GPIO25 的手動學習與重播；V0.4 加入 Wi-Fi REST API；V0.5 可把紅外線訊號以名稱存入 ESP32 NVS，重啟後繼續使用；V0.6 加入選用的 MQTT 控制，已通過實板驗收。

## 用 AI 工具接手開發

接手請先讀[進度總表與下一步](docs/handoff.md)，內有各 Phase 驗收結果及最近一次確認的板上狀態。

在 Antigravity、Cursor 或 Claude Code 中開啟含有 `platformio.ini` 的專案根目錄。Antigravity 和 Cursor 共用 [AGENTS.md](AGENTS.md)，Claude Code 經由 [CLAUDE.md](CLAUDE.md) 匯入同一份指引。更新開發交接內容時，請編輯 `AGENTS.md`；手機頁面的操作與驗收細節維護在 [Phase 8 規格](docs/phase8-mobile-control.md)。

## 硬體與接線

- ESP32 DevKit V1（ESP32-WROOM-32，CP2102 USB-UART）
- Phase 1：nRF24L01+ PCB 天線版、100 µF 電容、MJGJD01YL 掛燈
- Phase 4：VS1838B 38 kHz 紅外線接收器，OUT 接 GPIO27、VCC 接 3V3
- Phase 5：940 nm 5 V 紅外線發射模組，DAT 接 GPIO25，與 ESP32 共地，使用者已確認供電

完整 GPIO 表與電源說明見 [docs/wiring.md](docs/wiring.md)。GPIO 定義集中於 `include/pins.h`。

## 依賴與建置

需要 PlatformIO Core 或 VS Code PlatformIO IDE。`platformio.ini` 使用 `espressif32`、`esp32dev`、Arduino framework，並依賴 `nrf24/RF24@1.6.0`、`crankyoldgit/IRremoteESP8266@2.9.0` 與 `knolleary/PubSubClient@2.8`。

在本目錄執行：

```sh
pio run
pio run -t upload --upload-port /dev/cu.usbserial-0001
pio device monitor -p /dev/cu.usbserial-0001 -b 115200
```

先用 `pio device list` 確認目前電腦的 ESP32 埠名，並替換上例中的埠名。

開啟 monitor 後按 ESP32 的 EN/RESET，預期看到：

```text
[BOOT] Smart Remote v0.6
SMART REMOTE BOOT OK
[NRF24] radio detected
[IR-RX] Ready on GPIO27 (buffer=1024, timeout=50ms)
[IR-TX] Ready on GPIO25 (carrier=38 kHz); idle until commanded
[IR-STORE] Ready (0/8 codes)
[MQTT] Disabled: set MQTT_HOST in include/secrets.h.
[WIFI] Connected; API at http://<ESP32-IP>:80
[BOOT] heartbeat
```

接上 nRF24L01+ 後，Phase 1 預期另看到：

```text
[NRF24] SPI initialized
[NRF24] radio detected
```

若顯示 `[ERROR][NRF24] Radio not responding.`，代表尚未通過 Phase 1，先檢查接線與電源；韌體會停用燈控指令。

## Phase 2–3：掛燈與序列命令

開啟序列監看後，按或轉動原廠 Xiaomi 旋鈕。韌體輪流監聽 channel 6、15、43、68，只接受 CRC 正確的封包；成功時輸出 `[LIGHT] Remote ID captured: 0x......`。這台旋鈕已確認的 ID 寫在 `include/config.h`，重開機後可直接控制。更換旋鈕時需更新該常數、重新編譯，或透過 `light serial 0x......` 暫時設定 ID。

在序列監看器輸入並送出：

```text
help
radio status
radio reset
light status
light toggle
light brightness 1
light brightness 8
light brightness 16
light temp warm
light temp neutral
light temp cool
```

`light toggle` 會以相同 ID 和遞增序號在 channel 6、15、43、68 各送出 10 次封包。亮度 1–16 對應掛燈原生的 0–15 階；色溫以 warm=0、neutral=8、cool=15 階表示。亮度與色溫會先發送歸零指令，再發送目標階數。`[LIGHT] command sent` 只代表 nRF24 已執行發送，仍需目視確認掛燈變化。這些指令不執行配對，原廠旋鈕應繼續可用。若無法擷取 ID，不要先對掛燈重新配對；先確認燈型號為 MJGJD01YL、旋鈕可正常控制、nRF24 電源穩定。實板測試紀錄見 [docs/validation.md](docs/validation.md)。

## Phase 4：紅外線接收

開啟 115200 baud 序列監看，使用電視、冷氣或其他紅外線遙控器對準 VS1838B 並按鍵。Xiaomi 掛燈旋鈕是 nRF24 無線電，不能用來測試紅外線接收。收到訊號時會輸出：

```text
[IR-RX] Protocol: NEC
[IR-RX] Address: 0x...
[IR-RX] Command: 0x...
[IR-RX] Data: 0x...
[IR-RX] Bits: 32
[IR-RX] Raw entries: ...
[IR-RX] Raw (us): ...
[IR-RX] End
```

`ir status` 可查累計擷取次數。`UNKNOWN` 或空調類訊號的 Address/Command 可能顯示 `n/a`；空調類還會列出 `[IR-RX] State` 十六進位資料。`Raw (us)` 是 mark/space 交錯的微秒時序，可供下一階段分析與重放。若接收緩衝區溢位會顯示 `[ERROR][IR-RX]`，該筆 raw 資料不可當作完整封包。即使已解碼，仍應用目標設備的實際回應驗證後續發射。

接收器持續輸出解碼結果，但只在明確輸入 `ir learn` 後儲存下一筆完整訊號供重播。Phase 4 驗收結果見 [docs/phase4-validation.md](docs/phase4-validation.md)。

## Phase 5：紅外線學習與重播

確認發射模組接線與供電後，將發射器對準目標設備。在 115200 baud 序列監看器中輸入：

```text
ir learn
```

接著按原廠紅外線遙控器的目標鍵。看到 `[IR-RX] Replay ready: ...` 後，這筆訊號即鎖定；後續收到其他按鍵不會覆蓋。將目標設備調整到可觀察反應的狀態，再輸入：

```text
ir status
ir send last
```

`ir send last` 只發送一次，載波固定 38 kHz；`[IR-TX] command sent` 僅代表 ESP32 已送出時序，務必目視確認目標設備反應。`last` 仍只存在 RAM，重開機後須再次 `ir learn`；Phase 7 可將其另存為具名訊號。要學另一個按鍵，再輸入一次 `ir learn`。空調等長封包及非 38 kHz 裝置需要各自測試；Phase 5 不含排程。實板驗收見 [docs/phase5-validation.md](docs/phase5-validation.md)。

## Phase 6：Wi-Fi REST API

Wi-Fi 設定只放在被 `.gitignore` 排除的 `include/secrets.h`，不可上傳或分享此檔。從 `include/secrets.example.h` 複製，填入 2.4 GHz 網路的 SSID、密碼與至少 24 字元的隨機 `WIFI_API_KEY`；可在本機用 `openssl rand -hex 24` 產生金鑰。原工作區的設定曾通過實板 Wi-Fi 測試；憑證未隨專案導入，需在此工作區自行設定。未設定完整時會顯示 `[WIFI] Disabled`，其餘功能照常運作。填好後重新編譯並燒錄，序列埠會顯示 ESP32 的區域網路 IP。

每個 API 請求都必須附上 `X-API-Key` header；不要把金鑰放進 URL。以下以 `ESP32_IP` 與 `SMART_REMOTE_API_KEY` 代表你在本機設定的值：

| 方法與路徑 | JSON 請求內容 | 功能 |
| --- | --- | --- |
| `GET /api/status` | 無 | 回報 radio、燈控、已學紅外線、IR 發送佇列與上次 IR 發送結果 |
| `POST /api/light/toggle` | 無 | 切換掛燈 |
| `POST /api/light/brightness` | `{"level":8}` | 設定亮度 1–16 |
| `POST /api/light/temperature` | `{"value":4000}` | 色溫 2700–6500 K，映射至 0–15 階 |
| `POST /api/ir/send` | 無 | 排入一次重播，HTTP 回覆後才發送；需再查 status 確認發送結果 |
| `GET /api/ir/codes` | 無 | 列出 NVS 已儲存的紅外線訊號名稱 |
| `POST /api/ir/send` | `{"name":"lamp_on"}` | 排入一次具名 NVS 訊號的重播 |

```sh
curl -H "X-API-Key: $SMART_REMOTE_API_KEY" "http://$ESP32_IP/api/status"
curl -X POST -H "X-API-Key: $SMART_REMOTE_API_KEY" -H 'Content-Type: application/json' -d '{"level":8}' "http://$ESP32_IP/api/light/brightness"
```

掛燈 API 回傳 `{"ok":true,"sent":true,"device_state_verified":false}` 只代表發送動作成功。IR API 回傳 HTTP 202 與 `{"ok":true,"queued":true,"device_state_verified":false}`，表示已排入而非已發射；稍後查 `GET /api/status` 的 `ir_send_pending` 與 `last_ir_send_ok`。兩者都不表示設備已實際反應，仍需目視確認。未授權回 401、參數錯誤回 400、找不到具名訊號回 404、尚未學到 `last` 或已有一筆待發回 409、設備不可用回 503。此 API 使用一般 HTTP，金鑰不會加密傳輸；只供可信任的區域網路使用，勿做路由器轉埠或直接暴露到網際網路。掛燈的 [官方規格](https://www.mi.com/us/product/mi-computer-monitor-light-bar/specs/) 標示色溫 2700–6500 K；換算到 16 階是近似值，不等同實測 Kelvin。Phase 6 驗收紀錄見 [docs/phase6-validation.md](docs/phase6-validation.md)。

## Phase 7：紅外線訊號持久化

用 `ir list` 查看已存的按鍵。若已有 `lamp_on`，可直接用 `ir send lamp_on` 重播。要新增關燈鍵，先在序列監看器輸入：

```text
ir learn
```

對準接收器按原廠遙控器的「關」。等到**本次**序列輸出出現 `[IR-RX] Replay ready`，再輸入：

```text
ir save lamp_off
ir list
```

等候新訊號期間，`ir save` 會拒絕寫入。名稱限 1–15 字元，須以小寫英文字母開頭，其餘可用小寫字母、數字和底線；`last` 為 RAM 專用保留字。最多儲存 8 筆，每筆最多 1024 個 raw 時序項目，發射載波固定 38 kHz。同名寫入會被拒絕。具名按鍵會保留到重啟後，可透過 `ir list` 再次確認。

**移除已存按鍵（選用）**：先用 `ir list` 核對名稱，確定要移除時才執行 `ir delete <name>`。刪除後要使用該名稱，需重新儲存訊號。

API 可用 `GET /api/ir/codes` 查詢名稱，並用下列請求重播：

```sh
curl -X POST -H "X-API-Key: $SMART_REMOTE_API_KEY" -H 'Content-Type: application/json' -d '{"name":"lamp_on"}' "http://$ESP32_IP/api/ir/send"
```

HTTP 202 只表示已排入；再查 `/api/status` 的 `ir_send_pending`、`last_ir_send_ok` 與 `ir_saved_count`，並目視確認設備反應。空請求主體仍代表重播 RAM 中的 `last`，重啟後不能使用，直到重新 `ir learn`。NVS 寫入只在明確下達 `ir save` 時進行，以免每次遙控接收都消耗快閃記憶體寫入次數。實板驗收見 [docs/phase7-validation.md](docs/phase7-validation.md)。

若 NEC raw 重播無法讓設備反應，可用序列診斷指令 `ir test nec 0x1FE807F` 對照標準 NEC 時序；可在尾端加 `0`–`2` 指定 repeat 次數，例如 `ir test nec 0x1FE807F 2`。這不會儲存或改寫 NVS，也不是一般設備的通用控制碼，須使用實際學到的 NEC 資料。診斷發送同樣需要目視驗證。

在約 3 公尺處，這盞燈已通過重啟後連發六次的開燈測試。Wi-Fi API 可用一次請求排入同樣次數的具名重播，依序填寫 `name` 和 `count`。次數可設 1–6，省略時預設一次。對切換鍵使用一次，以免重複切換。

```sh
curl -X POST -H "X-API-Key: $SMART_REMOTE_API_KEY" -H 'Content-Type: application/json' -d '{"name":"lamp_on","count":6}' "http://$ESP32_IP/api/ir/send"
```

## Phase 8：手機控制頁（規劃中）

預計用手機瀏覽器開啟 ESP32 區網首頁，點按「開燈」或「關燈」重播已儲存的室內燈按鍵。目前已完成文件規格，手機頁面待實作。詳見[手機控制頁規格與驗收條件](docs/phase8-mobile-control.md)。

## MQTT 控制（v0.6）

除了 HTTP API，ESP32 也能經區網 MQTT broker 控制小米掛燈與室內紅外線燈。MQTT 是選用功能，HTTP API 照常運作；兩者共用同一套參數檢查、錯誤碼與紅外線發送佇列。2026-12-21 已通過實板驗收，紀錄見 [docs/mqtt.md](docs/mqtt.md)。

### 設定

1. 準備同一區網內的 broker。例如在 Mac 安裝 Mosquitto：`brew install mosquitto`。Mosquitto 2.x 預設只接受本機連線，要讓 ESP32 連入，設定檔須加上 `listener 1883`，並用 `mosquitto_passwd` 建立帳密（`allow_anonymous true` 只適合短暫測試）。
2. 在 `include/secrets.h` 加入 broker 設定，格式見 `include/secrets.example.h`：

   ```c
   #define MQTT_HOST "192.168.x.x"   // broker 的區網 IP，建議填 IP 而非主機名稱
   #define MQTT_PORT 1883
   #define MQTT_USERNAME ""          // broker 允許匿名時留空
   #define MQTT_PASSWORD ""
   ```

   沒有這幾行或保留範例值時，開機顯示 `[MQTT] Disabled`，其餘功能不受影響。MQTT 需要 Phase 6 的 Wi-Fi 設定完整（含 `WIFI_API_KEY`）。
3. 重新編譯並燒錄。開機後預期看到：

   ```text
   [MQTT] Enabled; waiting for Wi-Fi.
   [WIFI] Connected; API at http://<ESP32-IP>:80
   [MQTT] Connecting to configured broker...
   [MQTT] Connected as smart-remote-xxxxxx; topics under smart-remote/
   [MQTT] Subscribed smart-remote/cmd/#
   ```

### 主題

所有主題都在 `smart-remote/` 之下，前綴可在 `include/config.h` 的 `MQTT_TOPIC_PREFIX` 修改。

| 主題 | 方向 | 內容 |
| --- | --- | --- |
| `smart-remote/cmd/light/toggle` | 送往 ESP32 | 任意非空內容，例如 `1` |
| `smart-remote/cmd/light/brightness` | 送往 ESP32 | `1`–`16`，或 `{"level":8}` |
| `smart-remote/cmd/light/temperature` | 送往 ESP32 | `2700`–`6500`（K），或 `{"value":4000}` |
| `smart-remote/cmd/ir/send` | 送往 ESP32 | `lamp_on`，或 `{"name":"lamp_on","count":6}`（先 `name` 後 `count`，次數 1–6） |
| `smart-remote/cmd/ir/codes` | 送往 ESP32 | 任意非空內容，立即重發按鍵清單 |
| `smart-remote/cmd/status` | 送往 ESP32 | 任意非空內容，立即重發狀態 |
| `smart-remote/result` | ESP32 發出 | 每個指令一則結果，例如 `{"command":"ir/send","ok":true,"queued":true,"name":"lamp_on","count":6,"device_state_verified":false}` |
| `smart-remote/status` | ESP32 發出，retained | 與 `GET /api/status` 相同，佇列進度或狀態改變時自動更新 |
| `smart-remote/ir/codes` | ESP32 發出，retained | 與 `GET /api/ir/codes` 相同，序列 `ir save`／`ir delete` 後也會更新 |
| `smart-remote/availability` | ESP32 發出，retained | 連線時為 `online`，斷線後由 broker 改成 `offline` |

### 從終端機操作與觀察

一個終端機訂閱全部主題，另一個發送指令。broker 有帳密時，每個命令都加上 `-u <帳號> -P <密碼>`：

```sh
mosquitto_sub -h <broker IP> -t 'smart-remote/#' -v
mosquitto_pub -h <broker IP> -t smart-remote/cmd/status -m 1
mosquitto_pub -h <broker IP> -t smart-remote/cmd/light/toggle -m 1
mosquitto_pub -h <broker IP> -t smart-remote/cmd/light/brightness -m 8
mosquitto_pub -h <broker IP> -t smart-remote/cmd/ir/send -m '{"name":"lamp_on","count":6}'
```

ESP32 的序列監看會同步顯示每則訊息，`<-` 為收到、`->` 為發出：

```text
[MQTT] <- smart-remote/cmd/ir/send {"name":"lamp_on","count":6}
[MQTT] ir send lamp_on: queued x6
[MQTT] -> smart-remote/result {"command":"ir/send","ok":true,"queued":true,...}
[MQTT] ir send lamp_on: 1/6 sent
```

### 回覆與行為

- 掛燈指令收到後立即經 nRF24 發送；`sent:true` 只代表已發出，仍需目視確認燈的反應。
- 紅外線指令只排入佇列，由主迴圈在回呼結束後發射，與 HTTP 共用同一佇列。發送中再送一筆，不論來自 MQTT 或 HTTP，都會被拒絕（MQTT 為 `ir_send_pending`，HTTP 為 409）。
- 序列顯示 `6/6 sent` 不代表燈有反應。紅外線發射模組沒接外部 5 V 時同樣會顯示 sent，但燈不會動作。
- 錯誤沿用 HTTP 的錯誤碼，例如 `light_unavailable`、`ir_code_not_found`、`invalid_ir_name`、`level_must_be_1_to_16`、`value_must_be_2700_to_6500_kelvin`；未知主題回 `unknown_command`。
- **指令不要用 retained（`-r`）發送。** ESP32 每次連線都會先清除指令主題上的 retained 訊息再訂閱，避免舊指令在重啟或重連時重播；空內容的指令一律忽略。
- broker 斷線時 HTTP API 不受影響。ESP32 從 5 秒開始重試，間隔倍增到 60 秒，恢復後自動重連並重發 retained 狀態。broker 主機不在線時，每次重試最多讓主迴圈停住約 3 秒。

### 安全

MQTT 走明文 TCP、沒有 TLS，也不檢查 `X-API-Key`。能發布到 `smart-remote/cmd/#` 的人就能控制燈，因此請設定 broker 帳密與 ACL，且只在可信任的區域網路使用，勿把 broker 暴露到網際網路。序列紀錄不會印出 broker 位址或帳密。

## 測試與故障排除

Phase 0 通過條件是編譯、燒錄及上述序列輸出均成功。`[BOOT] heartbeat` 每兩秒重複一次，便於監看器錯過開機瞬間時驗證。如果找不到序列埠，檢查 USB 資料線、CP2102 驅動及埠是否被其他程式佔用。如果燒錄一直等待連線，可依開發板提示按住 BOOT 再重試。如果持續看到亂碼，先拔除 ESP32 上除 USB 以外的接線，再確認 115200 baud 與 USB 線、供電及板上 TX/RX 腳位是否被其他模組占用。

Phase 1 的 nRF24L01+ 接線、供電及電容須先核對；未檢出 radio 時停止後續燈控實作。詳細開發順序見 [docs/architecture.md](docs/architecture.md)。協定參考：[lamperez/xiaomi-lightbar-nrf24](https://github.com/lamperez/xiaomi-lightbar-nrf24)、[zweckj/esphome-xiaomi-lightbar](https://github.com/zweckj/esphome-xiaomi-lightbar)。後者以 MIT 授權提供 CRC 與封包實作參考；RF24 函式庫另依其授權使用。

## 機密資料

Wi-Fi 階段才將 `include/secrets.example.h` 複製為 `include/secrets.h` 並填寫憑證；使用 MQTT 時，broker 帳密也寫在同一檔。`secrets.h` 已被 `.gitignore` 排除。編譯出的 `.pio/build/esp32dev/firmware.bin` 內含這些憑證，不可分享。
