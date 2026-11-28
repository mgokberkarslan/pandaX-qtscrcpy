// pandaX: big-screen view - a floating, draggable window over the dimmed grid
// with a large copy of one phone and the action list docked on its right.
// Ctrl + arrow keys move to the neighbouring phone in the grid.
// New file (not part of upstream QtScrcpy).
#ifndef BIGVIEW_H
#define BIGVIEW_H

#include <QFrame>
#include <QPointer>

class ActionMenu;
class DeviceTile;
class QLabel;

class BigView : public QFrame
{
    Q_OBJECT
public:
    explicit BigView(QWidget *parent);

    // Shows `gridTile`'s phone. The copy registers as a second observer of the device.
    void open(DeviceTile *gridTile, int selectedOthers);
    void closeView();
    bool isOpen() const { return !isHidden(); }
    QString serial() const;
    DeviceTile *tile() const { return m_tile; }
    void setSelectedOthers(int count);
    // Re-fit after the parent area changed size.
    void refit();

signals:
    void closed();
    void navigateRequested(int dx, int dy);
    void actionTriggered(const QString &id);
    void textSubmitted(const QString &text);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void place();

    QWidget *m_dim = nullptr; // darkens the grid behind
    QWidget *m_header = nullptr;
    QLabel *m_num = nullptr;
    QLabel *m_name = nullptr;
    QLabel *m_conn = nullptr;
    QLabel *m_syncText = nullptr;
    QWidget *m_phoneHost = nullptr;
    QPointer<DeviceTile> m_tile;
    ActionMenu *m_menu = nullptr;
    QPoint m_dragOffset;
    bool m_dragging = false;
    bool m_userMoved = false;
};

#endif // BIGVIEW_H
