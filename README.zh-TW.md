# VeriArchive

[English](README.md) | 繁體中文

## 授權

VeriArchive 採用 GNU 通用公共授權條款第 3 版（僅限此版本，`GPL-3.0-only`）。
完整條款請見 [LICENSE](LICENSE)。第三方元件仍依各自的授權條款提供。

**VeriArchive 是封存硬碟的驗證工具**。它在註冊時為封存用的磁碟留下完整性證據，日後可以證明封存的檔案有沒有
被修改、損毀、刪除或多出檔案。它只負責偵測：不會修復、不會還原，也不會備份封存（它只備份自己的紀錄）。Windows 與 Linux 共用同一套
程式碼。

- **註冊**資料夾或磁碟區：每個檔案讀一次，把它的 BLAKE3 與 SHA-256 存進清單檔（`.vam`），作為基準。
- 日後**驗證**：先辨識媒體（檔案系統與裝置的身分），再從磁碟重新讀取每一個已註冊的位元組（不經過快取），
  和基準比對。
- 結果一定註明模式與日期，例如「上次完整驗證：通過，於 …」，不會只給一個狀態。
- 驗證歷程以雜湊鏈串起。檢查雜湊鏈（`repo verify-history`）能發現某次已記錄的執行被修改或刪除，但發現不了
  最新幾次執行被刪除，也發現不了修改後又重新計算雜湊鏈的執行；能發現這些情況的歷程簽章不在這個版本中。
- **驗證報告**以一個獨立的 HTML 檔說明一次執行的結果（不含指令碼，也不從別處載入任何東西；有淺色與深色樣式，
  可用 A4 列印），內含該封存的各次執行、產生報告時歷程雜湊鏈的狀態，以及這次執行的雜湊值；可以從執行的結果頁
  儲存，或用 `veriarchive-cli report` 產生（決策 0048）。報告沒有簽章：紀錄仍以儲存庫為準。

VeriArchive 偵測的是意外損毀和非預期的變更。防竄改證據（簽章清單檔）不在這個版本中。

## 為什麼做這個程式

VeriArchive 是驗證工具，不是備份或同步工具。它只回答一個問題：封存硬碟裡的內容，是否仍然和註冊時完全相同；
並為答案留下證明。

封存用的硬碟常常一放好幾年才再接上。這段期間，裡面的內容可能在沒人發現的情況下改變：磁區老化、USB 外接盒
故障、檔案被誤刪或誤改、同步工具覆蓋了檔案。等到真正需要資料時才發現，往往已經來不及從副本補救。

VeriArchive 在註冊時記下每個檔案的指紋，之後每次完整驗證都把整顆硬碟重新讀一遍來比對，並為每一次驗證留下
有日期、以雜湊鏈串起的紀錄：哪一天、哪顆硬碟、哪些檔案仍然完好、哪些變了。它負責發現並留下證明，不會修復，
也不會備份您的封存：它只備份自己的紀錄。

硬碟上的檔案如果被人刻意改動，驗證一樣會發現。只要儲存庫和它的備份都不在封存硬碟上，只拿得到那些硬碟的人，
就無法改動封存而不被下一次驗證發現：在儲存庫所在的裝置上註冊封存時，VeriArchive 會提醒，設定頁也會一直顯示；
硬碟上出現儲存庫沒有記錄的版次時，除非明確指定，否則不會採用它（決策 0058）。但能同時改動儲存庫的人，也能改動
紀錄：這個版本無法證明紀錄本身沒有被竄改。所以請把儲存庫放在和封存硬碟不同的地方，並另外備份（見「備份儲存庫」）。

## 實際驗證

以下是實際封存的完整驗證結果：共 144,621 個項目、9.2 TiB，全部讀取並確認與基準相符，耗時 11 小時 56 分，
平均讀取速度為 214 MiB/s。圖表顯示封存內容各位置的讀取速度。

這個裝置在註冊後曾更換外接盒；驗證前，已透過裝置本身的序號確認是同一個裝置。

![一個實際封存的完整驗證：通過](docs/real/full-verification.png)

## 截圖

圖形介面的各頁，畫面中是 [`tools/screenshots/`](tools/screenshots/README.md) 產生的範例資料。

| 封存 | 驗證封存 |
|---|---|
| ![封存](docs/images/zh-TW/02-archive-list.png) | ![驗證封存](docs/images/zh-TW/04-verify.png) |
| **驗證結果** | **註冊封存** |
| ![驗證結果](docs/images/zh-TW/09-result.png) | ![註冊封存](docs/images/zh-TW/03-register.png) |
| **裝置** | **工作** |
| ![裝置](docs/images/zh-TW/10-devices.png) | ![工作](docs/images/zh-TW/08-jobs.png) |
| **歷程** | **核對完整性** |
| ![歷程](docs/images/zh-TW/05-history.png) | ![核對完整性](docs/images/zh-TW/06-compare.png) |
| **搬移到新的載體** | **設定** |
| ![搬移到新的載體](docs/images/zh-TW/11-relocate.png) | ![設定](docs/images/zh-TW/01-settings.png) |

## 文件

- [`docs/user-guide.zh-TW.md`](docs/user-guide.zh-TW.md) / [`docs/user-guide.md`](docs/user-guide.md)：
  VeriArchive 使用說明（繁體中文／English）：一步一步說明圖形介面（附截圖），以及命令列。
- [`design/HANDOFF.md`](design/HANDOFF.md)：規格（原則、契約、里程碑）。
- [`design/decisions/`](design/decisions/)：修訂規格的決策紀錄。
- [`GLOSSARY.md`](GLOSSARY.md)：程式碼、文件與輸出使用的用語。
- [`design/REVIEW_STATUS.md`](design/REVIEW_STATUS.md)：已實作的項目，以及還需要在實際硬體與 CI 上確認的項目。

除了使用說明，這些文件都只有英文版。

## 建置

Windows 上的指令在 **MSYS2 UCRT64** shell 中執行。相依套件：GCC ≥ 14、CMake ≥ 3.28、Ninja、SQLite ≥ 3.40、
OpenSSL 3、GLib ≥ 2.72，以及圖形介面需要的 GTK4 ≥ 4.14 與 libadwaita ≥ 1.5。BLAKE3 與 nlohmann/json
沒有安裝時，會在 configure 時下載。

依作業系統安裝下列相依套件。套件清單與 `.gitlab-ci.yml` 中的 CI 設定一致；調整時，請同步更新 CI 與中英文 README。

```sh
# Windows，在 MSYS2 UCRT64 shell 中
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja \
    mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-sqlite3 mingw-w64-ucrt-x86_64-openssl \
    mingw-w64-ucrt-x86_64-glib2 mingw-w64-ucrt-x86_64-gtk4 mingw-w64-ucrt-x86_64-libadwaita
# Ubuntu 24.04
sudo apt-get install build-essential cmake ninja-build pkg-config ca-certificates git \
    libsqlite3-dev libssl-dev libglib2.0-dev libgtk-4-dev libadwaita-1-dev
# Fedora
sudo dnf install gcc-c++ cmake ninja-build pkgconf-pkg-config git \
    sqlite-devel openssl-devel glib2-devel gtk4-devel libadwaita-devel
```

接著編譯並執行測試：

```sh
cmake --preset windows-ucrt64-debug        # 或 linux-debug
cmake --build --preset windows-ucrt64-debug
ctest --preset windows-ucrt64-debug
```

Release 的 preset 是 `windows-ucrt64-release` 與 `linux-release`。CI 在 GitLab 上執行（`.gitlab-ci.yml`）：
Windows UCRT64、Ubuntu 24.04 與 Fedora。

### Windows 套件

自成一體的 Windows 版本（程式、它們需要的每個 DLL、GTK 資源，以及用到的每個程式庫的授權條款，不論隨附或
編譯在內）可以在沒有 MSYS2 的電腦上執行：

```sh
cmake --preset windows-ucrt64-release
cmake --build --preset windows-ucrt64-release
cd build/windows-ucrt64-release && cpack   # VeriArchive-<version>-windows-x86_64.zip
```

zip 的根目錄直接是 `bin`、`lib` 和 `share`，沒有自己的資料夾，所以不論版本號碼，把新版本解壓縮到程式資料夾
就會更新它（決策 0038）。`cmake --install build/windows-ucrt64-release --prefix <folder> --component VeriArchive`
會把同樣的目錄樹安裝到一個資料夾。安裝到已有較早版本的資料夾時，會就地更新；安裝不會寫入的檔案，例如
`bin/config.json` 和 `bin/data` 裡的儲存庫，都維持原樣。改為解壓縮到新的資料夾時，只要把儲存庫搬進它的
`bin/data`，在沒有設定檔指定儲存庫的情況下，程式會直接開啟它（決策 0057）。`veriarchive_package` 測試會檢查：安裝好的目錄樹在
`PATH` 只有 Windows 時可以執行，而且從不匯入 `msys-2.0.dll`（R-121），在第一次安裝上再安裝一次之後也是如此；
zip 解壓縮到已安裝的資料夾時，也能這樣更新。它也會檢查裝置身分讀取程式，也就是唯一以系統管理員權限執行的
程式，位於 `bin`，而且只匯入 Windows 本身的 DLL，不匯入 `bin` 裡的任何 DLL（它是靜態連結的，決策 0047）。

### 編輯器（clangd）

`.clangd` 讀取 `build/dev-clangd` 裡的編譯資料庫。每台電腦用本機的 debug preset 各自產生一份（它不提交進
版本庫）：

```sh
cmake --preset windows-ucrt64-debug -B build/dev-clangd -DCMAKE_EXPORT_COMPILE_COMMANDS=ON   # 或 linux-debug
```

Windows 的 preset 以目標平台稱呼編譯器（`x86_64-w64-mingw32-g++`，和 `g++` 是同一個程式），所以 clangd
不需要其他設定就認得 MinGW 的標頭檔。

## 命令列

```sh
veriarchive-cli repo init                       # 建立儲存庫（第一次執行）
veriarchive-cli repo info
veriarchive-cli media list                      # 磁碟區與它們背後的磁碟
veriarchive-cli register K:\Backups\2026        # 為資料夾或磁碟區根目錄建立基準
veriarchive-cli verify --full K:\Backups\2026   # 重新讀取全部內容並比對
veriarchive-cli verify --full <archive_uuid>    # 在已連接的磁碟上找到這個封存
veriarchive-cli archive list                    # 上次完整驗證、上次驗證、逾期
veriarchive-cli archive compare <uuid_a> <uuid_b>   # 副本 B 是否保有封存 A 的內容？
veriarchive-cli history <uuid>
veriarchive-cli repo verify-history             # 檢查歷程雜湊鏈和見證點
veriarchive-cli repo backup --to \\nas\backup     # 備份儲存庫（之後只要 repo backup）
veriarchive-cli repo update                     # 取用另一台電腦的備份
veriarchive-cli repo update --from \\nas\backup   # repo init 之後：取得另一台電腦的儲存庫
veriarchive-cli report <run_id> --out run.html  # 一次執行的驗證報告（HTML）
veriarchive-cli export-sha256sums <uuid> --out sums.txt   # 供 sha256sum -c 使用，在封存的根目錄執行
```

其他：`register --new-revision | --force-new-archive | --copy-of UUID | --write-media-copy |
--resume`、`verify --full ... --resume RUN_ID`、
`archive show | retire | relocate [--resume] | abandon-registration | abandon-relocation`、`export`、`import`、
`repo rebuild-index`、`repo backup [--replace] [--copy-witnesses]`、`repo update [--from FOLDER] [--newer-revision] [--take-backup]`。
每個命令都接受 `--json`。結束代碼：0 通過、2 通過但有警告、3 失敗、4 未完成、10 用法錯誤、11 儲存庫問題、
12 需要操作者決定。

`archive compare` 逐項比較兩個已註冊封存的清單檔，通常是一個封存和它在其他媒體上的副本：比較項目是否存在、
類型和內容（BLAKE3 與 SHA-256），不比較中繼資料。它不讀取任何媒體，也不記錄任何東西；結果是 IDENTICAL
（結束代碼 0）、IDENTICAL_WITH_WARNINGS（2）或 DIFFERENT（3）。它比較的是兩次註冊各自讀到的內容；要證明
磁碟仍保有封存，得對每個封存做完整驗證（決策 0020）。

儲存庫的位置依序決定：先看明確指定的（`--repository`、`VERIARCHIVE_REPOSITORY`），再看設定檔裡釘選的位置，
只有第一次初始化時才退而使用 `<program>/data` 或 `~/VeriArchive`。已設定但無法使用的位置是錯誤，絕不會改用
其他位置。位於設定檔所在資料夾內的儲存庫，以相對於該資料夾的路徑釘選，所以可攜式的程式資料夾連同它的 `data`
可以整個搬走（決策 0019）。請備份儲存庫：遺失儲存庫，就會失去驗證歷程（見「備份儲存庫」）。

## 備份儲存庫

驗證歷程只存在儲存庫裡：遺失儲存庫，就會失去「什麼時候驗證過什麼」的所有紀錄。VeriArchive 會自己備份它
（決策 0059）：在「設定」頁選擇備份資料夾，再按「**立即備份**」，或執行 `veriarchive-cli repo backup --to 資料夾`
（資料夾會被記住，之後只要 `repo backup`）。視窗會以工作的方式執行備份，不必關閉。

- **放在哪裡**：和儲存庫不同的實體硬碟上的資料夾，或網路資料夾（NAS）。放在儲存庫所在的硬碟，或存放已註冊
  封存（包括已停用的）的硬碟上，會被拒絕：一次故障會讓兩份一起不見，而拿著封存硬碟的人也不該同時拿到它的紀錄。
- **備份什麼**：那個資料夾裡的 `VeriArchive backup <編號>` 有 `data`（完整的儲存庫副本）、`config.json`
  （設定檔）和 `witnesses`。只保留最新一份備份；只有在儲存庫完好、而且包含備份裡的全部內容時，才會取代它。
  有未完成的註冊、驗證或搬移時，不會備份。
- **見證點**：每次備份都會留下一個永遠不刪的小檔案，記下當時儲存庫的內容（驗證紀錄、它們的雜湊、每一份清單檔）。
  視窗啟動時，以及執行 `repo verify-history` 時，VeriArchive 會檢查儲存庫是否仍符合每一個見證點，並指出較舊的
  副本、從較舊備份還原的儲存庫、另一個儲存庫，或被改過的紀錄。
- **提醒**：「設定」頁會顯示上次備份；有紀錄還不在任何備份裡、而且上次備份已超過 30 天（或從未備份）時，
  「封存」頁會提醒您。

要還原時，關閉視窗，把儲存庫資料夾移到一旁，再把備份裡的 `data` 資料夾複製到程式的 `bin` 裡、命名為 `data`
（改過驗證政策的話，把備份的 `config.json` 也放在旁邊）。程式啟動時會直接開啟它（決策 0057），並檢查見證點。

### 兩台電腦

兩台電腦可以透過同一個備份資料夾（例如 NAS 上的共用資料夾）輪流使用同一個儲存庫（決策 0060）。第二台電腦從
備份建立，就像 `git init` 再 `git pull`：啟動第二台的程式，按「**初始化儲存庫**」，在「設定」頁選擇同一個備份資料夾，
再按「**從備份更新**」（`repo init`，接著 `repo update --from FOLDER`）；還沒有任何紀錄的儲存庫會取得整份備份。
請把它顯示的**紀錄核對碼**和第一台電腦「設定」頁顯示的比對（決策 0061）；
也可以手動把備份的 `data` 複製到第二台程式的 `bin` 裡，並在那裡選擇同一個備份資料夾。之後在每台電腦上，
工作前先從備份更新（「設定」頁的「**從備份更新**」，或 `repo update`），做完再備份。

- 更新只會加入另一台電腦記錄的內容；這台電腦已有的紀錄不會被改動或刪除。被取代的儲存庫會保留在旁邊
  （`data.before-update-<時間>`），只保留最近一份。
- 新的版次（新的基準）只有在您明確取用時才會加入（`repo update --newer-revision`；視窗中是
  「**更新並取用新版次**」），而且會先列出它的差異。
- 這台電腦在更新之前做的驗證，會接在備份的紀錄後面：請照更新時的說明，重新儲存它們的驗證報告。
- 兩台電腦都做了註冊、搬移或停用時，不會合併：請取用備份（`repo update --take-backup`，這台電腦的儲存庫會
  放到一旁），或用這台電腦的儲存庫取代備份（`repo backup --replace`）。
- 備份比較新時，視窗在註冊、驗證或搬移之前會先問您。

備份資料夾應該只有您能寫入：能寫入的人，就能加入從未做過的驗證紀錄。

## 圖形介面

`veriarchive-gui` 使用 GTK4 和 libadwaita（決策 0046），分為五個頁面：

- **封存**：查看狀態概覽、篩選封存清單及確認目前的連接位置。所選封存的詳細資料提供驗證、核對完整性、建立新版次、
  匯出、搬移和停用功能；捲動時，標題列會固定在上方。也可以一次驗證需要驗證的已連接封存。
- **裝置**：查看已連接的裝置、健康狀態、SMART、磁碟區和封存。
- **工作**：查看這個視窗的工作，以及從任何視窗或命令列啟動的未完成作業。
- **歷程**：查看所有封存的執行紀錄與結果頁。已得出結果的執行，可從結果頁儲存驗證報告。
- **設定**：查看儲存庫與驗證政策，變更介面語言。

「註冊封存」和「核對完整性」以對話方塊操作（決策 0049）。核對完整性不以任何一方為原始資料，
報告會列出雙方最近一次的完整驗證。

註冊、驗證、核對完整性、搬移和匯出都以工作執行並顯示進度，按「停止」即可結束。中斷的註冊、驗證和搬移，
可以在「工作」頁繼續或放棄。

裝置更換 USB 外接盒後，須先確認是同一個裝置，才能進行完整驗證。您可以讀取裝置本身的序號來確認，或自行確認。
封存已知道裝置本身序號的，不論怎麼連接都認得出來：從外接盒取出改接 SATA 時，會直接完整驗證，不必再確認（決策 0056）。
確認方式會記入歷程雜湊鏈；只有驗證通過，才會記錄新的外接盒或連接方式（決策 0047）。

圖形介面以一般權限執行。只有在您要求讀取外接盒內裝置本身的序號，或已連接裝置的 SMART 時，
才會啟動裝置身分讀取程式（`veriarchive-device-identity.exe`，僅 Windows）。Windows 每次都會詢問是否允許
該程式以系統管理員權限執行。讀取程式會讀取所有已連接裝置的身分與 SMART，不讀取檔案內容。

儲存庫會保存每次讀取的 SMART 資料。若最近一次讀取發現警訊，例如已重新配置或待處理的磁區，
「裝置」頁和「封存」頁都會標示。也可以在「設定」頁開啟自動讀取，於每次完整驗證開始時讀取 SMART，
並與該次執行一併記錄（決策 0052）。命令列不會要求系統管理員權限。

只有命令列能顯示封存的每個版次（`archive show`）、匯入清單檔（`import`）、寫出供 `sha256sum -c` 使用的清單
（`export-sha256sums`）、重建索引（`repo rebuild-index`）、在清單檔遺失時重新註冊（`register --lost-manifest`）、
選擇讀取策略（`--io hdd|ssd`），以及輸出 `--json`。

## 介面語言

命令列和圖形介面都支援英文與繁體中文（決策 0017）：依序看 `--lang en|zh-TW`、`VERIARCHIVE_LANG`、設定檔中的
`"language"`（圖形介面的「設定」頁會設定它），最後是系統的顯示語言。`--json` 的輸出一律是英文，結束代碼也不隨
語言改變。
