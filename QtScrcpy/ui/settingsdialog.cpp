// pandaX: simple settings window. See settingsdialog.h.
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "config.h"
#include "pandasettings.h"
#include "settingsdialog.h"

SettingsDialog::SettingsDialog(QWidget *advancedWindow, QWidget *parent)
    : QDialog(parent), m_advanced(advancedWindow)
{
    setWindowTitle(tr("Ayarlar"));
    setStyleSheet("QLabel { border: none; background: transparent; }");
    auto *root = new QVBoxLayout(this);

    auto *stream = new QGroupBox(tr("Izgaradaki görüntü"), this);
    auto *sf = new QFormLayout(stream);
    m_maxSize = new QComboBox(stream);
    for (int v : {480, 640, 720, 1024, 1280}) {
        m_maxSize->addItem(QString("%1 px").arg(v), v);
    }
    m_maxSize->addItem(tr("Tam çözünürlük"), 0);
    sf->addRow(tr("En büyük kenar"), m_maxSize);
    m_bitRate = new QSpinBox(stream);
    m_bitRate->setRange(1, 16);
    m_bitRate->setSuffix(" Mbps");
    sf->addRow(tr("Bit hızı"), m_bitRate);
    m_maxFps = new QComboBox(stream);
    for (int v : {10, 15, 20, 30, 60}) {
        m_maxFps->addItem(QString("%1 fps").arg(v), v);
    }
    m_maxFps->addItem(tr("Sınırsız"), 0);
    sf->addRow(tr("Kare hızı"), m_maxFps);
    auto *hint = new QLabel(tr("Çok telefonda düşük değerler daha az RAM/CPU kullanır. "
                               "Değişiklik yeni bağlanan telefonlarda geçerli olur."), stream);
    hint->setWordWrap(true);
    hint->setStyleSheet("color: #8a8a8a;");
    sf->addRow(hint);
    root->addWidget(stream);

    auto *conn = new QGroupBox(tr("Bağlantı"), this);
    auto *cf = new QVBoxLayout(conn);
    m_autoConnect = new QCheckBox(tr("Takılan telefonları otomatik bağla"), conn);
    m_autoReconnect = new QCheckBox(tr("Bağlantısı kopan telefonu yeniden bağla"), conn);
    cf->addWidget(m_autoConnect);
    cf->addWidget(m_autoReconnect);
    root->addWidget(conn);

    auto *batch = new QGroupBox(tr("Toplu işlemler"), this);
    auto *bf = new QFormLayout(batch);
    m_concurrency = new QSpinBox(batch);
    m_concurrency->setRange(1, 50);
    bf->addRow(tr("Aynı anda işlem yapılan telefon"), m_concurrency);
    m_pushDir = new QLineEdit(batch);
    bf->addRow(tr("Dosyaların gönderileceği klasör"), m_pushDir);
    root->addWidget(batch);

    auto *ui = new QGroupBox(tr("Arayüz"), this);
    auto *uf = new QFormLayout(ui);
    m_language = new QComboBox(ui);
    m_language->addItem(tr("Otomatik (sistem dili)"), "Auto");
    m_language->addItem("Türkçe", "tr_TR");
    m_language->addItem("English", "en_US");
    m_language->addItem("简体中文", "zh_CN");
    m_language->addItem("日本語", "ja_JP");
    m_language->addItem("한국어", "ko_KR");
    uf->addRow(tr("Dil (yeniden başlatınca)"), m_language);
    root->addWidget(ui);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Save)->setText(tr("Kaydet"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("İptal"));
    auto *advancedBtn = buttons->addButton(tr("Gelişmiş ayarlar…"), QDialogButtonBox::ResetRole);
    advancedBtn->setToolTip(tr("QtScrcpy'nin tüm ayarlarını içeren pencere (kayıt, tuş eşleme, kablosuz bağlantı, adb komutu…)"));
    connect(advancedBtn, &QPushButton::clicked, this, [this]() {
        // This dialog is modal; close it first or it would block the advanced window.
        reject();
        if (m_advanced) {
            m_advanced->show();
            m_advanced->raise();
            m_advanced->activateWindow();
        }
    });
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        save();
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    load();
}

void SettingsDialog::load()
{
    PandaSettings &s = PandaSettings::instance();
    m_maxSize->setCurrentIndex(qMax(0, m_maxSize->findData(s.gridMaxSize())));
    m_bitRate->setValue(s.gridBitRateMbps());
    m_maxFps->setCurrentIndex(qMax(0, m_maxFps->findData(s.gridMaxFps())));
    m_autoConnect->setChecked(s.autoConnect());
    m_autoReconnect->setChecked(s.autoReconnect());
    m_concurrency->setValue(s.batchConcurrency());
    m_pushDir->setText(s.pushDir());
    m_language->setCurrentIndex(qMax(0, m_language->findData(Config::getInstance().getLanguage())));
}

void SettingsDialog::save()
{
    PandaSettings &s = PandaSettings::instance();
    s.setGridMaxSize(m_maxSize->currentData().toInt());
    s.setGridBitRateMbps(m_bitRate->value());
    s.setGridMaxFps(m_maxFps->currentData().toInt());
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
}
