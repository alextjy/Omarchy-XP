#pragma once

#include "conversion.h"

class QWidget;

void showConversionDialog(QWidget *parent, const QStringList &paths, Conversion::Mode mode, const QString &folder);
