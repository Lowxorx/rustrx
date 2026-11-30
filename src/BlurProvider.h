// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef RUSTRX_BLURPROVIDER_H
#define RUSTRX_BLURPROVIDER_H

#include <QElapsedTimer>
#include <QQuickImageProvider>
#include "Blurhash.h"
#include "Perf.h"

// image://rxblur/<the blurhash in hex>: a picture's blur while its
// thumbnail loads (Blurhash.h), always Blurhash::kSide square, whatever
// size the Image asks; an id that is no valid hash gives a null image,
// which QML shows as an Image in its Error state.
class BlurProvider : public QQuickImageProvider
{
public:
    BlurProvider()
        : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading) {}

    QImage requestImage(const QString &id, QSize *size, const QSize &) override
    {
        QElapsedTimer t;
        t.start();
        const QImage img = Blurhash::decode(Blurhash::fromId(id));
        if (Perf::on())
            qCDebug(Perf::category).noquote().nospace() << "perf: blurhash us=" << t.nsecsElapsed() / 1000
                                                         << " chars=" << id.size() / 2;
        if (size) *size = img.size();
        return img;
    }
};

#endif
