cmake_minimum_required(VERSION 3.10)
project(SynchronizationPlayground LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
find_package(Threads REQUIRED)

# ---------- C++ back end: managers + worker programs ----------
add_library(g3common STATIC common/g3common.cpp)
target_include_directories(g3common PUBLIC common)
target_link_libraries(g3common PUBLIC Threads::Threads rt)
target_compile_options(g3common PUBLIC -Wall -Wextra)

function(g3_prog name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} g3common)
endfunction()

g3_prog(phil_manager phil/phil_manager.cpp)       # Member 1
g3_prog(phil_worker  phil/phil_worker.cpp)
g3_prog(pc_manager   pc/pc_manager.cpp)           # Member 2
g3_prog(producer     pc/producer.cpp)
g3_prog(consumer     pc/consumer.cpp)
g3_prog(rw_manager   rw/rw_manager.cpp)           # Member 3
g3_prog(reader       rw/reader.cpp)
g3_prog(writer       rw/writer.cpp)
g3_prog(checker      rw/checker.cpp)
g3_prog(lab_proc     rw/lab_proc.cpp)
g3_prog(group_ctl    group/group_ctl.cpp group/group_ctl_lib.cpp)   # group feature

# ---------- Qt GUI ----------
option(G3_USE_QT5 "Build the GUI with Qt5 instead of Qt6" OFF)
if(NOT G3_USE_QT5)
  find_package(Qt6 COMPONENTS Widgets QUIET)
endif()
if(Qt6_FOUND)
  set(QT_WIDGETS Qt6::Widgets)
else()
  find_package(Qt5 5.12 COMPONENTS Widgets REQUIRED)
  set(QT_WIDGETS Qt5::Widgets)
endif()
set(CMAKE_AUTOMOC ON)
add_executable(sync_playground
  gui/main.cpp gui/mainwindow.cpp gui/moduleprocess.cpp gui/chartwidget.cpp gui/experimentdialog.cpp
  gui/philtab.cpp gui/pctab.cpp gui/rwtab.cpp gui/grouptab.cpp group/group_ctl_lib.cpp)
target_link_libraries(sync_playground ${QT_WIDGETS})
add_dependencies(sync_playground phil_manager phil_worker pc_manager producer consumer
                 rw_manager reader writer checker lab_proc group_ctl)
