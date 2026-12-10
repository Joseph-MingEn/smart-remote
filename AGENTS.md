# Smart Remote 開發交接

以含有 `platformio.ini` 的 `smart-remote/` 為專案根目錄。這是 ESP32 DevKit V1 上的 PlatformIO / Arduino 韌體。專案文件和手機介面使用繁體中文，序列指令與 API 欄位沿用現有英文名稱。

## 先辨認要控制的燈

| 設備 | 控制方式 | 實作位置 |
| --- | --- | --- |
| 小米 MJGJD01YL 掛燈 | nRF24L01+，可切換開關、調亮度與色溫 | `src/radio/`、`/api/light/*` |
| 室內紅外線燈 | GPIO27 學習，GPIO25 以 38 kHz 重播，具名按鍵存於 NVS | `src/infrared/`、`/api/ir/*` |

序列命令與主迴圈在 [main.cpp](src/main.cpp)，Wi‑Fi 路由和延後發射佇列在 [api_server.cpp](src/network/api_server.cpp)。接線改動請對照 [pins.h](include/pins.h) 和[接線表](docs/wiring.md)。

## 目前工作

- v0.5 已實作 Phase 0–7。Phase 8 已有[手機控制頁規格與驗收條件](docs/phase8-mobile-control.md)，頁面待實作。接手時先讀該規格與現有路由。
- Phase 8 控制室內紅外線燈。從 `GET /api/ir/codes` 的 `names` 決定哪些按鈕可用。最近一次實板只存有 `lamp_on`，`lamp_off` 待學習。每次連線都以裝置回傳的清單為準。
- 發送具名鍵時用 `POST /api/ir/send`，JSON 先放 `name`、再放選用的 `count`。現有解析器按此順序讀取。HTTP 202 表示已排入佇列；透過 `GET /api/status` 查發送進度。保留 HTTP 回覆後由主迴圈執行發射的行為。
- 發送結果和燈具反應分別記錄。六連發曾在約 3 公尺處開燈成功，也有燈無反應的紀錄。驗收開燈應從燈已關時開始，關燈則相反。可參考[實板測試紀錄](docs/phase7-validation.md)及 [Issue #1](https://github.com/Joseph-MingEn/smart-remote/issues/1)。

## 建置與驗證

在專案根目錄執行 `pio run -e esp32dev` 編譯。要做實板測試時，先用 `pio device list` 確認 ESP32 的埠名，再用該埠執行下列命令。

```sh
pio run -e esp32dev -t upload --upload-port <PORT>
pio device monitor -p <PORT> -b 115200
```

以開機訊息確認區網 IP 與 NVS 筆數，再做 API 或目視測試。腳位、函式庫版本與其他建置方式見 [README](README.md) 和 [platformio.ini](platformio.ini)。

## 憑證與公開儲存庫

手機頁面限可信任區網，ESP32 的 HTTP 連線以明文傳輸 API 金鑰。

Wi‑Fi 與 API 設定格式見 [secrets.example.h](include/secrets.example.h)。實際值只放在本機 `include/secrets.h`。文件、測試輸出、Git 提交及韌體分享包應排除真實憑證與含憑證的映像。手機頁面使用同源請求，每個 API 請求以 `X-API-Key` 標頭送出使用者輸入的金鑰，金鑰僅留在當頁記憶體。
