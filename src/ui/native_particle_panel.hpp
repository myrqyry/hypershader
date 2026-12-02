#pragma once
#include <functional>
#include <QString>
class QWidget;
QWidget *createNativeParticlePanel(QWidget *parent,
    std::function<void(const QString &, const QString &)> generated);
