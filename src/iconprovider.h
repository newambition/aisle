#pragma once

#include <QQuickImageProvider>

// image://icon/<name>: an icon from the desktop's icon theme, for AppStream
// stock icons.
class IconProvider : public QQuickImageProvider {
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;
};
