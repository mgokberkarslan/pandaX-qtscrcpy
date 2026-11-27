// pandaX: batch app management for the selected phones. See appmanagerpanel.h.
#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

#include "appmanagerpanel.h"
#include "pandasettings.h"

namespace {

enum Column { ColPhone = 0, ColOperation, ColStatus, ColMessage, ColCount };

QString statusText(BatchAdb::Status s)
{
    switch (s) {
    case BatchAdb::Status::Pending:
        return AppManagerPanel::tr("bekliyor");
    case BatchAdb::Status::Running:
        return AppManagerPanel::tr("sürüyor");
    case BatchAdb::Status::Success:
        return AppManagerPanel::tr("başarılı");
    case BatchAdb::Status::Failed:
        return AppManagerPanel::tr("hata");
    case BatchAdb::Status::Cancelled:
        return AppManagerPanel::tr("iptal");
    }
    return QString();
}

QColor statusColor(BatchAdb::Status s)
{
    switch (s) {
    case BatchAdb::Status::Running:
        return QColor("#4aa3ff");
    case BatchAdb::Status::Success:
        return QColor("#6fcf6f");
    case BatchAdb::Status::Failed:
        return QColor("#ff6b6b");
    default:
        return QColor("#9a9a9a");
    }
}
} // namespace

AppManagerPanel::AppManagerPanel(TargetProvider targets, QWidget *parent)
    : QWidget(parent), m_targets(std::move(targets))
{
    buildUi();
    connect(&m_batch, &BatchAdb::jobAdded, this, &AppManagerPanel::onJobAdded);
    connect(&m_batch, &BatchAdb::jobChanged, this, &AppManagerPanel::onJobChanged);
    connect(&m_batch, &BatchAdb::jobsRemoved, this, &AppManagerPanel::onJobsRemoved);
    connect(&m_batch, &BatchAdb::jobFinished, this, [this](int id) {
        if (id != m_listJobId) {
            return;
        }
        const BatchAdb::Job *job = m_batch.job(id);
        if (!job || job->status != BatchAdb::Status::Success) {
            m_packageSource->setText(tr("Liste alınamadı."));
            return;
        }
        // AdbProcess joins output chunks without separators, so split on the
        // "package:" prefix instead of on line breaks.
        QStringList pkgs;
        for (const QString &part : job->output.split("package:", Qt::SkipEmptyParts)) {
            const QString pkg = part.trimmed();
            if (!pkg.isEmpty()) {
                pkgs << pkg;
            }
        }
        std::sort(pkgs.begin(), pkgs.end());
        m_packageList->clear();
        m_packageList->addItems(pkgs);
        applyFilter();
        m_packageSource->setText(tr("%1 uygulama · kaynak: %2").arg(pkgs.size()).arg(m_names.value(job->serial, job->serial)));
    });
}

void AppManagerPanel::buildUi()
{
    // The app-wide theme draws boxes around plain labels; not wanted here.
    setStyleSheet("QLabel { border: none; background: transparent; }");
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);

    m_targetHint = new QLabel(tr("İşlemler ızgarada <b>seçili</b> telefonlara uygulanır."), this);
    m_targetHint->setWordWrap(true);
    root->addWidget(m_targetHint);

    // Files
    auto *filesBox = new QGroupBox(tr("Kurulum ve dosya"), this);
    auto *fl = new QHBoxLayout(filesBox);
    auto *installBtn = new QPushButton(tr("APK kur…"), filesBox);
    installBtn->setToolTip(tr("adb install -r -g (güncelleme olarak kurar, izinleri verir). "
                              "APK'yı pencereye sürükleyip bırakarak da kurabilirsiniz."));
    connect(installBtn, &QPushButton::clicked, this, &AppManagerPanel::chooseApks);
    auto *pushBtn = new QPushButton(tr("Dosya gönder…"), filesBox);
    pushBtn->setToolTip(tr("Seçilen dosyaları telefonların %1 klasörüne kopyalar").arg(PandaSettings::instance().pushDir()));
    connect(pushBtn, &QPushButton::clicked, this, &AppManagerPanel::choosePushFiles);
    fl->addWidget(installBtn);
    fl->addWidget(pushBtn);
    root->addWidget(filesBox);

    // Apps
    auto *appsBox = new QGroupBox(tr("Uygulamalar"), this);
    auto *al = new QVBoxLayout(appsBox);
    auto *row = new QHBoxLayout();
    auto *refreshBtn = new QPushButton(tr("Listeyi yenile"), appsBox);
    refreshBtn->setToolTip(tr("Uygulama listesini ilk seçili telefondan alır"));
    connect(refreshBtn, &QPushButton::clicked, this, &AppManagerPanel::refreshPackages);
    m_showSystem = new QCheckBox(tr("Sistem uygulamaları"), appsBox);
    row->addWidget(refreshBtn);
    row->addWidget(m_showSystem);
    row->addStretch(1);
    al->addLayout(row);

    m_filter = new QLineEdit(appsBox);
    m_filter->setPlaceholderText(tr("Paket adında ara…"));
    m_filter->setClearButtonEnabled(true);
    connect(m_filter, &QLineEdit::textChanged, this, &AppManagerPanel::applyFilter);
    al->addWidget(m_filter);

    m_packageList = new QListWidget(appsBox);
    m_packageList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_packageList->setMinimumHeight(140);
    al->addWidget(m_packageList, 1);
    m_packageSource = new QLabel(tr("Liste boş. \"Listeyi yenile\" ile alın."), appsBox);
    m_packageSource->setStyleSheet("color: #8a8a8a;");
    al->addWidget(m_packageSource);

    auto *actions = new QHBoxLayout();
    auto addAction = [this, appsBox, actions](const QString &text, const QString &tip, std::function<void()> fn) {
        auto *b = new QPushButton(text, appsBox);
        b->setToolTip(tip);
        connect(b, &QPushButton::clicked, this, fn);
        actions->addWidget(b);
    };
    addAction(tr("Aç"), tr("Uygulamayı başlatır"), [this]() {
        runOnPackages(tr("Aç"), [](const QString &p) {
            return QStringList{"shell", "monkey", "-p", p, "-c", "android.intent.category.LAUNCHER", "1"};
        }, BatchAdb::Check::Monkey, false);
    });
    addAction(tr("Durdur"), tr("am force-stop"), [this]() {
        runOnPackages(tr("Durdur"), [](const QString &p) { return QStringList{"shell", "am", "force-stop", p}; },
                      BatchAdb::Check::ExitCode, false);
    });
    addAction(tr("Verileri temizle"), tr("pm clear: uygulamanın tüm verilerini ve önbelleğini siler"), [this]() {
        runOnPackages(tr("Verileri temizle"), [](const QString &p) { return QStringList{"shell", "pm", "clear", p}; },
                      BatchAdb::Check::OutputSuccess, true);
    });
    addAction(tr("Kaldır"), tr("adb uninstall"), [this]() {
        runOnPackages(tr("Kaldır"), [](const QString &p) { return QStringList{"uninstall", p}; },
                      BatchAdb::Check::OutputSuccess, true);
    });
    al->addLayout(actions);
    root->addWidget(appsBox, 2);

    // Results
    auto *resBox = new QGroupBox(tr("Sonuçlar"), this);
    auto *rl = new QVBoxLayout(resBox);
    m_table = new QTableWidget(0, ColCount, resBox);
    m_table->setHorizontalHeaderLabels({tr("Telefon"), tr("İşlem"), tr("Durum"), tr("Mesaj")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setWordWrap(false);
    m_table->horizontalHeader()->setSectionResizeMode(ColPhone, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(ColOperation, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(ColStatus, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(true);
    rl->addWidget(m_table, 1);

    auto *bottom = new QHBoxLayout();
    m_summary = new QLabel(resBox);
    bottom->addWidget(m_summary, 1);
    bottom->addWidget(new QLabel(tr("Aynı anda:"), resBox));
    m_concurrency = new QSpinBox(resBox);
    m_concurrency->setRange(1, 50);
    m_batch.setMaxConcurrent(PandaSettings::instance().batchConcurrency());
    m_concurrency->setValue(m_batch.maxConcurrent());
    m_concurrency->setToolTip(tr("Aynı anda işlem yapılan telefon sayısı. USB hub'ı zorlamamak için düşük tutun."));
    connect(m_concurrency, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        m_batch.setMaxConcurrent(v);
        PandaSettings::instance().setBatchConcurrency(v);
    });
    bottom->addWidget(m_concurrency);
    auto *cancelBtn = new QPushButton(tr("Bekleyenleri iptal et"), resBox);
    connect(cancelBtn, &QPushButton::clicked, &m_batch, &BatchAdb::cancelPending);
    auto *clearBtn = new QPushButton(tr("Bitenleri temizle"), resBox);
    connect(clearBtn, &QPushButton::clicked, &m_batch, &BatchAdb::clearFinished);
    bottom->addWidget(cancelBtn);
    bottom->addWidget(clearBtn);
    rl->addLayout(bottom);
    root->addWidget(resBox, 3);

    updateSummary();
}

void AppManagerPanel::applySettings()
{
    m_concurrency->setValue(PandaSettings::instance().batchConcurrency());
}

QList<AppManagerPanel::Phone> AppManagerPanel::requireTargets()
{
    const QList<Phone> phones = m_targets ? m_targets() : QList<Phone>();
    for (const Phone &p : phones) {
        m_names.insert(p.first, p.second);
    }
    if (phones.isEmpty()) {
        emit message(tr("Önce ızgarada en az bir telefon seçin."));
    }
    return phones;
}

void AppManagerPanel::chooseApks()
{
    const QList<Phone> phones = requireTargets();
    if (phones.isEmpty()) {
        return;
    }
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Kurulacak APK dosyaları"), QString(),
                                                            tr("Android paketleri (*.apk)"));
    installOrPush(phones, files);
}

void AppManagerPanel::choosePushFiles()
{
    const QList<Phone> phones = requireTargets();
    if (phones.isEmpty()) {
        return;
    }
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Gönderilecek dosyalar"));
    if (files.isEmpty()) {
        return;
    }
    for (const Phone &p : phones) {
        for (const QString &f : files) {
            m_batch.addJob(p.first, tr("Gönder: %1").arg(QFileInfo(f).fileName()),
                           {"push", QFileInfo(f).absoluteFilePath(), PandaSettings::instance().pushDir() + QFileInfo(f).fileName()});
        }
    }
}

void AppManagerPanel::installOrPush(const QList<Phone> &phones, const QStringList &files)
{
    for (const Phone &p : phones) {
        m_names.insert(p.first, p.second);
    }
    for (const Phone &p : phones) {
        for (const QString &f : files) {
            QFileInfo info(f);
            if (!info.isFile()) {
                continue;
            }
            if (info.suffix().compare("apk", Qt::CaseInsensitive) == 0) {
                m_batch.addJob(p.first, tr("Kur: %1").arg(info.fileName()),
                               {"install", "-r", "-g", info.absoluteFilePath()}, BatchAdb::Check::OutputSuccess);
            } else {
                m_batch.addJob(p.first, tr("Gönder: %1").arg(info.fileName()),
                               {"push", info.absoluteFilePath(), PandaSettings::instance().pushDir() + info.fileName()});
            }
        }
    }
}

void AppManagerPanel::refreshPackages()
{
    const QList<Phone> phones = requireTargets();
    if (phones.isEmpty()) {
        return;
    }
    QStringList args{"shell", "pm", "list", "packages"};
    if (!m_showSystem->isChecked()) {
        args << "-3";
    }
    m_packageSource->setText(tr("Liste alınıyor…"));
    m_listJobId = m_batch.addJob(phones.first().first, tr("Uygulama listesi"), args);
}

QStringList AppManagerPanel::selectedPackages() const
{
    QStringList pkgs;
    for (QListWidgetItem *item : m_packageList->selectedItems()) {
        if (!item->isHidden()) {
            pkgs << item->text();
        }
    }
    return pkgs;
}

void AppManagerPanel::runOnPackages(const QString &operation, std::function<QStringList(const QString &)> args,
                                    BatchAdb::Check check, bool confirm)
{
    const QStringList pkgs = selectedPackages();
    if (pkgs.isEmpty()) {
        emit message(tr("Önce listeden en az bir uygulama seçin."));
        return;
    }
    const QList<Phone> phones = requireTargets();
    if (phones.isEmpty()) {
        return;
    }
    if (confirm) {
        const QString list = pkgs.size() <= 5 ? pkgs.join("\n") : pkgs.mid(0, 5).join("\n") + QString("\n… (+%1)").arg(pkgs.size() - 5);
        const auto answer = QMessageBox::question(
            this, operation,
            tr("%1 telefonda şu uygulamalar için \"%2\" yapılsın mı?\n\n%3\n\nBu işlem geri alınamaz.")
                .arg(phones.size()).arg(operation, list),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }
    }
    for (const Phone &p : phones) {
        for (const QString &pkg : pkgs) {
            m_batch.addJob(p.first, QString("%1: %2").arg(operation, pkg), args(pkg), check);
        }
    }
}

void AppManagerPanel::applyFilter()
{
    const QString f = m_filter->text().trimmed();
    for (int i = 0; i < m_packageList->count(); ++i) {
        QListWidgetItem *item = m_packageList->item(i);
        item->setHidden(!f.isEmpty() && !item->text().contains(f, Qt::CaseInsensitive));
    }
}

// ---- result table -----------------------------------------------------------

void AppManagerPanel::onJobAdded(int id)
{
    const BatchAdb::Job *job = m_batch.job(id);
    if (!job) {
        return;
    }
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    for (int c = 0; c < ColCount; ++c) {
        m_table->setItem(row, c, new QTableWidgetItem());
    }
    m_table->item(row, ColPhone)->setText(m_names.value(job->serial, job->serial));
    m_table->item(row, ColPhone)->setToolTip(job->serial);
    m_table->item(row, ColOperation)->setText(job->operation);
    m_rowOfJob.insert(id, row);
    onJobChanged(id);
    m_table->scrollToBottom();
}

void AppManagerPanel::onJobChanged(int id)
{
    const BatchAdb::Job *job = m_batch.job(id);
    const int row = m_rowOfJob.value(id, -1);
    if (!job || row < 0) {
        return;
    }
    QTableWidgetItem *st = m_table->item(row, ColStatus);
    st->setText(statusText(job->status));
    st->setForeground(statusColor(job->status));
    m_table->item(row, ColMessage)->setText(job->message);
    m_table->item(row, ColMessage)->setToolTip(job->output.isEmpty() ? job->message : job->output);
    updateSummary();
}

void AppManagerPanel::onJobsRemoved(const QList<int> &ids)
{
    QList<int> rows;
    for (int id : ids) {
        const int row = m_rowOfJob.take(id);
        rows << row;
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows) {
        m_table->removeRow(row);
    }
    // Rows shifted: rebuild the id -> row map.
    QList<int> remaining = m_rowOfJob.keys();
    std::sort(remaining.begin(), remaining.end());
    m_rowOfJob.clear();
    for (int i = 0; i < remaining.size(); ++i) {
        m_rowOfJob.insert(remaining[i], i);
    }
    updateSummary();
}

void AppManagerPanel::updateSummary()
{
    using S = BatchAdb::Status;
    m_summary->setText(tr("%1 başarılı · %2 hata · %3 sürüyor · %4 bekliyor")
                           .arg(m_batch.countWithStatus(S::Success))
                           .arg(m_batch.countWithStatus(S::Failed))
                           .arg(m_batch.countWithStatus(S::Running))
                           .arg(m_batch.countWithStatus(S::Pending)));
}
