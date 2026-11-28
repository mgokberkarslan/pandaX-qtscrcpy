# Çoklu Android Kontrol Programı — QtScrcpy Çatalı Planı

**Temel:** [barry-ran/QtScrcpy](https://github.com/barry-ran/QtScrcpy) (C++/Qt, Apache-2.0), `dev` dalından çatal.
**Hedef:** Windows 10/11, giriş seviye PC, **ortalama 25 telefon (sabit üst sınır yok)**, kolay kullanım, düşük gecikme, düşük RAM/CPU.
**Not:** 25 sayısı bir sınır değil, ölçüm ve tasarım için kullanılan referans değer. Kodda telefon sayısına sabit bir sınır konmayacak. Izgara, dağıtım ve toplu işler her sayıda telefonla çalışacak; pratik sınırı sadece donanım (CPU/GPU/USB) belirler.

## 1. Zorunlu özellikler (MVP)
1. **Tek pencere ızgara görünümü:** Tüm telefonlar tek ana pencerede, canlı küçük ekranlar halinde. Ayrı pencere açılmaz.
2. **Senkron kontrol:** Izgarada herhangi bir telefona tıklayınca/kaydırınca **seçili tüm telefonlarda aynı (oransal) noktaya** aynı işlem uygulanır. Tuşlar (Geri/Ana ekran/Son uygulamalar/Güç/Ses) ve metin girişi de buna dahil.
3. **Toplu uygulama yönetimi:** Seçili telefonlara APK kurma/silme, uygulama açma/kapatma, önbellek/veri temizleme, dosya gönderme. Her telefon için ilerleme ve sonuç gösterilir.

Sonra: gruplar (kaydedilebilir telefon kümeleri), makro kaydet/oynat, zamanlanmış görevler.

## 2. QtScrcpy'de hazır olanlar (dokunmadan kullanılacak)
| Parça | Yer | Not |
|---|---|---|
| ADB, sunucu başlatma, video soketi, H.264 çözme (FFmpeg), kontrol mesajları | `QtScrcpy/QtScrcpyCore` (**git submodule**, ayrı repo) | Çekirdeğe mümkün olduğunca dokunma |
| OpenGL YUV çizim | `QtScrcpy/render/qyuvopenglwidget.*` | Her karo bunu kullanacak |
| Grup kontrolü (tıklamayı her telefonun kare boyutuna ölçekler) | `QtScrcpy/groupcontroller/groupcontroller.*` | Senkron kontrolün temeli, zaten oransal |
| Telefon penceresi (fare/klavye olayları, sürükle-bırak APK/dosya) | `QtScrcpy/ui/videoform.*` | Izgara karosuna dönüştürülecek |
| Ana diyalog (bağlan, ayarlar, kablosuz) | `QtScrcpy/ui/dialog.*` | Izgara penceresiyle birleştirilecek/sadeleşecek |
| Araç çubuğu (Geri/Ana ekran/Güç…) | `QtScrcpy/ui/toolform.*` | Ana pencere araç çubuğuna taşınacak |

**Önemli tespit:** `GroupController` her telefonu `VideoForm::isHost()` ile ayırıyor. Host olan telefonun olaylarını diğerlerine `device->mouseEvent(from, getFrameSize(serial), showSize)` ile dağıtıyor. Yani tıklamanın oransal kopyalanması **zaten çalışıyor**. Bizim işimiz: "host" kavramını "tıklanan karo host olur, seçili karolar alıcıdır" şekline çevirmek.

## 3. Yapılacak değişiklikler

### 3.1 Izgara penceresi (yeni: `ui/gridwindow.*`, `ui/devicetile.*`)
- `QMainWindow` + üstte araç çubuğu + ortada `QScrollArea` içinde akışkan `QGridLayout` (pencere genişliğine göre sütun sayısı otomatik).
- **DeviceTile:** `QYUVOpenGLWidget` + altta ince şerit (telefon adı/seri, bağlı/koptu durumu, FPS, seçim kutusu).
- `VideoForm`'un olay işleme mantığı (fare → `device->mouseEvent`, sürükle-bırak APK) karoya taşınır. Ya `VideoForm` gömülebilir hale getirilir (`Qt::Widget`, çerçevesiz, sabit oran) ya da ortak bir taban sınıfa çıkarılır. **Önce gömme yolunu dene**, daha az değişiklik gerektirir.
- Karoya **çift tıklama** → o telefon büyük görünümde (aynı pencerede yan panel veya tam ekran karo). Büyük görünümde de senkron kontrol çalışır.
- Telefon bağlanınca karo otomatik eklenir, kopunca gri "yeniden bağlanıyor" durumuna geçer.

### 3.2 Seçim ve senkron kontrol
- Araç çubuğunda: **Tümünü seç / Hiçbirini seçme / Senkron AÇIK-KAPALI** düğmesi.
- Senkron açıkken: tıklanan karo o anki "kaynak" olur. Olay kaynağa normal gider, `GroupController` aynı olayı **seçili diğer telefonlara** dağıtır.
- Senkron kapalıyken: sadece tıklanan telefon kontrol edilir.
- `GroupController::isHost()` mantığı: "VideoForm'daki sabit host bayrağı" yerine "olayın geldiği seri numarası" ile çalışacak şekilde güncellenir (olay kaynağını parametre olarak geç).
- Dağıtım kuyruğu: yavaş bir telefon diğerlerini bekletmesin (QtScrcpyCore kontrol soketi zaten asenkron; ölç ve gerekirse doğrula).
- **Metin girişi:** araç çubuğunda metin kutusu + "Gönder". Türkçe karakter/emoji için ASCII dışı metinde **panoya yaz + yapıştır** (`SET_CLIPBOARD` mesajı, `paste=true`) yöntemini kullan. README'ye göre şu anki "Ctrl+V metin olarak gönder" ASCII dışı karakterde çalışmıyor.

### 3.3 Toplu uygulama yönetimi (yeni: `ui/appmanagerpanel.*`, `util/batchadb.*`)
- Yan panel veya diyalog, işlemler **seçili telefonlara** uygulanır:
  - APK kur (dosya seç veya pencereye sürükle-bırak → seçili hepsine): `adb -s X install -r -g file.apk`
  - Uygulama listesi (ilk seçili telefondan `pm list packages -3`) → seç → kaldır / aç / durdur / verileri temizle
    - aç: `adb -s X shell monkey -p <paket> -c android.intent.category.LAUNCHER 1`
    - durdur: `am force-stop <paket>`; temizle: `pm clear <paket>`; kaldır: `adb -s X uninstall <paket>`
  - Dosya gönder: `adb -s X push <dosya> /sdcard/Download/`
- Eşzamanlılık sınırı (varsayılan **aynı anda 5 telefon**). `QProcess` havuzu, `adbprocess` sarmalayıcısı kullanılabilir.
- Sonuç tablosu: telefon | işlem | durum (bekliyor/sürüyor/başarılı/hata + mesaj).

### 3.4 Çok sayıda telefon için performans (referans: 25 telefon)
- Izgara için varsayılan ayar: **maks. boyut 480–640, bit hızı 1–2 Mbps, 15–20 fps**. Bunlar QtScrcpy'nin mevcut ayar alanları.
- Ekranda görünmeyen karonun çizimini durdur (`update()` çağırma). Mümkünse akışı da düşür.
- 25 ayrı `QOpenGLWidget` RAM/GPU'yu zorlarsa: **tek bir `QOpenGLWidget`** tüm karoları tek bağlamda çizer (2. aşama optimizasyonu, ilk sürümde gerekmeyebilir). Önce ölç.
- Donanım çözme (FFmpeg d3d11va/dxva2) seçeneğini kontrol et. QtScrcpyCore'da yoksa yazılım çözme 480p'de yeterli.
- Hedef: 25 telefon → **< 500 MB RAM**, giriş seviye 4 çekirdekte **< %40 CPU**. Görev Yöneticisi ile her aşamada ölç ve kaydet.
- Kaynak kullanımı telefon sayısıyla doğrusal artmalı. 25'in üstünde (ör. 40–50) de ölç ve darboğazı not et.

### 3.5 Kolay kullanım
- Program açılınca USB'deki telefonlar **otomatik bağlansın** (şu an "Cihazları yenile → Servisi başlat" elle yapılıyor).
- Kablosuz bağlantı: tek düğme ("Seçili USB telefonları kablosuza geçir": IP al + `tcpip 5555` + `connect`).
- Ayarlar sade bir diyalogda. Gelişmiş ayarlar (kayıt, keymap) bir "Gelişmiş" sekmesinde gizli.
- Arayüz dili: Türkçe çeviri dosyası ekle (`res/i18n`, Qt `.ts`).
- **Telefon ekranını kapalı tut** (ayar, sadece uygulamada; taslağa eklenmez): açıkken yansıtma sürerken telefonun kendi ekranı kapalı kalır (ısınma ve pil için). QtScrcpyCore'da hazır: `DeviceParams.closeScreen` / `setDisplayPower(false)`. Ayarlar penceresine bir onay kutusu; yeni bağlanan telefonlara uygulanır, bağlı olanlara anında `setDisplayPower` gönderilir. Telefona dokunulunca ekran açılmaz, görüntü yine gelir.

### 3.6 Çekirdek (QtScrcpyCore + render) gecikme/hız iyileştirmeleri
Kaynak incelemesi: QtScrcpyCore (son commit 2026-10, scrcpy 4.x protokolü) + `QtScrcpy/render/qyuvopenglwidget.cpp`.
Bu maddeler "tahmin" değil, kodda görülen durumlar. Her biri **önce ölçülecek, sonra değiştirilecek**.

**Şu anki görüntü yolu:** soket → `Demuxer` (ayrı thread, H.264 parser) → `Decoder::push` (aynı thread, **sadece yazılım FFmpeg H.264**) → `VideoBuffer` swap (mutex) → `Qt::QueuedConnection` ile **ana (GUI) thread** → `VideoForm::onFrame` → `QYUVOpenGLWidget::updateTextures` (3 düzlem için 3 kez `makeCurrent`/`glTexSubImage2D`/`doneCurrent`) → `update()`.
**Şu anki kontrol yolu:** fare olayı (GUI thread) → `InputConvertNormal` → `Controller::postControlMsg` (postEvent) → `Device` → `controlSocket->write` (GUI thread).

| # | Sorun (kodda görülen) | İyileştirme | Etki | Öncelik |
|---|---|---|---|---|
| 1 | **Her karede GL yüklemesi GUI thread'inde**, düzlem başına `makeCurrent/doneCurrent` (25 telefon × 3 = karede 75 bağlam değişimi). Ayrıca yükleme `VideoBuffer` kilidi tutulurken yapılıyor, decoder bekliyor | Yüklemeyi `paintGL` içine al: `onFrame` sadece "yeni kare var" bayrağı koysun, `paintGL` en son kareyi tek `makeCurrent` içinde yüklesin. Görünmeyen/küçültülmüş karo hiç yüklemesin. Kilit süresini kısalt (kopyala ya da üçlü tampon) | GUI thread rahatlar → **fare/tıklama gecikmesi** ve CPU düşer | **Yüksek** |
| 2 | **Kontrol mesajları GUI thread'inden yazılıyor**. Ekran çizimi yoğunken tıklama gecikir. Senkron modda 25 telefona sırayla yazılıyor | `Controller`/kontrol soketini ayrı bir `QThread`'e taşı (cihaz başına ya da tek ortak "input thread"). Senkron dağıtımda olayı bir kez seri hale getir, 25 sokete paralel yaz | Senkron tıklamada **telefonlar arası fark** azalır | **Yüksek** |
| 3 | Kontrol soketinde `TCP_NODELAY` ayarı **görülmedi** (Nagle algoritması küçük paketleri bekletebilir) | Kontrol ve video soketlerine `setSocketOption(QAbstractSocket::LowDelayOption, 1)`. Üst proje scrcpy'nin aynı şeyi yapıp yapmadığını kontrol et ve doğrula | Dokunma gecikmesinde ms seviyesinde kazanç (ölç) | **Yüksek** (küçük iş) |
| 4 | Fare sürüklemede her `MouseMove` ayrı mesaj olarak gidiyor. 25 telefon × yüksek frekanslı fare = mesaj seli | Hareket olaylarını birleştir: kare başına (~8 ms) en son konumu gönder. Basma/bırakma her zaman anında gitsin | CPU ve ADB trafiği düşer, kaydırma akıcılaşır | Orta |
| 5 | **Windows'ta donanım çözme yok** (sadece macOS'ta VideoToolbox/Metal yolu var). `Decoder::open()` sadece yazılım H.264 kullanıyor | FFmpeg `hw_device_ctx` ile **D3D11VA** (yedek: DXVA2) ekle. Başarısız olursa yazılıma dön. Izgaradaki küçük akışlarda yazılım yeterli olabilir; **büyük görünümde (1080p/60) donanım** kullan | Büyük görünümde CPU ciddi düşer | Orta |
| 6 | `Decoder`'ın kendi codec bağlamında düşük gecikme bayrakları yok (sadece demuxer'ın parser bağlamında `AV_CODEC_FLAG_LOW_DELAY` var) | Decoder'a `AV_CODEC_FLAG_LOW_DELAY` + `AV_CODEC_FLAG2_FAST` ekle. `thread_count=1` ya da sadece `FF_THREAD_SLICE` kullan (frame threading gecikme ekler) | Küçük ama ücretsiz kazanç | Orta (küçük iş) |
| 7 | Her telefon ayrı `QOpenGLWidget` (her biri ayrı FBO + birleştirme maliyeti) | Izgara için **tek `QOpenGLWidget`**, tüm karoları tek bağlamda tek geçişte çizsin (karo başına 3 doku) | 25 telefonda GPU/RAM ve çizim süresi düşer | Orta (1–3 ölçümden sonra) |
| 8 | `RenderExpiredFrames=0` varsayılan (eski kareyi atlar, iyi). `MaxFps=0` (sınırsız) | Izgara varsayılanı: `max_fps=20`, `max_size=640`, `video_bit_rate=2M`. Büyük görünüm: `max_fps=60`, tam çözünürlük. Karo büyütülünce **sadece o telefonun** akışı yeniden başlatılır | 25 telefonda en büyük kaynak kazancı | **Yüksek** |
| 9 | `videoform.cpp` `setFrameSize` + `updateTextures` her karede çağrılıyor | Boyut değişmediyse `setFrameSize`'ı atla (zaten kontrol var, doğrula). Ekran dönünce doku yeniden oluşturma tek sefer olsun | Küçük | Düşük |
| 10 | Görünmeyen ya da uzun süre dokunulmayan telefonlar da tam hızda kodlamaya devam ediyor; telefon sürekli ısınıyor (kullanıcı ısınma sorunu bildirdi) | **Akışı yavaşlatma:** ekranda görünmeyen (kaydırılmış / büyük ekran açıkken arkada kalan) ve N dakikadır dokunulmayan telefonların akışı düşük fps'e (ör. 5 fps) iner; dokunulunca ya da görünür olunca normale döner. scrcpy fps'i canlı değiştiremediği için akış yeniden başlatılır (kısa siyah ekran) — geçişte gecikmeyi ölç. Ayar: açık/kapalı + bekleme süresi | Telefon ısınması, pil, PC CPU ve USB yükü düşer | **Yüksek** (25 telefonda) |

**Ölçüm (her değişiklikten önce ve sonra):**
- **Uçtan uca gecikme:** Telefonda kronometre/ms saat uygulaması açık. Telefonu ve PC ekranını yüksek fps'li kamerayla birlikte çek, farkı oku. Ya da `send_frame_meta` PTS'i ile alım/çizim zamanlarını logla.
- **Dokunma gecikmesi:** Geliştirici seçeneklerinde "Dokunmaları göster" açık. Tıklama anı → noktanın ekranda görünmesi.
- **Senkron farkı:** 5–10 telefonda aynı tıklama, hepsini tek kamerayla çek, ilk ve son telefon arasındaki farka bak.
- **Kaynak:** Görev Yöneticisi + `QElapsedTimer` ile `paintGL`, decode ve upload süreleri (karo başına ortalama/maks.).
- Sonuçları `docs/perf.md` dosyasına tablo olarak yaz (değişiklik → önce/sonra).

**Çekirdek değişikliği kuralları:**
- `QtScrcpyCore`'u **çatalla**, `.gitmodules`'u kendi çatalına yönlendir. Her iyileştirme ayrı commit/dal olsun.
- Genel fayda sağlayanları (TCP_NODELAY, D3D11VA, düşük gecikme bayrakları) üst projeye PR olarak gönderebilirsin. Böylece güncellemeleri birleştirmek kolaylaşır.

## 4. Aşamalar
1. **Kurulum:** Çatal + `git clone --recursive`. Windows'ta Qt 5.15/6.x (MSVC 64-bit) + Visual Studio 2022 Build Tools + CMake ile **değiştirmeden derle ve çalıştır**. Bir telefonla dene.
2. **Izgara:** `GridWindow` + `DeviceTile`. Bağlanan telefonlar tek pencerede görünsün, tıklama tek telefonda çalışsın.
3. **Senkron:** Seçim + senkron düğmesi + `GroupController` güncellemesi + metin/pano gönderme.
4. **Toplu uygulama yönetimi:** Panel + toplu ADB işleri + sonuç tablosu.
5. **Performans ve gecikme (3.6):** Önce ölçüm altyapısı + temel ölçüm. Sonra sırayla: #8 akış ayarları → #10 görünmeyen/boşta telefonlarda akışı yavaşlatma → #3 TCP_NODELAY + #6 decoder bayrakları → #1 GL yüklemesini paintGL'e taşıma → #2 kontrol thread'i → #4 hareket birleştirme → #5 D3D11VA → #7 tek GL bağlamı. Her adımda ölç ve `docs/perf.md`'ye yaz.
6. **Kolaylık:** Otomatik bağlanma, kablosuza geçiş, Türkçe arayüz, paketleme (`windeployqt` + adb + scrcpy-server tek klasör/zip).
7. **Gruplar, makrolar, zamanlanmış görevler** (MVP sonrası, ayrıntı 3.7).

### 3.7 Aşama 7 ayrıntıları
**Gruplar (kaydedilebilir telefon kümeleri)**
- Seçili telefonları adlı bir grup olarak kaydet (seri numaralarıyla). Araç çubuğundaki grup listesinden seçince o telefonlar seçilir.
- Grup sil / üzerine yaz. Gruplar program kapanınca kaybolmaz (ayar dosyasında saklanır).
- Gruptaki bağlı olmayan telefonlar sessizce atlanır, durum çubuğunda "x/y telefon bulundu" gösterilir.

**Makro kaydet / oynat**
- Kayıt: bir karoya yapılan dokunma, sürükleme, tekerlek, tuş, araç çubuğu tuşları (Geri/Ana ekran/…) ve metin gönderme zaman damgasıyla kaydedilir.
- Konumlar ekran oranı olarak (0–1) saklanır; farklı çözünürlükteki telefonlarda oransal oynatılır.
- Oynatma: seçili telefonlara (ya da bir gruba), tekrar sayısı ve hız çarpanı ile. Durdur düğmesi her an çalışır; durdurulunca basılı kalan dokunma bırakılır.
- Makrolar JSON dosyası olarak saklanır (yeniden adlandır, sil).

**Zamanlanmış görevler**
- Görev = makro + hedef (grup ya da seçili telefonlar) + zaman (bir kez: tarih/saat; her gün: saat) + açık/kapalı.
- Program açıkken çalışır; kaçırılan görev (program kapalıyken) atlanır ve bir sonraki zamana kurulur.
- Son çalışma zamanı ve sonucu listede gösterilir.

**Test:** Makro JSON okuma/yazma, oynatma sırası/zamanlaması ve görev zaman hesabı için otomatik testler (`tests/`); arayüz telefonsuz deneme karolarıyla, oynatma telefonla denenir.

## 5. Riskler ve notlar
- **Submodule:** Çekirdek değişikliği gerekirse `QtScrcpyCore`'u da çatalla ve `.gitmodules` URL'sini kendi çatalına çevir. URL şu an SSH (`git@github.com:`), gerekirse HTTPS'e çevir.
- **Üst projeyi takip:** `upstream` remote ekle. Değişiklikleri mümkün olduğunca yeni dosyalarda tut, birleştirme (merge) kolay olsun.
- **Xiaomi/Redmi/Poco/Oppo:** "USB hata ayıklama (güvenlik ayarları)" kapalıysa dokunma gönderilemez.
- **USB:** Çok sayıda telefon için güç beslemeli hub'lar. Toplu APK kurulumunda eşzamanlılığı sınırla.
- **Lisans:** Apache-2.0. `LICENSE` ve atıfları koru, değiştirdiğin dosyalara değişiklik notu ekle. Panda'nın kodu, markası ve görselleri kullanılmaz.

## 6. Windows'taki Claude Code için başlangıç komutu
> Bu PLAN.md'ye göre çalışıyoruz. barry-ran/QtScrcpy'nin çatalını recursive klonla. Önce Aşama 1: Windows'ta gereken araçları (Qt MSVC 64-bit, VS 2022 Build Tools, CMake) kontrol et, eksikleri bana söyle, projeyi değiştirmeden derleyip çalıştır. Sonra Aşama 2'ye (tek pencere ızgara) geç. Her aşamada derle, bir telefonla test et, sonucu bana bildir.
