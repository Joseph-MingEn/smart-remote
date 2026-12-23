# MQTT 控制（v0.6）

v0.6 在既有 Wi‑Fi 連線上加入 MQTT 用戶端，可控制小米掛燈和室內紅外線燈，指令與回覆與 HTTP API 相同。HTTP API 照常運作。**2026-12-21 已燒錄，七項實板驗收全部通過。**

## 啟用

1. 準備同一個可信任區網內的 MQTT broker，例如 Mac 上的 Mosquitto（`brew install mosquitto`，再執行 `brew services start mosquitto`）。Mosquitto 2.x 預設只接受本機連線；要讓 ESP32 連入，須在設定檔加上 `listener 1883` 並設定帳密（或 `allow_anonymous true`，僅限測試）。
2. 在本機 `include/secrets.h` 加上下列設定，格式見 [secrets.example.h](../include/secrets.example.h)：
   ```c
   #define MQTT_HOST "192.168.x.x"   // broker 的區網 IP
   #define MQTT_PORT 1883
   #define MQTT_USERNAME ""          // broker 允許匿名時留空
   #define MQTT_PASSWORD ""
   ```
   舊的 `secrets.h` 沒有這幾行也能編譯，此時 MQTT 停用。MQTT 也需要 Wi‑Fi 設定完整（含 `WIFI_API_KEY`），因為連線由 Wi‑Fi 模組管理。
3. 重新編譯並燒錄。開機訊息預期出現：
   ```text
   [MQTT] Enabled; waiting for Wi-Fi.
   [WIFI] Connected; API at http://<ESP32-IP>:80
   [MQTT] Connecting to configured broker...
   [MQTT] Connected as smart-remote-xxxxxx; topics under smart-remote/
   [MQTT] Subscribed smart-remote/cmd/#
   ```

MQTT 為明文 TCP、沒有 TLS，且不檢查 `X-API-Key`。能對 `smart-remote/cmd/#` 發布訊息的人就能控制燈，請用 broker 的帳密與 ACL 限制。序列紀錄不會印出 broker 位址或帳密。

## 主題

前綴設定在 [config.h](../include/config.h) 的 `MQTT_TOPIC_PREFIX`，預設 `smart-remote`。

| 主題 | 方向 | 內容 |
| --- | --- | --- |
| `smart-remote/cmd/light/toggle` | 送往 ESP32 | 任意非空內容，例如 `1` |
| `smart-remote/cmd/light/brightness` | 送往 ESP32 | `1`–`16`，或 `{"level":8}` |
| `smart-remote/cmd/light/temperature` | 送往 ESP32 | `2700`–`6500`（K），或 `{"value":4000}` |
| `smart-remote/cmd/ir/send` | 送往 ESP32 | `lamp_on`，或 `{"name":"lamp_on","count":6}`（`name` 在前，`count` 1–6） |
| `smart-remote/cmd/ir/codes` | 送往 ESP32 | 任意非空內容，要求立即重發按鍵清單 |
| `smart-remote/cmd/status` | 送往 ESP32 | 任意非空內容，要求立即重發狀態 |
| `smart-remote/result` | ESP32 發出 | 每個指令一則結果，例如 `{"command":"ir/send","ok":true,"queued":true,"name":"lamp_on","count":6,"device_state_verified":false}` |
| `smart-remote/status` | ESP32 發出，retained | 與 `GET /api/status` 相同；佇列進度或狀態改變時更新 |
| `smart-remote/ir/codes` | ESP32 發出，retained | 與 `GET /api/ir/codes` 相同；序列 `ir save`／`ir delete` 後也會更新 |
| `smart-remote/availability` | ESP32 發出，retained | `online`；斷線時由 broker 改成 `offline` |

錯誤結果沿用 HTTP 的錯誤碼，例如 `light_unavailable`、`ir_send_pending`、`ir_code_not_found`、`invalid_ir_name`、`level_must_be_1_to_16`。

行為規則：

- **指令不要用 retained 發送。** 每次連線時，ESP32 會先清除各指令主題上的 retained 訊息再訂閱，避免舊指令在每次重連時重播。空內容的指令一律忽略。
- 紅外線發送與 HTTP 共用同一個佇列：收到指令只排入，由主迴圈在回呼結束後發射。發送中再送會得到 `ir_send_pending`，不論前一筆來自 HTTP 或 MQTT。
- 掛燈指令在收到時立即經 nRF24 發送。`sent` 只代表已發出，不代表燈的狀態已確認。

## 在終端機觀察

**ESP32 端**：`pio device monitor -p <PORT> -b 115200`。收到的訊息以 `<-` 標示，發出的以 `->` 標示：

```text
[MQTT] <- smart-remote/cmd/ir/send {"name":"lamp_on","count":6}
[MQTT] ir send lamp_on: queued x6
[MQTT] -> smart-remote/result {"command":"ir/send","ok":true,...}
[MQTT] ir send lamp_on: 1/6 sent
[MQTT] -> smart-remote/status (retained) {"ok":true,...,"ir_send_remaining":5,...}
```

**Mac 端**：另開一個終端機訂閱全部主題，再從第三個終端機發指令：

```sh
mosquitto_sub -h <broker IP> -t 'smart-remote/#' -v
mosquitto_pub -h <broker IP> -t smart-remote/cmd/status -m 1
mosquitto_pub -h <broker IP> -t smart-remote/cmd/ir/send -m '{"name":"lamp_on","count":6}'
mosquitto_pub -h <broker IP> -t smart-remote/cmd/light/brightness -m 8
```

broker 有帳密時，兩個命令都加上 `-u <帳號> -P <密碼>`。

## 已知限制

- `sent` 只代表 ESP32 已送出訊號。發射模組沒接電源時序列仍會顯示 `6/6 sent`，必須以燈的反應為準。

- broker 主機不在線時，每次重連最多會讓主迴圈停住約 3 秒。重連間隔從 5 秒起倍增，上限 60 秒。
- `MQTT_HOST` 建議填 IP。填主機名稱時，每次重連都要先查 DNS。
- 不支援 HTTP 那種空內容重播 RAM 中的 `last` 訊號，MQTT 只發送具名按鍵。
- 尚未加入 Home Assistant MQTT discovery。

## 實板驗收

1. 開機訊息出現 `[MQTT] Connected` 與 `Subscribed`；`mosquitto_sub` 收到 retained 的 `availability`、`status` 和 `ir/codes`。
2. 送出 `cmd/status`，`result` 不出現錯誤，`status` 與 `GET /api/status` 一致。
3. 掛燈：送出 toggle、brightness、temperature，各自目視確認。
4. 紅外線：燈已關時送出 `{"name":"lamp_on","count":6}`，分開記錄佇列結果與燈有沒有亮，方法同 [Phase 7 紀錄](phase7-validation.md)。
5. 發送中再送一次 `cmd/ir/send`，以及同時呼叫 HTTP `POST /api/ir/send`，兩者都應回 `ir_send_pending`／409。
6. 停掉 broker：序列顯示斷線與重試，HTTP API 照常可用，`availability` 變成 `offline`。重啟 broker 後自動重連。
7. 用 `mosquitto_pub -r` 發一則 retained toggle 後重啟 ESP32，燈不應被切換。

### 2026-12-21 紀錄

條件：v0.6 以 espressif32 7.1.3 建置，經 `/dev/cu.usbserial-0001` 燒錄；broker 為同一區網 Mac 上的 Mosquitto 2.1.4（帳密驗證）。燒錄未清 NVS，`lamp_on` 仍在。

| 項目 | 結果 |
| --- | --- |
| 1 連線與 retained 主題 | 通過。開機約 3 秒內連上，`availability`、`status`、`ir/codes` 皆為 retained |
| 2 `cmd/status`、`cmd/ir/codes` | 通過。內容與 `GET /api/status`、`GET /api/ir/codes` 一致 |
| 錯誤回覆 | 通過。不存在名稱 `ir_code_not_found`；`Bad-Name`、`count:9` 為 `invalid_ir_name`；亮度 99、色溫 1000 K、未知主題、空內容均正確拒絕或忽略 |
| HTTP 並存 | 通過。無金鑰 401、有金鑰 200；`{"name":"nope"}` 以 `Content-Type: application/json` 送出回 404。注意 `curl -d` 未加此標頭時會被當成表單，等同空內容 |
| 3 掛燈 | 通過（目視）。toggle 由開變關、再由關變開；亮度 3 變暗、16 最亮；2700 K 偏黃、6500 K 偏白 |
| 4 紅外線 | 通過（目視）。燈已關、距離超過 3 公尺，`{"name":"lamp_on","count":6}` 6/6 發送後燈亮。第一次嘗試時紅外線發射模組未接外部 5 V 電源，序列同樣顯示 6/6 sent 但燈無反應；接上電源重送即成功 |
| 5 佇列互斥 | 通過。發送進行中再送 MQTT `lamp_on` 回 `ir_send_pending`，HTTP `POST /api/ir/send` 回 409，沒有多發；完成後 `status` 的 `last_ir_send_ok` 為 `true` |
| 6 broker 中斷 | 通過。序列顯示 `connection lost`，以 5、10 秒間隔重試；中斷期間 HTTP 回 200（0.5 秒）；broker 恢復後自動重連並重發 retained 主題 |
| 7 retained 指令 | 通過（以 `cmd/status` 代替 toggle）。重啟後未執行，broker 上的 retained 指令已被清除 |

