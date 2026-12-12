#include "theme.h"
#include "moduleprocess.h"
#include <QCoreApplication>
#include <QTimer>
#include <signal.h>

ModuleProcess::ModuleProcess(const QString &name, const QString &program, QObject *parent)
    : QObject(parent), m_name(name), m_program(program) {}

ModuleProcess::~ModuleProcess() { stop(true); }

bool ModuleProcess::isRunning() const { return m_proc && m_proc->state() != QProcess::NotRunning; }
qint64 ModuleProcess::pid() const { return isRunning() ? m_proc->processId() : 0; }

void ModuleProcess::start(const QStringList &args) {
    if (isRunning()) stop(true);
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::SeparateChannels);
    m_pgid = 0; paused = false; m_buf.clear();
    connect(m_proc, &QProcess::readyReadStandardOutput, this, [this] {
        m_buf += m_proc->readAllStandardOutput();
        int nl;
        while ((nl = m_buf.indexOf('\n')) >= 0) {
            QString l = QString::fromUtf8(m_buf.left(nl));
            m_buf.remove(0, nl + 1);
            if (l.startsWith("PGID ")) m_pgid = l.mid(5).toInt();
            emit line(l);
        }
    });
    connect(m_proc, &QProcess::readyReadStandardError, this, [this] {
        for (auto &l : QString::fromUtf8(m_proc->readAllStandardError()).split('\n', G3_SKIP_EMPTY))
            emit line("STDERR " + l);
    });
    QProcess *p = m_proc;
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p](int code, QProcess::ExitStatus) {
        if (p != m_proc) { p->deleteLater(); return; }
        emit line(QString("EXITED %1").arg(code));
        m_pgid = 0;
        emit runningChanged(false);
    });
    m_proc->start(QCoreApplication::applicationDirPath() + "/" + m_program, args);
    if (!m_proc->waitForStarted(3000)) {
        emit line("STDERR cannot start " + m_program + ": " + m_proc->errorString());
        return;
    }
    emit runningChanged(true);
}

void ModuleProcess::send(const QString &cmd) {
    if (isRunning()) m_proc->write((cmd + "\n").toUtf8());
}

void ModuleProcess::signalManager(int sig) {
    if (isRunning()) ::kill((pid_t)m_proc->processId(), sig);
}

// polite shutdown: "quit" lets the manager reap its workers and remove its FIFO + shared memory
void ModuleProcess::stop(bool wait) {
    if (!isRunning()) return;
    QProcess *p = m_proc;
    if (m_pgid > 1) ::killpg(m_pgid, SIGCONT);          // paused workers must be able to exit
    send("quit");
    if (wait) {
        if (!p->waitForFinished(4000)) { p->terminate(); if (!p->waitForFinished(2000)) p->kill(); p->waitForFinished(1000); }
    } else {
        QTimer::singleShot(4000, p, [p] { if (p->state() != QProcess::NotRunning) p->terminate(); });
    }
}
