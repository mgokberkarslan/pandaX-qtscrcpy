# pandaX: fills QtScrcpy/res/i18n/tr_TR.ts with Turkish translations of the
# upstream QtScrcpy strings. pandaX's own strings are written in Turkish in
# the source, so they need no entry here (Qt falls back to the source text).
#
# Usage (from the repo root):
#   lupdate -no-obsolete -locations none QtScrcpy -ts QtScrcpy/res/i18n/tr_TR.ts
#   python -I ci/pandax/translate_tr.py QtScrcpy/res/i18n/tr_TR.ts
#   lrelease QtScrcpy/res/i18n/tr_TR.ts
import sys
import xml.etree.ElementTree as ET

TR = {
    # Dialog
    "show": "göster", "quit": "çıkış", "original": "orijinal", "display": "ekran", "camera": "kamera",
    "back": "arka", "front": "ön", "no lock": "kilitleme yok",
    "FFmpeg + OpenGL (Universal Default)": "FFmpeg + OpenGL (genel varsayılan)",
    "VideoToolbox + Metal (Apple Silicon Only)": "VideoToolbox + Metal (yalnızca Apple Silicon)",
    "Start Config": "Başlangıç ayarları", "Advanced Display": "Gelişmiş ekran", "Advanced Config": "Gelişmiş ayarlar",
    "Advanced display": "Gelişmiş ekran", "Primary display": "Ana ekran", "Existing display ID": "Mevcut ekran kimliği",
    "New virtual display": "Yeni sanal ekran", "Display mode": "Ekran modu", "Display ID": "Ekran kimliği",
    "Virtual size / DPI": "Sanal boyut / DPI", "Crop": "Kırp",
    "Resize virtual display with window": "Sanal ekranı pencereyle yeniden boyutlandır",
    "Server default": "Sunucu varsayılanı", "IME policy": "Klavye (IME) politikası",
    "Show system decorations": "Sistem süslemelerini göster", "Destroy content on close": "Kapatınca içeriği yok et",
    "Keep device active": "Cihazı etkin tut", "refresh": "yenile", "Start app": "Uygulama başlat",
    "Application configuration": "Uygulama ayarları", "Automatic": "Otomatik", "Language": "Dil",
    "Window title": "Pencere başlığı", "Push file path": "Dosya gönderme yolu", "Unlimited": "Sınırsız",
    "Maximum FPS": "En yüksek FPS", "Render expired video frames": "Geciken video karelerini de çiz",
    "Software OpenGL": "Yazılım OpenGL", "OpenGL ES": "OpenGL ES", "Desktop OpenGL": "Masaüstü OpenGL",
    "Takes effect after restarting QtScrcpy.": "Program yeniden başlatılınca geçerli olur.",
    "OpenGL backend": "OpenGL arka ucu", "Device server path": "Cihazdaki sunucu yolu",
    "Use bundled ADB": "Paketteki ADB'yi kullan", "ADB executable": "ADB programı",
    "Codec options": "Kodek seçenekleri", "Codec name": "Kodek adı", "Log level": "Günlük seviyesi",
    "Open Config Directory": "Ayar klasörünü aç", "Open Keymap Directory": "Tuş eşleme klasörünü aç",
    "Save": "Kaydet", "Save failed": "Kaydedilemedi", "Unable to save config.ini.": "config.ini kaydedilemedi.",
    "Configuration saved": "Ayarlar kaydedildi",
    "The settings were saved to config.ini. Restart QtScrcpy for all changes to take effect.":
        "Ayarlar config.ini dosyasına kaydedildi. Tüm değişikliklerin geçerli olması için programı yeniden başlatın.",
    "Open directory failed": "Klasör açılamadı", "Notice": "Bilgi", "Hidden here!": "Program burada gizlendi!",
    "invalid display ID": "geçersiz ekran kimliği",
    "flex display requires video, a new virtual display, and no crop":
        "esnek ekran için video, yeni bir sanal ekran ve kırpmasız görüntü gerekir",
    "camera preview requires Android 12 or later": "kamera önizlemesi Android 12 veya üstünü gerektirir",
    "virtual display requires Android 10 or later": "sanal ekran Android 10 veya üstünü gerektirir",
    "could not verify Android version for camera preview": "kamera önizlemesi için Android sürümü doğrulanamadı",
    "no device": "cihaz yok", "stop preview first": "önce önizlemeyi durdurun",
    "camera refresh failed": "kameralar yenilenemedi", "camera refreshed": "kameralar yenilendi",
    "no camera": "kamera yok", "stop server first": "önce sunucuyu durdurun",
    "app refresh failed": "uygulamalar yenilenemedi", "apps refreshed": "uygulamalar yenilendi",
    "no launchable app": "başlatılabilir uygulama yok", "select path": "yol seç", "Clear History": "Geçmişi temizle",
    # PresetConfigDialog
    "Settings": "Ayarlar", "Encoding Optimization Level": "Kodlama iyileştirme seviyesi", "Profile:": "Profil:",
    # QObject (console notices)
    "This software is completely open source and free. Use it at your own risk. You can download it at the following address:":
        "Bu yazılım tamamen açık kaynak ve ücretsizdir. Kullanım riski size aittir. Şu adresten indirebilirsiniz:",
    "If you need more professional batch control mirror software, you can try the following software:":
        "Daha profesyonel toplu kontrol yazılımı gerekiyorsa şunu deneyebilirsiniz:",
    "If you need more professional game keymap mirror software, you can try the following software:":
        "Daha profesyonel oyun tuş eşleme yazılımı gerekiyorsa şunu deneyebilirsiniz:",
    "If you need more professional PC remote software, you can try the following software:":
        "Daha profesyonel uzak masaüstü yazılımı gerekiyorsa şunu deneyebilirsiniz:",
    "You can contact me with telegram <https://t.me/+Ylf_5V_rDCMyODQ1>":
        "Telegram ile iletişim: <https://t.me/+Ylf_5V_rDCMyODQ1>",
    # ToolForm
    "Tool": "Araçlar", "group control": "grup kontrolü", "full screen (Ctrl+F)": "tam ekran (Ctrl+F)",
    "expand notify (Ctrl+N)": "bildirimleri aç (Ctrl+N)",
    "expand settings panel (Ctrl+Alt+N)": "ayarlar panelini aç (Ctrl+Alt+N)",
    "rotate device (Ctrl+R)": "cihazı döndür (Ctrl+R)", "touch switch": "dokunmaları göster",
    "open screen": "ekranı aç", "close screen (Ctrl+O)": "ekranı kapat (Ctrl+O)", "power (Ctrl+P)": "güç (Ctrl+P)",
    "volume up (Ctrl+Up)": "ses aç (Ctrl+Yukarı)", "volume down (Ctrl+Down)": "ses kıs (Ctrl+Aşağı)",
    "app switch (Ctrl+S)": "son uygulamalar (Ctrl+S)", "menu (Ctrl+M)": "menü (Ctrl+M)",
    "home (Ctrl+H)": "ana ekran (Ctrl+H)", "return (Ctrl+B)": "geri (Ctrl+B)", "screen shot": "ekran görüntüsü",
    "torch": "fener", "zoom out": "uzaklaştır", "zoom in": "yakınlaştır", "copy clipboard text": "panodaki metni kopyala",
    # VideoForm
    "file does not exist": "dosya bulunamadı",
    # Widget (dialog.ui)
    "Use Simple Mode": "Basit modu kullan", "Simple Mode": "Basit mod", "WIFI Connect": "Wi-Fi ile bağlan",
    "USB Connect": "USB ile bağlan", "Double click to connect:": "Bağlanmak için çift tıklayın:",
    "auto update": "otomatik yenile", "adb command:": "adb komutu:", "execute": "çalıştır", "terminate": "durdur",
    "clear": "temizle", "video source:": "görüntü kaynağı:", "camera:": "kamera:", "bit rate:": "bit hızı:",
    "max size:": "en büyük boyut:", "Decode Mode:": "Çözme modu:",
    "FFmpeg: better compatibility; VideoToolbox: Apple Silicon only":
        "FFmpeg: daha uyumlu; VideoToolbox: yalnızca Apple Silicon",
    "Codec Mode:": "Kodek modu:",
    "Encoder selection: Default uses system auto-select; presets enable vendor-specific tuning.":
        "Kodlayıcı seçimi: Varsayılan, sistemin otomatik seçimini kullanır; ön ayarlar üreticiye özel ayar yapar.",
    "Default (Auto)": "Varsayılan (otomatik)",
    "Open encoder advanced settings: optimization levels for visual quality and performance.":
        "Gelişmiş kodlayıcı ayarları: görüntü kalitesi ve performans için iyileştirme seviyeleri.",
    "Encoder Settings...": "Kodlayıcı ayarları…",
    "record format：": "kayıt biçimi:", "record format:": "kayıt biçimi:",
    "lock orientation:": "yönü kilitle:", "record save path:": "kayıt klasörü:", "refresh script": "betiği yenile",
    "apply": "uygula", "show fps": "FPS göster", "background record": "arka planda kaydet",
    "always on top": "her zaman üstte", "record screen": "ekranı kaydet", "reverse connection": "ters bağlantı",
    "screen-off": "ekranı kapat", "frameless": "çerçevesiz", "stay awake": "uyanık tut",
    "show toolbar": "araç çubuğunu göster",
    "Quit the app when the window is closed instead of hiding it to the system tray":
        "Pencere kapatılınca sistem tepsisine gizlemek yerine programdan çık",
    "quit on close": "kapatınca çık", "USB line": "USB bağlantısı", "device name:": "cihaz adı:",
    "update name": "adı güncelle", "device serial:": "cihaz seri no:", "start server": "sunucuyu başlat",
    "stop server": "sunucuyu durdur", "stop all server": "tüm sunucuları durdur", "refresh devices": "cihazları yenile",
    "get device IP": "cihaz IP'sini al", "start adbd": "adbd'yi başlat", "install sndcpy": "sndcpy kur",
    "start audio": "sesi başlat", "stop audio": "sesi durdur", "Wireless": "Kablosuz",
    "wireless connect": "kablosuz bağlan", "wireless disconnect": "kablosuz bağlantıyı kes",
}

PANDAX_CONTEXTS = {"GridWindow", "DeviceTile", "AppManagerPanel", "BatchAdb", "SettingsDialog", "InputSync",
                   "MacroPanel", "MacroRecorder", "MacroPlayer", "SchedulerDialog", "Scheduler"}


def main(path):
    tree = ET.parse(path)
    root = tree.getroot()
    root.set("language", "tr_TR")
    done, missing = 0, []
    for ctx in root.findall("context"):
        name = ctx.find("name").text
        for msg in ctx.findall("message"):
            src = msg.find("source").text or ""
            tr = msg.find("translation")
            if name in PANDAX_CONTEXTS:
                continue  # Turkish already in the source
            if src in TR:
                tr.text = TR[src]
                tr.attrib.pop("type", None)
                done += 1
            elif src.strip() and not src.startswith("http") and src not in ("QuickMirror", "QuickAssistant", "QuickDesk"):
                missing.append(f"{name}: {src}")
    tree.write(path, encoding="utf-8", xml_declaration=True)
    sys.stdout.reconfigure(encoding="utf-8")
    print(f"translated {done}, missing {len(missing)}")
    for m in missing:
        print("  missing:", m)


if __name__ == "__main__":
    main(sys.argv[1])
