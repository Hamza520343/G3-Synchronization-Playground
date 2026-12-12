// Group Control + Integration panel
#pragma once
#include <QWidget>
#include <QList>

class ModuleProcess;
class QTableWidget; class QLabel; class QListWidget;

class FlowView : public QWidget {          // the three modules and the FIFOs between them
    Q_OBJECT
public:
    explicit FlowView(QWidget *p = nullptr);
    long count[3] = {0, 0, 0};             // m1->m2, m2->m3, m3->m1
    int pulse[3] = {0, 0, 0};
    bool running[3] = {false, false, false};
    bool paused[3] = {false, false, false};
protected:
    void paintEvent(QPaintEvent *) override;
};

class GroupTab : public QWidget {
    Q_OBJECT
public:
    GroupTab(QList<ModuleProcess *> mods, QWidget *parent = nullptr);
    void groupSignal(int sig, const QString &what);
public slots:
    void runExperiment();
    void onMeal(const QString &t);
    void onItem(const QString &t);
    void onAlert(const QString &t);
signals:
    void status(const QString &msg);
private:
    void refresh();
    void addTo(QListWidget *l, const QString &t);
    QList<ModuleProcess *> m_mods;
    QTableWidget *m_table;
    QLabel *m_last;
    FlowView *m_flow;
    QListWidget *m_l12, *m_l23, *m_l31;
};
