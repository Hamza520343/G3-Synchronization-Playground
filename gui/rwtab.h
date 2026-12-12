// Member 3 panel: Reader-Writer and Deadlock Lab
#pragma once
#include <QWidget>
#include <QVector>
#include <QSet>

class ModuleProcess;
class QSpinBox; class QLabel; class QPlainTextEdit; class QTableWidget; class QPushButton; class QRadioButton;

class ResourceGraphView : public QWidget {   // resource allocation graph of the deadlock lab
    Q_OBJECT
public:
    explicit ResourceGraphView(QWidget *p = nullptr);
    int np = 0, nr = 0;
    QVector<int> total, avail;
    QVector<QVector<int>> alloc, req;
    QString pst;
    QSet<int> cycle;
    int flash = 0;
protected:
    void paintEvent(QPaintEvent *) override;
};

class RwTab : public QWidget {
    Q_OBJECT
public:
    void runExperiment();
    RwTab(ModuleProcess *mod, QWidget *parent = nullptr);
    void startModule();
private:
    void onLine(const QString &l);
    void log(const QString &s, const QString &color = QString());
    void setBanner(const QString &text, const QString &kind);
    ModuleProcess *m_mod;
    ResourceGraphView *m_graph;
    QSpinBox *m_nr, *m_nw, *m_nrec;
    QLabel *m_banner, *m_reading, *m_writing, *m_active, *m_reads, *m_writes, *m_corrupt, *m_labInfo, *m_checkInfo, *m_info;
    QPlainTextEdit *m_log;
    QTableWidget *m_workers, *m_records;
    QRadioButton *m_modeW, *m_modeB;
    bool m_inDeadlock = false;
};
