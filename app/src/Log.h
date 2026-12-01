#pragma once

#include <QString>

// Everything qDebug/qInfo/qWarning say goes to <app data>/logs/brokkr.log
// (the last five runs are kept) as well as the debugger.
namespace brokkr_log {

void install();
QString folder();

}  // namespace brokkr_log
