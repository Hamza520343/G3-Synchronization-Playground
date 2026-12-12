#include "theme.h"
#include "experimentdialog.h"
#include "chartwidget.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QProgressBar>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QCoreApplication>
#include <QSplitter>

ExperimentDialog::ExperimentDialog(const QString &title, const QString &xl, const QString &yl, const QStringList &series,
                                   const QList<ExpJob> &jobs, const QString &note, QWidget *parent)
    : QDialog(parent), m_all(jobs), m_series(series) {
    setWindowTitle("Experiment - " + title);
    resize(1050, 640);
    auto *lay = new QVBoxLayout(this);
    auto *info = new QLabel(note);
    info->setWordWrap(true);
    info->setProperty("kind", "stat");
    lay->addWidget(info);

    auto *split = new QSplitter;
    m_chart = new ChartWidget;
    m_chart->setTitles(title, xl, yl);
    m_chart->setSeriesNames(series);
    split->addWidget(m_chart);
    m_table = new QTableWidget(0, 3);
    m_table->setHorizontalHeaderLabels({"x", "Algorithm", "y"});
    m_table->setMinimumWidth(330);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    split->addWidget(m_table);
    split->setStretchFactor(0, 3); split->setStretchFactor(1, 1);
    split->setSizes({700, 340});
    lay->addWidget(split, 1);

    auto *row = new QHBoxLayout;
    m_bar = new QProgressBar; m_bar->setRange(0, jobs.size());
    m_status = new QLabel("Ready");
    m_run = new QPushButton("Run again"); m_run->setProperty("kind", "primary");
    auto *csv = new QPushButton("Save CSV"), *png = new QPushButton("Save graph PNG"), *close = new QPushButton("Close");
    row->addWidget(m_bar, 1); row->addWidget(m_status); row->addWidget(m_run); row->addWidget(csv); row->addWidget(png); row->addWidget(close);
    lay->addLayout(row);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(csv, &QPushButton::clicked, this, &ExperimentDialog::saveCsv);
    connect(png, &QPushButton::clicked, this, &ExperimentDialog::savePng);
    connect(m_run, &QPushButton::clicked, this, [this] {
        m_chart->clear(); m_table->setRowCount(0); m_done = 0;
        m_jobs.clear(); for (auto &j : m_all) m_jobs.enqueue(j);
        m_run->setEnabled(false); next();
    });
    connect(this, &QDialog::finished, this, [this] { m_jobs.clear(); if (m_proc) m_proc->kill(); });
    for (auto &j : m_all) m_jobs.enqueue(j);
    m_run->setEnabled(false);
    next();
}

void ExperimentDialog::addRow(double x, int s, double y) {
    m_chart->addPoint(s, x, y);
    int r = m_table->rowCount(); m_table->insertRow(r);
    m_table->setItem(r, 0, new QTableWidgetItem(QString::number(x)));
    m_table->setItem(r, 1, new QTableWidgetItem(s < m_series.size() ? m_series[s] : QString::number(s)));
    m_table->setItem(r, 2, new QTableWidgetItem(QString::number(y, 'g', 5)));
    m_table->scrollToBottom();
}

void ExperimentDialog::next() {
    if (m_jobs.isEmpty()) { m_status->setText("Done"); m_bar->setValue(m_bar->maximum()); m_run->setEnabled(true); return; }
    ExpJob job = m_jobs.dequeue();
    m_status->setText(QString("Running %1 %2").arg(job.program, job.args.join(' ')));
    m_proc = new QProcess(this);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, [this, job] {
        while (m_proc->canReadLine()) {
            QStringList f = QString::fromUtf8(m_proc->readLine()).trimmed().split(' ', G3_SKIP_EMPTY);
            if (f.size() < 2 || f[0] != "RESULT") continue;
            if (job.series >= 0) addRow(job.x, job.series, f[1].toDouble());
            else for (int s = 0; s + 2 < f.size(); s++) addRow(f[1].toDouble(), s, f[s + 2].toDouble());
        }
    });
    QProcess *p = m_proc;
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p] {
        p->deleteLater();
        if (p != m_proc) return;
        m_proc = nullptr;
        m_bar->setValue(++m_done);
        next();
    });
    m_proc->start(QCoreApplication::applicationDirPath() + "/" + job.program, job.args);
}

void ExperimentDialog::saveCsv() {
    QString fn = QFileDialog::getSaveFileName(this, "Save CSV", "experiment.csv", "CSV (*.csv)");
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::WriteOnly)) return;
    QTextStream ts(&f);
    ts << "x,series,y\n";
    for (int r = 0; r < m_table->rowCount(); r++)
        ts << m_table->item(r, 0)->text() << "," << m_table->item(r, 1)->text() << "," << m_table->item(r, 2)->text() << "\n";
}

void ExperimentDialog::savePng() {
    QString fn = QFileDialog::getSaveFileName(this, "Save graph", "experiment.png", "PNG (*.png)");
    if (!fn.isEmpty()) m_chart->grab().save(fn);
}
