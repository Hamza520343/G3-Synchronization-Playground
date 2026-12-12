// Member 1 panel: Dining Philosophers
#pragma once
#include <QWidget>
#include <QVector>
#include <QSet>

class ModuleProcess;
class QSpinBox; class QComboBox; class QDoubleSpinBox; class QLabel; class QPlainTextEdit; class QTableWidget; class QPushButton;

class PhilTableView : public QWidget {      // the round table, one circle per philosopher and fork
    Q_OBJECT
public:
    explicit PhilTableView(QWidget *p = nullptr);
    QString states;          // T H E D per philosopher
    QVector<int> forks, meals;
    QSet<int> starving;
    bool deadlock = false;
    int flash = 0;
protected:
    void paintEvent(QPaintEvent *) override;
};

class PhilTab : public QWidget {
    Q_OBJECT
public:
    void runExperiment();
    PhilTab(ModuleProcess *mod, QWidget *parent = nullptr);
    void startModule();
signals:
    void mealEvent(const QString &text);    // traffic on FIFO m1 -> m2 (for the integration view)
    void alertEvent(const QString &text);   // traffic on FIFO m3 -> m1
private:
    void onLine(const QString &l);
    void log(const QString &s, const QString &color = QString());
    ModuleProcess *m_mod;
    PhilTableView *m_view;
    QSpinBox *m_n, *m_killId;
    QComboBox *m_algo;
    QDoubleSpinBox *m_speed;
    QLabel *m_banner, *m_info, *m_totals;
    QPlainTextEdit *m_log;
    QTableWidget *m_table;
    QPushButton *m_start, *m_stop;
    int m_alerts = 0;
};
