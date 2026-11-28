#include "iconprovider.h"

#include <QIcon>

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) {
    const int side = requestedSize.isValid() && requestedSize.width() > 0 ? requestedSize.width() : 64;
    const QIcon icon = QIcon::fromTheme(id);
    QPixmap pixmap = icon.isNull() ? QPixmap() : icon.pixmap(side, side);
    if (size)
        *size = pixmap.size();
    return pixmap;
}
