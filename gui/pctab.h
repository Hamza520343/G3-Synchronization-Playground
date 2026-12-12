// Member 2 panel: Producer-Consumer
#pragma once
#include <QWidget>
#include <QVector>

class ModuleProcess;
class QSpinBox; class QComboBox; class QDoubleSpinBox; class QLabel; class QPlainTextEdit; class QTableWidget;
class QPushButton; class QProgressBar;

class BufferView : public QWidget {     // the bounded buffer drawn as slots
    Q_OBJECT
public:
    explicit BufferView(QWidget *p = nullptr);
    QVector<int> slots_;
    QString ps, cs;
    int in = 0, out = 0;
protected:
    void paintEvent(QPaintEvent *) override;
};

class PcTab : public QWidget {
    Q_OBJECT
public:
    void runExperiment();
    PcTab(ModuleProcess *mod, QWidget *parent = nullptr);
    void startModule();
signals:
    void itemEvent(const QString &text);   // traffic on FIFO m2 -> m3
private:
    void onLine(const QString &l);
    void log(const QString &s, const QString &color = QString());
    ModuleProcess *m_mod;
    BufferView *m_view;
    QProgressBar *m_level;
    QSpinBox *m_size, *m_np, *m_nc;
    QComboBox *m_algo;
    QDoubleSpinBox *m_speed;
    QLabel *m_produced, *m_consumed, *m_tput, *m_inbox, *m_viol, *m_info, *m_pausedLbl;
    QPlainTextEdit *m_log;
    QTableWidget *m_workers;
    QPushButton *m_pause;
    int m_np_cur = 0, m_nc_cur = 0;
};
