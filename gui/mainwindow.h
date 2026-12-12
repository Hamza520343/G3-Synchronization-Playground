#pragma once
#include <QMainWindow>

class ModuleProcess; class PhilTab; class PcTab; class RwTab; class GroupTab;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(QWidget *parent = nullptr);
    void shutdownAll();
    void startAll();
    void showTab(int i);
    void sendTo(int module, const QString &cmd);
    void experiment(int tab);
protected:
    void closeEvent(QCloseEvent *e) override;
private:
    ModuleProcess *m_phil, *m_pc, *m_rw;
    PhilTab *m_philTab; PcTab *m_pcTab; RwTab *m_rwTab; GroupTab *m_groupTab;
    bool m_down = false;
    class QTabWidget *m_tabs;
};
