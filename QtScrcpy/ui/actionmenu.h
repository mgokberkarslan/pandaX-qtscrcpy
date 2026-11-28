// pandaX: the phone action menu - a right-click popup on the grid and a docked
// list in the big view. Actions apply to every selected phone (GridWindow
// decides the targets); this widget only shows the menu and reports choices.
// New file (not part of upstream QtScrcpy).
#ifndef ACTIONMENU_H
#define ACTIONMENU_H

#include <QFrame>
#include <QList>

class QLabel;
class QLineEdit;
class QPushButton;
class QVBoxLayout;
class QWidget;

class ActionMenu : public QFrame
{
    Q_OBJECT
public:
    enum class Mode { Popup, Docked };

    explicit ActionMenu(Mode mode, QWidget *parent = nullptr);

    // Header: "3 telefon seçili" / "A9" and a short explanation.
    void setTargets(const QString &title, const QString &subtitle, bool single);
    void popupAt(const QPoint &globalPos);

    // Action ids: back home appSwitch power volumeDown volumeUp text apk file macro
    // big screenshot screenOff screenOn rename group wifi reboot disconnect
signals:
    void actionTriggered(const QString &id);
    void textSubmitted(const QString &text);

private:
    struct Item {
        QString id;
        QPushButton *button = nullptr;
        QWidget *section = nullptr;
        bool singleOnly = false;
    };
    void addSection(const QString &title, const QList<QStringList> &items);
    void applyFilter();
    void trigger(const QString &id);

    Mode m_mode;
    bool m_single = true;
    QLabel *m_title = nullptr;
    QLabel *m_subtitle = nullptr;
    QLineEdit *m_search = nullptr;
    QVBoxLayout *m_list = nullptr;
    QWidget *m_textRow = nullptr;
    QLineEdit *m_text = nullptr;
    QList<Item> m_items;
    QList<QWidget *> m_sections;
};

#endif // ACTIONMENU_H
