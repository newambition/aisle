#pragma once

#include "../src/resourceids.h"
#include <QRandomGenerator>
#include <array>

namespace {
constexpr quint32 defaultPropertySeed = 0xA151E;
constexpr int propertyCases = 10000;

QString packageName(QRandomGenerator &random, int length)
{
    const QString first = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789@_+";
    const QString rest = first + ".-";
    QString name(first.at(random.bounded(int(first.size()))));
    while (name.size() < length)
        name += rest.at(random.bounded(int(rest.size())));
    return name;
}

QString nameMutation(QRandomGenerator &random, int type, QString name)
{
    switch (type) {
    case 0: return name.prepend('-');
    case 1: return name.prepend('.');
    case 2: return packageName(random, 256);
    }
    const std::array<QChar, 5> forbidden{u' ', u'/', u';', u'\0', u'é'};
    return name.insert(random.bounded(1, int(name.size()) + 1), forbidden.at(type - 3));
}

QString failureDetail(quint32 propertySeed, const QString &input)
{
    return QString("seed=%1 input UTF-8 bytes=%2").arg(propertySeed)
        .arg(QString::fromLatin1(input.toUtf8().toHex()));
}

void shortenFailure(QString &shortest, const QString &input)
{
    if (shortest.isNull() || input.size() < shortest.size())
        shortest = input;
}
}
