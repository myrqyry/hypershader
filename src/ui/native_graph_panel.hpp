#pragma once
#include <functional>
#include <QString>
class QWidget;
// Lazily loads the shared catalog when the Graph tab is shown. The callback
// transfers generated code to the existing managed Builder workflow.
QWidget *createNativeGraphPanel(QWidget *parent,
    std::function<void(const QString &, const QString &)> generated);
