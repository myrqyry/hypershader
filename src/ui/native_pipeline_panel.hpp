#pragma once
#include <functional>
#include <QString>
class QWidget;
QWidget *createNativePipelinePanel(QWidget *parent,
    std::function<void(const QString &, const QString &)> generated);
