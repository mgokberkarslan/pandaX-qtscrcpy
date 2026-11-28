// pandaX: settings side panel. See settingspanel.h.
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

#include <QDir>
#include <QProcess>

#include "config.h"
#include "pandasettings.h"
#include "pxlog.h"
#include "settingspanel.h"

namespace {
QLabel *sectionLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text.toUpper(), parent);
    l->setObjectName("sectionLabel");
    return l;
}
} // namespace

SettingsPanel::SettingsPanel(QWidget *advancedWindow, QWidget *parent) : QWidget(parent), m_advanced(advancedWindow)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: #14171B; }");
    auto *body = new QWidget(scroll);
    scroll->setWidget(body);
    outer->addWidget(scroll);

    auto *root = new QVBoxLayout(body);
    root->setContentsMargins(18, 14, 18, 18);
    root->setSpacing(10);

    root->addWidget(sectionLabel(tr("Izgaradaki görüntü"), body));
    auto *sf = new QFormLayout();
    sf->setLabelAlignment(Qt::AlignLeft);
    m_maxSize = new QComboBox(body);
    for (int v : {480, 640, 720, 1024, 1280}) {
        m_maxSize->addItem(QString("%1 px").arg(v), v);
    }
    m_maxSize->addItem(tr("Tam çözünürlük"), 0);
    sf->addRow(tr("En büyük kenar"), m_maxSize);
    m_bitRate = new QSpinBox(body);
    m_bitRate->setRange(1, 16);
    m_bitRate->setSuffix(" Mbps");
    sf->addRow(tr("Bit hızı"), m_bitRate);
    m_maxFps = new QComboBox(body);
    for (int v : {10, 15, 20, 30, 60}) {
        m_maxFps->addItem(QString("%1 fps").arg(v), v);
    }
    m_maxFps->addItem(tr("Sınırsız"), 0);
    sf->addRow(tr("Kare hızı"), m_maxFps);
    root->addLayout(sf);
    auto *hint = new QLabel(tr("Düşük değerler telefonları daha az ısıtır, bilgisayarı daha az yorar. "
                               "Yeni bağlanan telefonlarda geçerli olur."), body);
    hint->setObjectName("hint");
    hint->setWordWrap(true);
    root->addWidget(hint);

    root->addSpacing(6);
    root->addWidget(sectionLabel(tr("Telefon"), body));
    m_keepScreenOff = new QCheckBox(tr("Yansıtırken telefon ekranını kapalı tut"), body);
    m_keepScreenOff->setToolTip(tr("Telefonun kendi ekranı kapanır, görüntü pandaX'te gelmeye devam eder. "
                                   "Isınmayı ve pil tüketimini azaltır. Telefonun güç tuşu ekranı tekrar açar."));
    root->addWidget(m_keepScreenOff);
    auto *screenHint = new QLabel(tr("Bağlı telefonlara hemen uygulanır. Şarjdaki telefonlar uyku moduna da geçmez."), body);
    screenHint->setObjectName("hint");
    screenHint->setWordWrap(true);
    root->addWidget(screenHint);

    root->addSpacing(6);
    root->addWidget(sectionLabel(tr("Bağlantı"), body));
    m_autoConnect = new QCheckBox(tr("Telefonları otomatik bağla"), body);
    m_autoConnect->setToolTip(tr("Açılışta ve sonradan takılan telefonları kendiliğinden bağlar"));
    m_autoReconnect = new QCheckBox(tr("Kopan telefonu yeniden bağla"), body);
    root->addWidget(m_autoConnect);
    root->addWidget(m_autoReconnect);

    root->addSpacing(6);
    root->addWidget(sectionLabel(tr("Toplu işlemler"), body));
    auto *bf = new QFormLayout();
    m_concurrency = new QSpinBox(body);
    m_concurrency->setRange(1, 50);
    bf->addRow(tr("Aynı anda işlem"), m_concurrency);
    m_pushDir = new QLineEdit(body);
    bf->addRow(tr("Dosya klasörü"), m_pushDir);
    root->addLayout(bf);

    root->addSpacing(6);
    root->addWidget(sectionLabel(tr("Arayüz"), body));
    auto *uf = new QFormLayout();
    m_language = new QComboBox(body);
    m_language->addItem(tr("Otomatik (sistem dili)"), "Auto");
    m_language->addItem("Türkçe", "tr_TR");
    m_language->addItem("English", "en_US");
    m_language->addItem("简体中文", "zh_CN");
    m_language->addItem("日本語", "ja_JP");
    m_language->addItem("한국어", "ko_KR");
    uf->addRow(tr("Dil"), m_language);
    root->addLayout(uf);

    auto *save = new QPushButton(tr("Kaydet"), body);
    save->setObjectName("accentBtn");
    connect(save, &QPushButton::clicked, this, &SettingsPanel::save);
    root->addWidget(save);

    // Shortcuts live here instead of on the main screen (user decision).
    root->addSpacing(8);
    root->addWidget(sectionLabel(tr("Kısayollar"), body));
    auto *keys = new QGridLayout();
    keys->setHorizontalSpacing(12);
    keys->setVerticalSpacing(7);
    const QList<QPair<QString, QString>> rows = {
        {tr("Ctrl + tık"), tr("Telefonu seç / seçimi kaldır")},
        {tr("Ctrl + sürükle"), tr("Kutuyla toplu seç")},
        {tr("Boş yere tık"), tr("Seçimi temizle")},
        {tr("Ctrl + tekerlek"), tr("Karo boyutu (touchpad: iki parmak)")},
        {tr("Sağ tık"), tr("İşlem menüsü (seçililerin hepsine)")},
        {tr("Sağ tık (büyük ekran)"), tr("Geri; ekran kapalıysa açar")},
        {tr("Çift tık (ad)"), tr("Büyük ekranda aç")},
        {tr("Ctrl + ← → ↑ ↓"), tr("Büyük ekranda komşu telefona geç")},
        {tr("Orta tık"), tr("Ana ekran")},
        {tr("Ctrl + F"), tr("Telefon ara")},
        {tr("F5"), tr("Telefonları bağla")},
        {tr("Esc"), tr("Büyük ekranı kapat")},
    };
    for (int i = 0; i < rows.size(); ++i) {
        auto *k = new QLabel(rows[i].first, body);
        k->setStyleSheet("font-weight: 600; font-size: 12px;");
        auto *v = new QLabel(rows[i].second, body);
        v->setStyleSheet("color: #C6CBD2; font-size: 12px;");
        v->setWordWrap(true);
        keys->addWidget(k, i, 0, Qt::AlignTop);
        keys->addWidget(v, i, 1);
    }
    keys->setColumnStretch(1, 1);
    root->addLayout(keys);
    auto *syncNote = new QLabel(tr("Seçili bir telefona dokununca hareket seçili telefonların hepsine gider. "
                                   "Tek telefonda çalışmak için seçimi temizleyin."), body);
    syncNote->setObjectName("hint");
    syncNote->setWordWrap(true);
    root->addWidget(syncNote);

    root->addSpacing(8);
    auto *advanced = new QPushButton(tr("Gelişmiş ayarlar…"), body);
    advanced->setToolTip(tr("QtScrcpy'nin tüm ayarları (kayıt, tuş eşleme, adb komutu…)"));
    connect(advanced, &QPushButton::clicked, this, [this]() {
        if (m_advanced) {
            m_advanced->show();
            m_advanced->raise();
            m_advanced->activateWindow();
        }
    });
    root->addWidget(advanced);
    auto *logBtn = new QPushButton(tr("Tanı kaydını göster"), body);
    logBtn->setToolTip(tr("Bağlantı sorunlarında bu dosyayı gönderin (telefon içeriği yazılmaz)"));
    connect(logBtn, &QPushButton::clicked, this, []() {
        // Opens Explorer with pandax-log.txt selected.
        QProcess::startDetached("explorer.exe", {"/select,", QDir::toNativeSeparators(PxLog::filePath())});
    });
    root->addWidget(logBtn);
    root->addStretch(1);

    load();
}

void SettingsPanel::load()
{
    PandaSettings &s = PandaSettings::instance();
    m_maxSize->setCurrentIndex(qMax(0, m_maxSize->findData(s.gridMaxSize())));
    m_bitRate->setValue(s.gridBitRateMbps());
    m_maxFps->setCurrentIndex(qMax(0, m_maxFps->findData(s.gridMaxFps())));
    m_keepScreenOff->setChecked(s.keepScreenOff());
    m_autoConnect->setChecked(s.autoConnect());
    m_autoReconnect->setChecked(s.autoReconnect());
    m_concurrency->setValue(s.batchConcurrency());
    m_pushDir->setText(s.pushDir());
    m_language->setCurrentIndex(qMax(0, m_language->findData(Config::getInstance().getLanguage())));
}

void SettingsPanel::save()
{
    PandaSettings &s = PandaSettings::instance();
    s.setGridMaxSize(m_maxSize->currentData().toInt());
    s.setGridBitRateMbps(m_bitRate->value());
    s.setGridMaxFps(m_maxFps->currentData().toInt());
    const bool screenOffChanged = s.keepScreenOff() != m_keepScreenOff->isChecked();
    s.setKeepScreenOff(m_keepScreenOff->isChecked());
    s.setAutoConnect(m_autoConnect->isChecked());
    s.setAutoReconnect(m_autoReconnect->isChecked());
    s.setBatchConcurrency(m_concurrency->value());
    s.setPushDir(m_pushDir->text());
    s.raw().sync();

    const QString lang = m_language->currentData().toString();
    if (lang != Config::getInstance().getLanguage()) {
        Config::getInstance().updateCommonConfig({{"Language", lang}});
        QMessageBox::information(this, tr("Dil"), tr("Dil değişikliği program yeniden başlatılınca uygulanır."));
    }
    emit settingsSaved();
    // After settingsSaved so its more specific status message is the one shown.
    if (screenOffChanged) {
        emit keepScreenOffChanged(m_keepScreenOff->isChecked());
    }
}
