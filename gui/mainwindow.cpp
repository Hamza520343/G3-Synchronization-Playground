#include "mainwindow.h"
#include "moduleprocess.h"
#include "philtab.h"
#include "pctab.h"
#include "rwtab.h"
#include "grouptab.h"
#include "theme.h"
#include <QTabWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStatusBar>
#include <QCloseEvent>
#include <QFile>
#include <signal.h>
#include <unistd.h>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Synchronization Playground - OS Lab CS-325L, Group G3");
    resize(1440, 900);

    m_phil = new ModuleProcess("Dining Philosophers", "phil_manager", this);
    m_pc = new ModuleProcess("Producer-Consumer", "pc_manager", this);
    m_rw = new ModuleProcess("Reader-Writer", "rw_manager", this);

    auto *central = new QWidget; central->setObjectName("central");
    auto *v = new QVBoxLayout(central);
    v->setContentsMargins(14, 10, 14, 6);

    // header
    auto *hdr = new QHBoxLayout;
    auto *logo = new QLabel("⚙");
    logo->setStyleSheet("font-size: 30pt; color: #38bdf8;");
    auto *title = new QLabel("<span style='font-size:18pt; font-weight:800;'>Synchronization Playground</span><br>"
                             "<span style='color:#94a3b8'>Watch races, blocking and deadlock happen live · OS Lab CS-325L · Group G3</span>");
    hdr->addWidget(logo); hdr->addWidget(title); hdr->addStretch();
    auto *startAll = new QPushButton("▶ Start all"); startAll->setProperty("kind", "primary");
    auto *pause = new QPushButton("⏸ Pause"); pause->setProperty("kind", "warn");
    auto *resume = new QPushButton("▶ Resume"); resume->setProperty("kind", "ok");
    auto *kill = new QPushButton("✖ Kill"); kill->setProperty("kind", "danger");
    auto *stopAll = new QPushButton("■ Stop all");
    for (auto *b : {startAll, pause, resume, kill, stopAll}) { b->setMinimumHeight(36); hdr->addWidget(b); }
    v->addLayout(hdr);

    auto *tabs = new QTabWidget;
    m_tabs = tabs;
    m_philTab = new PhilTab(m_phil);
    m_pcTab = new PcTab(m_pc);
    m_rwTab = new RwTab(m_rw);
    m_groupTab = new GroupTab({m_phil, m_pc, m_rw});
    tabs->addTab(m_philTab, "🍝  Dining Philosophers");
    tabs->addTab(m_pcTab, "📦  Producer-Consumer");
    tabs->addTab(m_rwTab, "📚  Reader-Writer && Deadlock Lab");
    tabs->addTab(m_groupTab, "🎛  Group Control && Integration");
    v->addWidget(tabs, 1);
    setCentralWidget(central);
    statusBar()->showMessage("Ready. Press 'Start all' to launch the three modules.");

    connect(m_philTab, &PhilTab::mealEvent, m_groupTab, &GroupTab::onMeal);
    connect(m_pcTab, &PcTab::itemEvent, m_groupTab, &GroupTab::onItem);
    connect(m_philTab, &PhilTab::alertEvent, m_groupTab, &GroupTab::onAlert);
    connect(m_groupTab, &GroupTab::status, this, [this](const QString &s) { statusBar()->showMessage(s, 8000); });

    connect(startAll, &QPushButton::clicked, this, &MainWindow::startAll);
    connect(pause, &QPushButton::clicked, this, [this] { m_groupTab->groupSignal(SIGSTOP, "pause"); });
    connect(resume, &QPushButton::clicked, this, [this] { m_groupTab->groupSignal(SIGCONT, "resume"); });
    connect(kill, &QPushButton::clicked, this, [this] { m_groupTab->groupSignal(SIGTERM, "kill"); });
    connect(stopAll, &QPushButton::clicked, this, [this] {
        m_phil->stop(); m_pc->stop(); m_rw->stop();
        statusBar()->showMessage("Stopping all modules", 5000);
    });
}

void MainWindow::startAll() {
    // readers first, so each FIFO exists before its writer starts (writers also retry)
    m_rwTab->startModule(); m_pcTab->startModule(); m_philTab->startModule();
    statusBar()->showMessage("All three modules started", 5000);
}

void MainWindow::experiment(int t) {
    if (t == 0) m_philTab->runExperiment();
    else if (t == 1) m_pcTab->runExperiment();
    else if (t == 2) m_rwTab->runExperiment();
    else m_groupTab->runExperiment();
}

void MainWindow::showTab(int i) { m_tabs->setCurrentIndex(i); }

void MainWindow::sendTo(int module, const QString &cmd) {
    ModuleProcess *m[] = {m_phil, m_pc, m_rw};
    if (module >= 0 && module < 3) m[module]->send(cmd);
}

void MainWindow::shutdownAll() {
    if (m_down) return;
    m_down = true;
    m_phil->stop(true); m_pc->stop(true); m_rw->stop(true);
    // remove FIFOs in case a manager could not clean up
    for (auto *f : {"/tmp/g3_m1_m2", "/tmp/g3_m2_m3", "/tmp/g3_m3_m1"}) ::unlink(f);
}

void MainWindow::closeEvent(QCloseEvent *e) {
    shutdownAll();
    e->accept();
}
