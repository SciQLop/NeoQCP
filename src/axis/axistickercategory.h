#pragma once

#include "axisticker.h"

#include <QStringList>

//! Names at 0, 1, 2, ...: one tick per category, labelled with its name. When labels do not fit
//! the axis painter keeps every second, third... label, at a regular step.
class QCP_LIB_DECL QCPAxisTickerCategory : public QCPAxisTicker
{
public:
    QCPAxisTickerCategory();
    explicit QCPAxisTickerCategory(const QStringList& names);

    [[nodiscard]] const QStringList& categories() const { return mNames; }
    [[nodiscard]] qsizetype categoryIndex(const QString& name) const;
    [[nodiscard]] QString categoryName(qsizetype index) const;

    void setCategories(const QStringList& names);
    //! The index of \a name, adding it at the end when it is new.
    [[nodiscard]] qsizetype addCategory(const QString& name);

    void generate(const QCPRange& range, const QLocale& locale, QChar formatChar, int precision,
                  QVector<double>& ticks, QVector<double>* subTicks,
                  QVector<QString>* tickLabels) override;
    [[nodiscard]] bool numberedTicks() const override { return true; }

private:
    QStringList mNames;
};
