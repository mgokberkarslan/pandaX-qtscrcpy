// pandaX: groups, macros, scheduled tasks panel. See automationpanel.h.
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimeEdit>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "automationpanel.h"
#include "pandasettings.h"
#include "../groupcontroller/inputsync.h"

namespace {
// Macro positions are fractions; replay them against a virtual 10000x10000
// tile (the core maps pos * frameSize / showSize).
const QSize kVirtualShow(10000, 10000);

enum TaskCol { TcEnabled = 0, TcMacro, TcTarget, TcWhen, TcNext, TcResult, TcCount };

QString targetLabel(const QString &target)
{
    if (target.startsWith("group:")) {
        return AutomationPanel::tr("Grup: %1").arg(target.mid(6));
    }
    return AutomationPanel::tr("Seçili telefonlar");
}

void fillTargets(QComboBox *box, const QString &current = QString())
{
    box->clear();
    box->addItem(AutomationPanel::tr("Seçili telefonlar"), "selected");
    const auto groups = PandaSettings::instance().groups();
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        box->addItem(AutomationPanel::tr("Grup: %1").arg(it.key()), "group:" + it.key());
    }
    const int idx = box->findData(current);
    box->setCurrentIndex(idx >= 0 ? idx : 0);
}

QString when(const ScheduledTask &t)
{
    if (t.mode == ScheduledTask::Mode::Daily) {
        return AutomationPanel::tr("Her gün %1").arg(t.dailyAt.toString("HH:mm"));
    }
    return AutomationPanel::tr("Bir kez %1").arg(t.onceAt.toString("dd.MM.yyyy HH:mm"));
}
} // namespace

AutomationPanel::AutomationPanel(Host host, QWidget *parent) : QWidget(parent), m_host(std::move(host))
{
    setStyleSheet("QLabel { border: none; background: transparent; }");
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    auto *tabs = new QTabWidget(this);
    tabs->addTab(buildGroupsTab(), tr("Gruplar"));
    tabs->addTab(buildMacrosTab(), tr("Makrolar"));
    tabs->addTab(buildSchedulesTab(), tr("Zamanlanmış"));
    root->addWidget(tabs);
    // Re-read groups/macros when a tab is opened (files may change outside).
    connect(tabs, &QTabWidget::currentChanged, this, [this](int index) {
        if (index == 0) {
            refreshGroups();
        } else if (index == 1 && !m_player.isPlaying()) {
            refreshMacros();
        }
    });

    connect(&m_player, &MacroPlayer::progress, this, [this](int round, int rounds) {
        m_macroStatus->setText(tr("Oynatılıyor: %1 (%2/%3)").arg(m_player.macroName()).arg(round).arg(rounds));
    });
    connect(&m_player, &MacroPlayer::finished, this, [this](bool completed) {
        m_macroStatus->setText(completed ? tr("Bitti: %1").arg(m_player.macroName())
                                         : tr("Durduruldu: %1").arg(m_player.macroName()));
        if (!m_runningTaskId.isEmpty()) {
            if (ScheduledTask *t = m_scheduler.find(m_runningTaskId)) {
                t->lastResult = completed ? tr("tamamlandı") : tr("durduruldu");
            }
            m_runningTaskId.clear();
            saveSchedules();
            refreshScheduleTable();
        }
        m_playTargets.clear();
        updatePlayUi();
    });
    connect(&InputSync::instance(), &InputSync::recordedCountChanged, this, [this](int n) {
        m_macroStatus->setText(tr("Kaydediliyor… %1 olay").arg(n));
    });

    connect(&m_scheduler, &Scheduler::taskDue, this, &AutomationPanel::runTask);
    loadSchedules();
    m_scheduler.start(15000);
    // Keep the "next run" column fresh.
    auto *refresh = new QTimer(this);
    connect(refresh, &QTimer::timeout, this, &AutomationPanel::refreshScheduleTable);
    refresh->start(30000);

    refreshGroups();
    refreshMacros();
    refreshScheduleTable();
    updatePlayUi();
}

// ---- groups -------------------------------------------------------------------

QWidget *AutomationPanel::buildGroupsTab()
{
    auto *w = new QWidget(this);
    auto *l = new QVBoxLayout(w);
    auto *hint = new QLabel(tr("Seçili telefonları adlı bir grup olarak kaydedin; gruba çift tıklayınca o telefonlar seçilir."), w);
    hint->setWordWrap(true);
    l->addWidget(hint);
    m_groupList = new QListWidget(w);
    connect(m_groupList, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item) { applyGroup(item->data(Qt::UserRole).toString()); });
    l->addWidget(m_groupList, 1);
    auto *row = new QHBoxLayout();
    auto *save = new QPushButton(tr("Seçimi grup olarak kaydet…"), w);
    connect(save, &QPushButton::clicked, this, &AutomationPanel::saveSelectionAsGroup);
    auto *select = new QPushButton(tr("Seç"), w);
    connect(select, &QPushButton::clicked, this, [this]() {
        if (auto *item = m_groupList->currentItem()) {
            applyGroup(item->data(Qt::UserRole).toString());
        }
    });
    auto *del = new QPushButton(tr("Sil"), w);
    connect(del, &QPushButton::clicked, this, [this]() {
        auto *item = m_groupList->currentItem();
        if (!item) {
            return;
        }
        const QString name = item->data(Qt::UserRole).toString();
        if (QMessageBox::question(this, tr("Grubu sil"), tr("\"%1\" grubu silinsin mi?").arg(name)) == QMessageBox::Yes) {
            PandaSettings::instance().removeGroup(name);
            refreshGroups();
        }
    });
    row->addWidget(save);
    row->addWidget(select);
    row->addWidget(del);
    l->addLayout(row);
    return w;
}

void AutomationPanel::refreshGroups()
{
    m_groupList->clear();
    const auto groups = PandaSettings::instance().groups();
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        auto *item = new QListWidgetItem(tr("%1  (%2 telefon)").arg(it.key()).arg(it.value().size()), m_groupList);
        item->setData(Qt::UserRole, it.key());
        item->setToolTip(it.value().join("\n"));
    }
    refreshTargetCombos();
}

void AutomationPanel::saveSelectionAsGroup()
{
    const QStringList serials = m_host.selectedSerials();
    if (serials.isEmpty()) {
        emit message(tr("Önce ızgarada grup yapılacak telefonları seçin."));
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Grup kaydet"), tr("%1 telefon için grup adı:").arg(serials.size()),
                                               QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }
    if (PandaSettings::instance().groups().contains(name)
        && QMessageBox::question(this, tr("Grup kaydet"), tr("\"%1\" grubu zaten var. Üzerine yazılsın mı?").arg(name))
               != QMessageBox::Yes) {
        return;
    }
    PandaSettings::instance().setGroup(name, serials);
    refreshGroups();
    emit message(tr("\"%1\" grubu kaydedildi (%2 telefon).").arg(name).arg(serials.size()));
}

void AutomationPanel::applyGroup(const QString &name)
{
    const QStringList serials = PandaSettings::instance().groups().value(name);
    const QStringList all = m_host.allSerials();
    int found = 0;
    for (const QString &s : serials) {
        found += all.contains(s) ? 1 : 0;
    }
    m_host.selectSerials(serials);
    emit message(tr("\"%1\" grubu seçildi: %2/%3 telefon bulundu.").arg(name).arg(found).arg(serials.size()));
}

void AutomationPanel::refreshTargetCombos()
{
    if (m_playTarget) {
        fillTargets(m_playTarget, m_playTarget->currentData().toString());
    }
}

QStringList AutomationPanel::resolveTarget(const QString &target) const
{
    if (target.startsWith("group:")) {
        return PandaSettings::instance().groups().value(target.mid(6));
    }
    return m_host.selectedSerials();
}

// ---- macros -------------------------------------------------------------------

QWidget *AutomationPanel::buildMacrosTab()
{
    auto *w = new QWidget(this);
    auto *l = new QVBoxLayout(w);
    auto *hint = new QLabel(tr("Kayıt sırasında karolara yaptığınız dokunma, kaydırma, tuş, araç çubuğu tuşları ve "
                               "gönderilen metin kaydedilir. Konumlar orana göre saklanır, farklı ekranlarda da çalışır."), w);
    hint->setWordWrap(true);
    l->addWidget(hint);

    m_recordBtn = new QPushButton(w);
    connect(m_recordBtn, &QPushButton::clicked, this, &AutomationPanel::toggleRecording);
    l->addWidget(m_recordBtn);

    m_macroList = new QListWidget(w);
    connect(m_macroList, &QListWidget::currentRowChanged, this, [this]() { updatePlayUi(); });
    l->addWidget(m_macroList, 1);

    auto *form = new QFormLayout();
    m_playTarget = new QComboBox(w);
    fillTargets(m_playTarget);
    form->addRow(tr("Hedef"), m_playTarget);
    auto *opts = new QHBoxLayout();
    m_repeat = new QSpinBox(w);
    m_repeat->setRange(1, 9999);
    m_repeat->setSuffix(tr(" kez"));
    m_speed = new QDoubleSpinBox(w);
    m_speed->setRange(0.25, 4.0);
    m_speed->setSingleStep(0.25);
    m_speed->setValue(1.0);
    m_speed->setSuffix("x");
    opts->addWidget(new QLabel(tr("Tekrar"), w));
    opts->addWidget(m_repeat);
    opts->addWidget(new QLabel(tr("Hız"), w));
    opts->addWidget(m_speed);
    form->addRow(opts);
    l->addLayout(form);

    auto *row = new QHBoxLayout();
    m_playBtn = new QPushButton(tr("▶ Oynat"), w);
    connect(m_playBtn, &QPushButton::clicked, this, [this]() {
        QString why;
        if (!playMacro(selectedMacro(), m_playTarget->currentData().toString(), m_repeat->value(), m_speed->value(), &why)) {
            emit message(why);
        }
    });
    m_stopBtn = new QPushButton(tr("■ Durdur"), w);
    connect(m_stopBtn, &QPushButton::clicked, &m_player, &MacroPlayer::stop);
    auto *rename = new QPushButton(tr("Yeniden adlandır"), w);
    connect(rename, &QPushButton::clicked, this, [this]() {
        const QString old = selectedMacro();
        if (old.isEmpty()) {
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Yeniden adlandır"), tr("Yeni ad:"), QLineEdit::Normal, old, &ok).trimmed();
        if (!ok || name.isEmpty() || name == old) {
            return;
        }
        const QString dir = PandaSettings::instance().macroDir();
        Macro m;
        QString err;
        if (!Macro::load(QDir(dir).filePath(Macro::fileNameFor(old)), &m, &err)) {
            emit message(tr("Makro okunamadı: %1").arg(err));
            return;
        }
        m.name = name;
        if (m.save(dir, &err)) {
            if (Macro::fileNameFor(old) != Macro::fileNameFor(name)) {
                Macro::remove(dir, old);
            }
            refreshMacros();
        } else {
            emit message(tr("Makro kaydedilemedi: %1").arg(err));
        }
    });
    auto *del = new QPushButton(tr("Sil"), w);
    connect(del, &QPushButton::clicked, this, [this]() {
        const QString name = selectedMacro();
        if (!name.isEmpty()
            && QMessageBox::question(this, tr("Makroyu sil"), tr("\"%1\" makrosu silinsin mi?").arg(name)) == QMessageBox::Yes) {
            Macro::remove(PandaSettings::instance().macroDir(), name);
            refreshMacros();
        }
    });
    row->addWidget(m_playBtn);
    row->addWidget(m_stopBtn);
    row->addWidget(rename);
    row->addWidget(del);
    l->addLayout(row);

    m_macroStatus = new QLabel(w);
    m_macroStatus->setStyleSheet("color: #8a8a8a;");
    l->addWidget(m_macroStatus);
    return w;
}

void AutomationPanel::refreshMacros()
{
    const QString current = selectedMacro();
    m_macroList->clear();
    const QString dir = PandaSettings::instance().macroDir();
    for (const QString &name : Macro::listNames(dir)) {
        Macro m;
        Macro::load(QDir(dir).filePath(Macro::fileNameFor(name)), &m);
        auto *item = new QListWidgetItem(tr("%1  (%2 olay, %3 sn)").arg(name).arg(m.events.size()).arg(m.durationMs() / 1000.0, 0, 'f', 1),
                                         m_macroList);
        item->setData(Qt::UserRole, name);
        if (name == current) {
            m_macroList->setCurrentItem(item);
        }
    }
    if (!m_macroList->currentItem() && m_macroList->count() > 0) {
        m_macroList->setCurrentRow(0);
    }
    updatePlayUi();
}

QString AutomationPanel::selectedMacro() const
{
    auto *item = m_macroList ? m_macroList->currentItem() : nullptr;
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void AutomationPanel::toggleRecording()
{
    InputSync &sync = InputSync::instance();
    if (!sync.isRecording()) {
        sync.startRecording();
        m_macroStatus->setText(tr("Kaydediliyor… karolarda işlemlerinizi yapın."));
        emit message(tr("Makro kaydı başladı."));
        updatePlayUi();
        return;
    }
    Macro m;
    m.events = sync.stopRecording();
    updatePlayUi();
    if (m.events.isEmpty()) {
        m_macroStatus->setText(tr("Kayıt boş: bağlı bir telefonda işlem yapılmadı."));
        return;
    }
    bool ok = false;
    m.name = QInputDialog::getText(this, tr("Makroyu kaydet"), tr("%1 olay kaydedildi. Makro adı:").arg(m.events.size()),
                                   QLineEdit::Normal, tr("Makro %1").arg(QDateTime::currentDateTime().toString("dd.MM HH.mm")), &ok)
                 .trimmed();
    if (!ok || m.name.isEmpty()) {
        m_macroStatus->setText(tr("Kayıt kaydedilmedi."));
        return;
    }
    const QString dir = PandaSettings::instance().macroDir();
    if (Macro::listNames(dir).contains(m.name)
        && QMessageBox::question(this, tr("Makroyu kaydet"), tr("\"%1\" zaten var. Üzerine yazılsın mı?").arg(m.name)) != QMessageBox::Yes) {
        return;
    }
    QString err;
    if (!m.save(dir, &err)) {
        emit message(tr("Makro kaydedilemedi: %1").arg(err));
        return;
    }
    m_macroStatus->setText(tr("Kaydedildi: %1").arg(m.name));
    refreshMacros();
}

bool AutomationPanel::playMacro(const QString &name, const QString &target, int repeat, double speed, QString *why)
{
    if (name.isEmpty()) {
        *why = tr("Önce bir makro seçin.");
        return false;
    }
    if (m_player.isPlaying() || InputSync::instance().isRecording()) {
        *why = tr("Başka bir makro oynatılıyor ya da kayıt sürüyor.");
        return false;
    }
    Macro m;
    QString err;
    if (!Macro::load(QDir(PandaSettings::instance().macroDir()).filePath(Macro::fileNameFor(name)), &m, &err)) {
        *why = tr("Makro bulunamadı: %1").arg(name);
        return false;
    }
    const QStringList serials = resolveTarget(target);
    int live = 0;
    for (const QString &s : serials) {
        live += m_host.frameSizeOf(s).isValid() ? 1 : 0;
    }
    if (live == 0) {
        *why = tr("Hedefte bağlı telefon yok (%1).").arg(targetLabel(target));
        return false;
    }
    m_playTargets = serials;
    if (!m_player.play(m, repeat, speed, [this](const MacroEvent &e) { sendToPhones(e); })) {
        *why = tr("Makro boş.");
        return false;
    }
    emit message(tr("\"%1\" %2 telefonda oynatılıyor.").arg(name).arg(live));
    updatePlayUi();
    return true;
}

void AutomationPanel::sendToPhones(const MacroEvent &e)
{
    // Resolve devices per event: a phone may reconnect or rotate mid-macro.
    QList<qsc::IDevice *> devices;
    QList<QSize> frames;
    for (const QString &serial : qAsConst(m_playTargets)) {
        const QSize fs = m_host.frameSizeOf(serial);
        auto dev = qsc::IDeviceManage::getInstance().getDevice(serial);
        if (dev && fs.isValid()) {
            devices << dev.data();
            frames << fs;
        }
    }
    const QPointF p(e.x * kVirtualShow.width(), e.y * kVirtualShow.height());
    const auto mods = static_cast<Qt::KeyboardModifiers>(e.modifiers);
    switch (e.kind) {
    case MacroEvent::Kind::Mouse: {
        QMouseEvent ev(static_cast<QEvent::Type>(e.qtType), p, p, static_cast<Qt::MouseButton>(e.button),
                       static_cast<Qt::MouseButtons>(e.buttons), mods);
        for (int i = 0; i < devices.size(); ++i) {
            devices[i]->mouseEvent(&ev, frames[i], kVirtualShow);
        }
        break;
    }
    case MacroEvent::Kind::Wheel: {
        QWheelEvent ev(p, p, QPoint(), e.angleDelta, Qt::NoButton, mods, Qt::NoScrollPhase, false);
        for (int i = 0; i < devices.size(); ++i) {
            devices[i]->wheelEvent(&ev, frames[i], kVirtualShow);
        }
        break;
    }
    case MacroEvent::Kind::Key: {
        QKeyEvent ev(static_cast<QEvent::Type>(e.qtType), e.key, mods, e.text, e.autoRepeat);
        for (int i = 0; i < devices.size(); ++i) {
            devices[i]->keyEvent(&ev, frames[i], kVirtualShow);
        }
        break;
    }
    case MacroEvent::Kind::Action:
        for (qsc::IDevice *d : devices) {
            InputSync::runAction(d, e.text);
        }
        break;
    case MacroEvent::Kind::Text:
        InputSync::sendTextToDevices(devices, e.text);
        break;
    }
}

void AutomationPanel::updatePlayUi()
{
    const bool recording = InputSync::instance().isRecording();
    const bool playing = m_player.isPlaying();
    m_recordBtn->setText(recording ? tr("■ Kaydı bitir") : tr("● Kaydı başlat"));
    m_recordBtn->setStyleSheet(recording ? "QPushButton { background: #a32020; color: white; font-weight: bold; }" : QString());
    m_recordBtn->setEnabled(!playing);
    m_playBtn->setEnabled(!recording && !playing && !selectedMacro().isEmpty());
    m_stopBtn->setEnabled(playing);
}

// ---- schedules ------------------------------------------------------------------

QWidget *AutomationPanel::buildSchedulesTab()
{
    auto *w = new QWidget(this);
    auto *l = new QVBoxLayout(w);
    auto *hint = new QLabel(tr("Görevler program açıkken çalışır. Program kapalıyken kaçırılan zamanlar atlanır."), w);
    hint->setWordWrap(true);
    l->addWidget(hint);
    m_taskTable = new QTableWidget(0, TcCount, w);
    m_taskTable->setHorizontalHeaderLabels({tr("Açık"), tr("Makro"), tr("Hedef"), tr("Zaman"), tr("Sonraki"), tr("Son sonuç")});
    m_taskTable->verticalHeader()->setVisible(false);
    m_taskTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_taskTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_taskTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_taskTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_taskTable->horizontalHeader()->setStretchLastSection(true);
    connect(m_taskTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) { editSchedule(row); });
    connect(m_taskTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (item->column() != TcEnabled) {
            return;
        }
        if (ScheduledTask *t = m_scheduler.find(item->data(Qt::UserRole).toString())) {
            const bool on = item->checkState() == Qt::Checked;
            if (t->enabled != on) {
                t->enabled = on;
                saveSchedules();
                QTimer::singleShot(0, this, &AutomationPanel::refreshScheduleTable);
            }
        }
    });
    l->addWidget(m_taskTable, 1);

    auto *row = new QHBoxLayout();
    auto *add = new QPushButton(tr("Ekle…"), w);
    connect(add, &QPushButton::clicked, this, [this]() { editSchedule(-1); });
    auto *edit = new QPushButton(tr("Düzenle…"), w);
    connect(edit, &QPushButton::clicked, this, [this]() {
        if (m_taskTable->currentRow() >= 0) {
            editSchedule(m_taskTable->currentRow());
        }
    });
    auto *del = new QPushButton(tr("Sil"), w);
    connect(del, &QPushButton::clicked, this, [this]() {
        const int r = m_taskTable->currentRow();
        if (r < 0 || QMessageBox::question(this, tr("Görevi sil"), tr("Seçili görev silinsin mi?")) != QMessageBox::Yes) {
            return;
        }
        const QString id = m_taskTable->item(r, TcEnabled)->data(Qt::UserRole).toString();
        auto &tasks = m_scheduler.tasks();
        for (int i = 0; i < tasks.size(); ++i) {
            if (tasks[i].id == id) {
                tasks.removeAt(i);
                break;
            }
        }
        saveSchedules();
        refreshScheduleTable();
    });
    auto *now = new QPushButton(tr("Şimdi çalıştır"), w);
    connect(now, &QPushButton::clicked, this, [this]() {
        const int r = m_taskTable->currentRow();
        if (r >= 0) {
            runTask(m_taskTable->item(r, TcEnabled)->data(Qt::UserRole).toString());
        }
    });
    row->addWidget(add);
    row->addWidget(edit);
    row->addWidget(del);
    row->addWidget(now);
    l->addLayout(row);
    return w;
}

void AutomationPanel::loadSchedules()
{
    m_scheduler.setTasks(ScheduledTask::load(PandaSettings::instance().raw()));
}

void AutomationPanel::saveSchedules()
{
    ScheduledTask::save(PandaSettings::instance().raw(), m_scheduler.tasks());
}

void AutomationPanel::refreshScheduleTable()
{
    const QSignalBlocker block(m_taskTable);
    const int keep = m_taskTable->currentRow();
    const auto &tasks = m_scheduler.tasks();
    const QDateTime now = QDateTime::currentDateTime();
    m_taskTable->setRowCount(tasks.size());
    for (int r = 0; r < tasks.size(); ++r) {
        const ScheduledTask &t = tasks[r];
        auto *on = new QTableWidgetItem();
        on->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        on->setCheckState(t.enabled ? Qt::Checked : Qt::Unchecked);
        on->setData(Qt::UserRole, t.id);
        m_taskTable->setItem(r, TcEnabled, on);
        m_taskTable->setItem(r, TcMacro, new QTableWidgetItem(t.macro));
        m_taskTable->setItem(r, TcTarget, new QTableWidgetItem(targetLabel(t.target)));
        m_taskTable->setItem(r, TcWhen, new QTableWidgetItem(when(t)));
        const QDateTime next = t.nextRun(now);
        m_taskTable->setItem(r, TcNext, new QTableWidgetItem(next.isValid() ? next.toString("dd.MM HH:mm") : QString("—")));
        const QString last = t.lastRun.isValid() ? t.lastRun.toString("dd.MM HH:mm") + " · " + t.lastResult : QString();
        m_taskTable->setItem(r, TcResult, new QTableWidgetItem(last));
    }
    if (keep >= 0 && keep < tasks.size()) {
        m_taskTable->selectRow(keep);
    }
}

void AutomationPanel::editSchedule(int row)
{
    ScheduledTask task;
    task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    task.dailyAt = QTime(9, 0);
    task.onceAt = QDateTime::currentDateTime().addSecs(3600);
    if (row >= 0) {
        if (ScheduledTask *t = m_scheduler.find(m_taskTable->item(row, TcEnabled)->data(Qt::UserRole).toString())) {
            task = *t;
        }
    }
    const QStringList macros = Macro::listNames(PandaSettings::instance().macroDir());
    if (macros.isEmpty()) {
        emit message(tr("Önce Makrolar sekmesinde bir makro kaydedin."));
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(row >= 0 ? tr("Görevi düzenle") : tr("Yeni görev"));
    auto *form = new QFormLayout(&dlg);
    auto *macro = new QComboBox(&dlg);
    macro->addItems(macros);
    macro->setCurrentIndex(qMax(0, macros.indexOf(task.macro)));
    auto *target = new QComboBox(&dlg);
    fillTargets(target, task.target);
    auto *mode = new QComboBox(&dlg);
    mode->addItem(tr("Her gün"), "daily");
    mode->addItem(tr("Bir kez"), "once");
    mode->setCurrentIndex(task.mode == ScheduledTask::Mode::Once ? 1 : 0);
    auto *time = new QTimeEdit(task.dailyAt.isValid() ? task.dailyAt : QTime(9, 0), &dlg);
    time->setDisplayFormat("HH:mm");
    auto *dateTime = new QDateTimeEdit(task.onceAt.isValid() ? task.onceAt : QDateTime::currentDateTime().addSecs(3600), &dlg);
    dateTime->setDisplayFormat("dd.MM.yyyy HH:mm");
    dateTime->setCalendarPopup(true);
    auto *repeat = new QSpinBox(&dlg);
    repeat->setRange(1, 9999);
    repeat->setValue(task.repeat);
    auto *enabled = new QCheckBox(tr("Açık"), &dlg);
    enabled->setChecked(task.enabled || row < 0);
    form->addRow(tr("Makro"), macro);
    form->addRow(tr("Hedef"), target);
    form->addRow(tr("Tekrarlanma"), mode);
    form->addRow(tr("Saat"), time);
    form->addRow(tr("Tarih ve saat"), dateTime);
    form->addRow(tr("Makro tekrar sayısı"), repeat);
    form->addRow(enabled);
    auto sync = [=]() {
        const bool daily = mode->currentData().toString() == "daily";
        time->setEnabled(daily);
        dateTime->setEnabled(!daily);
    };
    connect(mode, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, sync);
    sync();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    buttons->button(QDialogButtonBox::Save)->setText(tr("Kaydet"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("İptal"));
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    task.macro = macro->currentText();
    task.target = target->currentData().toString();
    task.mode = mode->currentData().toString() == "daily" ? ScheduledTask::Mode::Daily : ScheduledTask::Mode::Once;
    task.dailyAt = time->time();
    task.onceAt = dateTime->dateTime();
    task.repeat = repeat->value();
    task.enabled = enabled->isChecked();
    if (task.mode == ScheduledTask::Mode::Once && task.onceAt <= QDateTime::currentDateTime() && task.enabled) {
        emit message(tr("Uyarı: seçilen tarih geçmişte, görev çalışmayacak."));
    }
    if (ScheduledTask *existing = m_scheduler.find(task.id)) {
        *existing = task;
    } else {
        m_scheduler.tasks().append(task);
    }
    saveSchedules();
    refreshScheduleTable();
}

void AutomationPanel::runTask(const QString &id)
{
    ScheduledTask *t = m_scheduler.find(id);
    if (!t) {
        return;
    }
    t->lastRun = QDateTime::currentDateTime();
    QString why;
    if (playMacro(t->macro, t->target, t->repeat, 1.0, &why)) {
        m_runningTaskId = id;
        t->lastResult = tr("çalışıyor");
        emit message(tr("Zamanlanmış görev başladı: %1").arg(t->macro));
    } else {
        t->lastResult = tr("atlandı: %1").arg(why);
        emit message(tr("Zamanlanmış görev çalışmadı: %1").arg(why));
    }
    saveSchedules();
    refreshScheduleTable();
}
