// Runs an experiment (many short runs of a module in --bench mode) and plots the result.
#pragma once
#include <QDialog>
#include <QProcess>
#include <QQueue>
#include <QStringList>

class ChartWidget;
class QProgressBar;
class QTableWidget;
class QLabel;
class QPushButton;

struct ExpJob {            // one program run
    QString program;
    QStringList args;
    int series = -1;       // >=0 : the run gives "RESULT y ..." for (x, series)
    double x = 0;          // -1 series : every line is "RESULT x y0 y1 ..."
};

class ExperimentDialog : public QDialog {
    Q_OBJECT
public:
    ExperimentDialog(const QString &title, const QString &xLabel, const QString &yLabel,
                     const QStringList &series, const QList<ExpJob> &jobs, const QString &note, QWidget *parent = nullptr);
private:
    void next();
    void addRow(double x, int s, double y);
    void saveCsv();
    void savePng();
    ChartWidget *m_chart;
    QProgressBar *m_bar;
    QTableWidget *m_table;
    QLabel *m_status;
    QPushButton *m_run;
    QList<ExpJob> m_all;
    QQueue<ExpJob> m_jobs;
    QProcess *m_proc = nullptr;
    QStringList m_series;
    int m_done = 0;
};
