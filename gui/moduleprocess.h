// Wraps one manager program (phil_manager / pc_manager / rw_manager) run as a child process.
// The manager prints one status line per event on stdout; commands go to its stdin.
#pragma once
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <sys/types.h>

class ModuleProcess : public QObject {
    Q_OBJECT
public:
    ModuleProcess(const QString &name, const QString &program, QObject *parent = nullptr);
    ~ModuleProcess() override;
    void start(const QStringList &args);
    void stop(bool wait = false);
    void send(const QString &cmd);
    bool isRunning() const;
    qint64 pid() const;
    pid_t workerPgid() const { return m_pgid; }
    QString name() const { return m_name; }
    void signalManager(int sig);
    bool paused = false;
signals:
    void line(const QString &line);
    void runningChanged(bool running);
private:
    QString m_name, m_program;
    QProcess *m_proc = nullptr;
    pid_t m_pgid = 0;
    QByteArray m_buf;
};
