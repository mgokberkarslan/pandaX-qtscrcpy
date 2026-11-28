// pandaX: phone action menu. See actionmenu.h.
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>

#include "actionmenu.h"
#include "pxstyle.h"

ActionMenu::ActionMenu(Mode mode, QWidget *parent) : QFrame(parent), m_mode(mode)
{
    setObjectName("actionMenu");
    if (mode == Mode::Popup) {
        setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
        setAttribute(Qt::WA_DeleteOnClose);
        setFixedWidth(272);
    } else {
        setFixedWidth(250);
    }
    setStyleSheet(QStringLiteral(R"(
QWidget { background: transparent; }
#actionMenu { background: %1; border: %2; border-radius: 12px; }
#actionMenu QLabel { background: transparent; border: none; }
QPushButton#menuItem { background: transparent; border: none; border-radius: 7px; padding: 0px;
    text-align: left; color: #E6E8EB; font-size: 13px; }
QPushButton#menuItem:hover { background: #262B33; }
QPushButton#menuItemDanger { background: transparent; border: none; border-radius: 7px; padding: 0px;
    text-align: left; color: #F08A80; font-size: 13px; }
QPushButton#menuItemDanger:hover { background: #2E2424; }
QToolButton { background: transparent; border: none; border-radius: 6px; }
QToolButton:hover { background: #262B33; }
QToolButton#keyBtn { background: #262B33; border: none; border-radius: 8px; min-height: 30px; }
QToolButton#keyBtn:hover { background: #303640; }
QLineEdit { background: #14171B; border: 1px solid #2C323A; border-radius: 8px; padding: 5px 8px; color: #E6E8EB; }
QLineEdit:focus { border-color: #3B6FE0; }
)").arg(mode == Mode::Popup ? "#1C2026" : "transparent", mode == Mode::Popup ? "1px solid #323843" : "none"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    // Header (popup only): who the actions go to.
    if (mode == Mode::Popup) {
        auto *head = new QHBoxLayout();
        auto *titles = new QVBoxLayout();
        titles->setSpacing(1);
        m_title = new QLabel(this);
        m_title->setStyleSheet("font-weight: 600; font-size: 13px; color: #E6E8EB;");
        m_subtitle = new QLabel(this);
        m_subtitle->setStyleSheet("font-size: 11px; color: #8C939E;");
        m_subtitle->setWordWrap(true);
        titles->addWidget(m_title);
        titles->addWidget(m_subtitle);
        head->addLayout(titles, 1);
        auto *close = new QToolButton(this);
        close->setAutoRaise(true);
        close->setIcon(px::icon(px::fa::Times, 13, QColor(px::kMuted)));
        close->setToolTip(tr("Kapat"));
        connect(close, &QToolButton::clicked, this, &QWidget::close);
        head->addWidget(close, 0, Qt::AlignTop);
        root->addLayout(head);
    }

    // Phone keys in one row.
    auto *keys = new QHBoxLayout();
    keys->setSpacing(4);
    const QList<QPair<QString, QPair<ushort, QString>>> keyDefs = {
        {"back", {px::fa::Back, tr("Geri")}},           {"home", {px::fa::Home, tr("Ana ekran")}},
        {"appSwitch", {px::fa::Recents, tr("Son uygulamalar")}}, {"power", {px::fa::Power, tr("Güç")}},
        {"volumeDown", {px::fa::VolDown, tr("Sesi kıs")}}, {"volumeUp", {px::fa::VolUp, tr("Sesi aç")}},
    };
    for (const auto &k : keyDefs) {
        auto *b = new QToolButton(this);
        b->setObjectName("keyBtn");
        b->setIcon(px::icon(k.second.first, 15, QColor(px::kText)));
        b->setToolTip(k.second.second);
        b->setAccessibleName(k.second.second);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setFocusPolicy(Qt::NoFocus);
        const QString id = k.first;
        connect(b, &QToolButton::clicked, this, [this, id]() { emit actionTriggered(id); }); // keys keep the menu open
        keys->addWidget(b);
    }
    root->addLayout(keys);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Menüde ara…"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(px::icon(px::fa::Search, 12, QColor(px::kMuted)), QLineEdit::LeadingPosition);
    connect(m_search, &QLineEdit::textChanged, this, &ActionMenu::applyFilter);
    root->addWidget(m_search);

    m_list = new QVBoxLayout();
    m_list->setSpacing(0);
    root->addLayout(m_list);

    addSection(tr("Gönder"), {{"text", tr("Metin gönder…")}, {"apk", tr("APK kur…")}, {"file", tr("Dosya gönder…")},
                              {"macro", tr("Makro oynat…")}});
    if (mode == Mode::Popup) {
        addSection(tr("Görüntü"), {{"big", tr("Büyük ekranda aç"), tr("Çift tık (ad)"), "single"},
                                   {"screenshot", tr("Ekran görüntüsü al")},
                                   {"screenOff", tr("Telefon ekranını kapat")},
                                   {"screenOn", tr("Telefon ekranını aç")}});
    } else {
        addSection(tr("Görüntü"), {{"screenshot", tr("Ekran görüntüsü al")},
                                   {"screenOff", tr("Telefon ekranını kapat")},
                                   {"screenOn", tr("Telefon ekranını aç")}});
    }
    addSection(tr("Düzenle"), {{"rename", tr("Yeniden adlandır"), QString(), "single"}, {"group", tr("Gruba ekle…")}});
    addSection(tr("Bağlantı"), {{"wifi", tr("Kablosuza geçir")}, {"reboot", tr("Yeniden başlat")},
                                {"disconnect", tr("Bağlantıyı kes")}});

    if (mode == Mode::Docked) {
        root->addStretch(1);
    }
}

void ActionMenu::addSection(const QString &title, const QList<QStringList> &items)
{
    auto *section = new QWidget(this);
    auto *sl = new QVBoxLayout(section);
    sl->setContentsMargins(0, 4, 0, 0);
    sl->setSpacing(0);
    auto *label = new QLabel(title.toUpper(), section);
    label->setStyleSheet("color: #8C939E; font-size: 10px; padding: 4px 8px 2px 8px;");
    sl->addWidget(label);
    for (const QStringList &it : items) {
        const QString id = it.value(0);
        auto *b = new QPushButton(section);
        b->setObjectName(id == "disconnect" ? "menuItemDanger" : "menuItem");
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::TabFocus);
        // Label and an optional right-aligned hint.
        auto *bl = new QHBoxLayout(b);
        bl->setContentsMargins(8, 0, 8, 0);
        auto *text = new QLabel(it.value(1), b);
        text->setAttribute(Qt::WA_TransparentForMouseEvents);
        text->setStyleSheet(id == "disconnect" ? "color: #F08A80;" : "color: #E6E8EB;");
        bl->addWidget(text, 1);
        if (!it.value(2).isEmpty()) {
            auto *hint = new QLabel(it.value(2), b);
            hint->setAttribute(Qt::WA_TransparentForMouseEvents);
            hint->setStyleSheet("color: #8C939E; font-size: 11px;");
            bl->addWidget(hint);
        }
        b->setFixedHeight(30);
        b->setAccessibleName(it.value(1));
        connect(b, &QPushButton::clicked, this, [this, id]() { trigger(id); });
        sl->addWidget(b);
        m_items.append({id, b, section, it.value(3) == "single"});

        // Inline text box under "Metin gönder…".
        if (id == "text") {
            m_textRow = new QWidget(section);
            auto *tl = new QHBoxLayout(m_textRow);
            tl->setContentsMargins(4, 2, 4, 6);
            tl->setSpacing(4);
            m_text = new QLineEdit(m_textRow);
            m_text->setPlaceholderText(tr("Metin (Türkçe ve emoji olur)"));
            auto *send = new QToolButton(m_textRow);
            send->setIcon(px::icon(px::fa::Send, 13, Qt::white));
            send->setToolTip(tr("Gönder (Enter)"));
            send->setStyleSheet("QToolButton { background: #3B6FE0; border: none; border-radius: 7px; min-width: 28px; min-height: 28px; }");
            auto submit = [this]() {
                const QString t = m_text->text();
                if (t.isEmpty()) {
                    return;
                }
                emit textSubmitted(t);
                m_text->clear();
                if (m_mode == Mode::Popup) {
                    close();
                }
            };
            connect(m_text, &QLineEdit::returnPressed, this, submit);
            connect(send, &QToolButton::clicked, this, submit);
            tl->addWidget(m_text, 1);
            tl->addWidget(send);
            m_textRow->hide();
            sl->addWidget(m_textRow);
        }
    }
    m_list->addWidget(section);
    m_sections << section;
}

void ActionMenu::setTargets(const QString &title, const QString &subtitle, bool single)
{
    m_single = single;
    if (m_title) {
        m_title->setText(title);
        m_subtitle->setText(subtitle);
    }
    applyFilter();
}

void ActionMenu::applyFilter()
{
    const QString q = m_search->text().trimmed();
    for (const Item &it : qAsConst(m_items)) {
        const bool fits = !it.singleOnly || m_single;
        const bool match = q.isEmpty() || it.button->accessibleName().contains(q, Qt::CaseInsensitive);
        it.button->setVisible(fits && match);
    }
    for (QWidget *section : qAsConst(m_sections)) {
        bool any = false;
        for (const Item &it : qAsConst(m_items)) {
            any = any || (it.section == section && !it.button->isHidden());
        }
        section->setVisible(any);
    }
    adjustSize();
}

void ActionMenu::trigger(const QString &id)
{
    if (id == "text") {
        m_textRow->setVisible(m_textRow->isHidden());
        if (!m_textRow->isHidden()) {
            m_text->setFocus();
        }
        adjustSize();
        return;
    }
    emit actionTriggered(id);
    if (m_mode == Mode::Popup) {
        close();
    }
}

void ActionMenu::popupAt(const QPoint &globalPos)
{
    adjustSize();
    QRect area = QGuiApplication::primaryScreen()->availableGeometry();
    if (QScreen *s = QGuiApplication::screenAt(globalPos)) {
        area = s->availableGeometry();
    }
    QPoint p = globalPos;
    if (p.x() + width() > area.right()) {
        p.setX(qMax(area.left(), globalPos.x() - width()));
    }
    if (p.y() + height() > area.bottom()) {
        p.setY(qMax(area.top(), area.bottom() - height()));
    }
    move(p);
    show();
    m_search->setFocus();
}
